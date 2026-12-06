// SPDX-License-Identifier: AGPL-3.0-only
#include "StandaloneApp.h"

#include "PluginEditor.h"

#include <algorithm>
#include <iostream>

namespace dubli
{

/** Drains the lock-free queue and hands messages to the system MIDI port.

    The audio thread only ever pushes into the queue; all device I/O happens
    here, on a thread of its own. */
class StandaloneApp::MidiSender : private juce::Thread
{
public:
    explicit MidiSender (SpscQueue<MidiEvent>& queueIn)
        : juce::Thread ("Dubli MIDI out"), queue (queueIn)
    {
        startThread (juce::Thread::Priority::highest);
    }

    ~MidiSender() override
    {
        stopThread (1000);
    }

    void setOutput (std::unique_ptr<juce::MidiOutput> newOutput)
    {
        const juce::ScopedLock lock (outputLock);

        // A note sounding on the old port would never hear its note-off there.
        if (output != nullptr)
        {
            for (int channel = 1; channel <= 16; ++channel)
            {
                output->sendMessageNow (juce::MidiMessage::allNotesOff (channel));
                output->sendMessageNow (juce::MidiMessage::pitchWheel (channel, 8192));
            }
        }

        output = std::move (newOutput);
    }

    void run() override
    {
        while (! threadShouldExit())
        {
            MidiEvent event;

            if (! queue.pop (event))
            {
                // Polling keeps the audio thread free of any signalling lock.
                juce::Thread::sleep (1);
                continue;
            }

            const juce::ScopedLock lock (outputLock);

            if (output != nullptr)
                output->sendMessageNow (juce::MidiMessage (event.status, event.data1, event.data2));
        }

        // Send what is left, such as the note-offs queued when the device
        // stopped on the way out, so nothing hangs on the port.
        const juce::ScopedLock lock (outputLock);

        for (MidiEvent event; queue.pop (event);)
            if (output != nullptr)
                output->sendMessageNow (juce::MidiMessage (event.status, event.data1, event.data2));
    }

private:
    SpscQueue<MidiEvent>& queue;
    juce::CriticalSection outputLock;
    std::unique_ptr<juce::MidiOutput> output;
};

namespace
{
// The port the app creates itself, so a DAW on the same Mac sees a "Dubli" MIDI
// input without the IAC Driver. Windows has no virtual ports without a driver.
const juce::String virtualPortId = "dubli-virtual";
#if JUCE_MAC
constexpr bool hasVirtualPort = true;
#else
constexpr bool hasVirtualPort = false;
#endif
} // namespace

StandaloneApp::StandaloneApp()
{
    settings = std::make_unique<juce::PropertiesFile> (
        juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
            .getChildFile ("Dubli").getChildFile ("settings.xml"),
        juce::PropertiesFile::Options{});

    midiSender = std::make_unique<MidiSender> (midiQueue);

    processor.shellState().standalone = true;
    processor.commandHandler = [this] (const ShellCommand& command) { handleCommand (command); };

    setOpaque (true);

    editor.reset (processor.createEditor());
    addAndMakeVisible (*editor);

    deviceManager.addChangeListener (this);

    const auto hadSavedDevice = settings->getValue ("audioInputDevice", settings->getValue ("audioDevice")).isNotEmpty();

    loadSettings();

    deviceManager.addAudioCallback (this);

    if (deviceManager.getCurrentAudioDevice() == nullptr)
    {
        deviceManager.initialiseWithDefaultDevices (1, 2);

        if (! hadSavedDevice)
        {
            // First run: ask for a low-latency buffer instead of accepting the
            // device's default, which is usually several times larger than this
            // product needs. The engine costs about 3% of one core, so 64
            // samples is comfortably safe; the interface can still change it.
            auto setup = deviceManager.getAudioDeviceSetup();
            setup.bufferSize = 64;

            const auto error = deviceManager.setAudioDeviceSetup (setup, true);

            if (error.isNotEmpty())
                std::cerr << "[dubli] could not set a 64-sample buffer: " << error << std::endl;
        }
    }

    refreshMidiPorts();
    refreshShellState();
    startTimerHz (4);

    std::cerr << "[dubli] standalone shell ready, "
              << juce::MidiOutput::getAvailableDevices().size() << " MIDI output ports" << std::endl;

    setSize (1280, 820);
}

StandaloneApp::~StandaloneApp()
{
    stopTimer();

    // Save while the device is still open, or its name, rate, buffer and
    // channels are never written.
    saveSettings();

    deviceManager.removeChangeListener (this);
    deviceManager.removeAudioCallback (this);
    deviceManager.closeAudioDevice();

    if (recorder.isRecording())
    {
        recorder.stop();
        recorder.drain();
    }
}

void StandaloneApp::resized()
{
    if (editor != nullptr)
        editor->setBounds (getLocalBounds());
}

void StandaloneApp::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    const auto sampleRate = device->getCurrentSampleRate();
    const auto blockSize  = device->getCurrentBufferSizeSamples();

    processor.prepareToPlay (sampleRate, blockSize);

    workBuffer.setSize (2, blockSize);
    // The size JUCE's plugin wrappers reserve, so the callback never grows it.
    midiBuffer.ensureSize (2048);
    // samplesProcessed keeps counting, so a take that spans a device restart stays in order.
    // shortcut: a take that spans a sample-rate change is timed at the rate it began with; stop the take there if that matters.

    const auto setup = deviceManager.getAudioDeviceSetup();

    std::cerr << "[dubli] device started: input " << setup.inputDeviceName
              << ", output " << setup.outputDeviceName
              << ", " << sampleRate << " Hz, " << blockSize << " samples"
              << ", input latency " << device->getInputLatencyInSamples() << " samples"
              << ", " << device->getInputChannelNames().size() << " input channels" << std::endl;

    refreshShellState();
}

void StandaloneApp::audioDeviceStopped()
{
    // The audio callback has stopped, so this thread may end the notes itself
    // and queue the note-offs for the port; waiting for the next callback
    // would leave them hanging if the device never comes back.
    struct QueueSink : MidiEventSink
    {
        StandaloneApp& app;
        explicit QueueSink (StandaloneApp& a) : app (a) {}

        void handle (const MidiEvent& event) override
        {
            auto stamped = event;
            stamped.sampleIndex = app.samplesProcessed;
            app.midiQueue.push (stamped);
            app.recorder.record (stamped);
        }
    } sink (*this);

    processor.getEngine().flush (sink);
    processor.releaseResources();
}

void StandaloneApp::audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                                      float* const* outputChannelData, int numOutputChannels,
                                                      int numSamples,
                                                      const juce::AudioIODeviceCallbackContext&)
{
    const auto channels = std::max (1, std::min (numInputChannels, numOutputChannels));

    workBuffer.setSize (channels, numSamples, false, false, true);

    for (int ch = 0; ch < channels; ++ch)
    {
        // An output-only device has no input channels at all.
        if (ch < numInputChannels && inputChannelData[ch] != nullptr)
            std::copy (inputChannelData[ch], inputChannelData[ch] + numSamples, workBuffer.getWritePointer (ch));
        else
            workBuffer.clear (ch, 0, numSamples);
    }

    midiBuffer.clear();
    processor.processBlock (workBuffer, midiBuffer);

    for (int ch = 0; ch < numOutputChannels; ++ch)
    {
        if (outputChannelData == nullptr || outputChannelData[ch] == nullptr)
            continue;

        // One input channel is the usual case: play it in both ears, not the left only.
        const auto source = channels == 1 && ch == 1 ? 0 : ch;

        if (source < channels)
            std::copy (workBuffer.getReadPointer (source), workBuffer.getReadPointer (source) + numSamples,
                       outputChannelData[ch]);
        else
            std::fill (outputChannelData[ch], outputChannelData[ch] + numSamples, 0.0f);
    }

    for (const auto metadata : midiBuffer)
    {
        if (metadata.numBytes < 3)
            continue;

        // Not getMessage().getRawData(): that points into a temporary.
        const auto* raw = metadata.data;

        MidiEvent event;
        event.sampleIndex = samplesProcessed + metadata.samplePosition;
        event.status      = raw[0];
        event.data1       = raw[1];
        event.data2       = raw[2];

        midiQueue.push (event);
        recorder.record (event);
    }

    samplesProcessed += numSamples;
}

void StandaloneApp::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshShellState();
}

void StandaloneApp::timerCallback()
{
    // During the take, or a long one overflows the queue and loses events.
    recorder.drain();

    // Ports come and go, but rebuilding the list while the user has the popup
    // open would be rude, so only react when the set of ports actually changed.
    juce::StringArray identifiers;

    for (const auto& device : juce::MidiOutput::getAvailableDevices())
        identifiers.add (device.identifier);

    if (identifiers != knownMidiIdentifiers)
    {
        knownMidiIdentifiers = identifiers;
        refreshMidiPorts();
        refreshShellState();
    }
}

void StandaloneApp::refreshMidiPorts()
{
    auto& shell = processor.shellState();

    shell.midiOutputs.clear();

    if (hasVirtualPort)
        shell.midiOutputs.emplace_back ("Dubli (virtual port)", virtualPortId.toStdString());

    for (const auto& device : juce::MidiOutput::getAvailableDevices())
        shell.midiOutputs.emplace_back (device.name.toStdString(), device.identifier.toStdString());

    // The chosen port may have been unplugged; say so rather than pretending.
    const auto stillThere = std::any_of (shell.midiOutputs.begin(), shell.midiOutputs.end(),
                                         [this] (const auto& port)
                                         {
                                             return port.second == currentMidiIdentifier.toStdString();
                                         });

    if (currentMidiIdentifier.isNotEmpty() && ! stillThere)
    {
        std::cerr << "[dubli] MIDI port disappeared: " << currentMidiIdentifier << std::endl;
        openMidiPort ({});
    }

    shell.midiOutput = currentMidiIdentifier.toStdString();
}

void StandaloneApp::refreshShellState()
{
    auto& shell = processor.shellState();
    shell.standalone = true;

    shell.inputDevices.clear();
    shell.outputDevices.clear();

    for (auto* type : deviceManager.getAvailableDeviceTypes())
    {
        if (type->getTypeName() != deviceManager.getCurrentAudioDeviceType())
            continue;

        type->scanForDevices();

        for (const auto& name : type->getDeviceNames (true))
            shell.inputDevices.push_back (name.toStdString());

        for (const auto& name : type->getDeviceNames (false))
            shell.outputDevices.push_back (name.toStdString());
    }

    shell.inputChannels.clear();
    shell.activeInputChannels.clear();
    shell.sampleRates.clear();
    shell.bufferSizes.clear();

    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        // CoreAudio pairs separate input and output devices under the output's
        // name, so the setup is the only place the real input name lives.
        const auto setup = deviceManager.getAudioDeviceSetup();
        shell.inputDevice  = setup.inputDeviceName.toStdString();
        shell.outputDevice = setup.outputDeviceName.toStdString();
        shell.sampleRate   = device->getCurrentSampleRate();
        shell.bufferSize   = device->getCurrentBufferSizeSamples();
        shell.inputLatencySamples  = device->getInputLatencyInSamples();
        shell.outputLatencySamples = device->getOutputLatencyInSamples();

        for (const auto& name : device->getInputChannelNames())
            shell.inputChannels.push_back (name.toStdString());

        const auto active = device->getActiveInputChannels();

        for (int i = 0; i < static_cast<int> (shell.inputChannels.size()); ++i)
            if (active[i])
                shell.activeInputChannels.push_back (i);

        for (const auto rate : device->getAvailableSampleRates())
            shell.sampleRates.push_back (rate);

        for (const auto size : device->getAvailableBufferSizes())
            shell.bufferSizes.push_back (size);
    }
    else
    {
        shell.inputDevice.clear();
        shell.outputDevice.clear();
        shell.sampleRate = 0.0;
        shell.bufferSize = 0;
        shell.inputLatencySamples  = 0;
        shell.outputLatencySamples = 0;
    }

    shell.midiOutput = currentMidiIdentifier.toStdString();
    shell.recording  = recorder.isRecording();
}

void StandaloneApp::openMidiPort (const juce::String& identifier)
{
    currentMidiIdentifier = identifier;

    // Close the old port first: the virtual port cannot exist twice.
    midiSender->setOutput (nullptr);

    if (identifier.isEmpty())
        return;

    auto output = hasVirtualPort && identifier == virtualPortId ? juce::MidiOutput::createNewDevice ("Dubli")
                                                                : juce::MidiOutput::openDevice (identifier);

    if (output == nullptr)
    {
        // Only persist a port that actually opened, so a failed open is not
        // retried silently on every launch.
        std::cerr << "[dubli] could not open MIDI port: " << identifier << std::endl;
        currentMidiIdentifier.clear();
        return;
    }

    midiSender->setOutput (std::move (output));
}

void StandaloneApp::applyDeviceSetup (const std::function<void (juce::AudioDeviceManager::AudioDeviceSetup&)>& change)
{
    auto setup = deviceManager.getAudioDeviceSetup();
    change (setup);

    const auto error = deviceManager.setAudioDeviceSetup (setup, true);

    if (error.isNotEmpty())
        std::cerr << "[dubli] device change failed: " << error << std::endl;

    refreshShellState();
    saveSettings();
}

void StandaloneApp::startRecording()
{
    auto* device = deviceManager.getCurrentAudioDevice();

    recorder.start (device != nullptr ? device->getCurrentSampleRate() : 48000.0);
    refreshShellState();
}

void StandaloneApp::stopRecording()
{
    recorder.stop();
    recorder.drain();

    refreshShellState();

    if (recorder.getEventCount() == 0)
    {
        std::cerr << "[dubli] nothing was recorded" << std::endl;
        return;
    }

    if (recorder.getDroppedCount() > 0)
        std::cerr << "[dubli] " << recorder.getDroppedCount() << " events were dropped" << std::endl;

    takeChooser = std::make_unique<juce::FileChooser> ("Save the take",
                                                       juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                                            .getChildFile ("dubli-take.mid"),
                                                       "*.mid");

    // Asynchronous, so the message thread is never blocked in a modal loop.
    juce::Component::SafePointer<StandaloneApp> safe (this);

    takeChooser->launchAsync (juce::FileBrowserComponent::saveMode
                                 | juce::FileBrowserComponent::canSelectFiles,
                             [safe] (const juce::FileChooser& fc)
                             {
                                 if (safe == nullptr)
                                     return;

                                 const auto file = fc.getResult();

                                 if (file == juce::File{})
                                     return;

                                 const auto written = safe->recorder.writeToFile (file.getFullPathName().toStdString());

                                 std::cerr << "[dubli] "
                                           << (written ? "saved take to " : "could not write ")
                                           << file.getFullPathName() << std::endl;
                             });
}

void StandaloneApp::handleCommand (const ShellCommand& command)
{
    if (command.type == "requestState")
    {
        refreshShellState();
        return;
    }

    if (command.type == "setInputDevice")
    {
        applyDeviceSetup ([&command] (auto& setup)
        {
            // The old device's channel choice may not exist on the new one, which would leave it silent.
            setup.inputDeviceName = command.text;
            setup.useDefaultInputChannels = false;
            setup.inputChannels.clear();
            setup.inputChannels.setBit (0);
        });
        return;
    }

    if (command.type == "setOutputDevice")
    {
        applyDeviceSetup ([&command] (auto& setup) { setup.outputDeviceName = command.text; });
        return;
    }

    if (command.type == "setInputChannels")
    {
        applyDeviceSetup ([&command] (auto& setup)
        {
            setup.useDefaultInputChannels = false;
            setup.inputChannels.clear();

            for (const auto channel : command.channels)
                setup.inputChannels.setBit (channel);
        });
        return;
    }

    if (command.type == "setSampleRate")
    {
        applyDeviceSetup ([&command] (auto& setup) { setup.sampleRate = command.number; });
        return;
    }

    if (command.type == "setBufferSize")
    {
        applyDeviceSetup ([&command] (auto& setup)
        {
            setup.bufferSize = static_cast<int> (command.number);
        });
        return;
    }

    if (command.type == "setMidiOutput")
    {
        openMidiPort (command.text);
        refreshShellState();
        saveSettings();
        return;
    }

    if (command.type == "setCalibrated")
    {
        processor.shellState().calibrated = true;
        refreshShellState();
        saveSettings();
        return;
    }

    if (command.type == "startRecording")
    {
        startRecording();
        return;
    }

    if (command.type == "stopRecording")
    {
        stopRecording();
        return;
    }
}

void StandaloneApp::saveSettings()
{
    if (settings == nullptr)
        return;

    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        const auto setup = deviceManager.getAudioDeviceSetup();
        settings->setValue ("audioInputDevice", setup.inputDeviceName);
        settings->setValue ("audioOutputDevice", setup.outputDeviceName);
        settings->setValue ("sampleRate", device->getCurrentSampleRate());
        settings->setValue ("bufferSize", device->getCurrentBufferSizeSamples());
        settings->setValue ("inputChannels", setup.inputChannels.toString (2));
    }

    // Parameters too, so a calibration and every other setting survive a
    // restart the way a DAW session keeps them for the plugin.
    juce::MemoryBlock parameters;
    processor.getStateInformation (parameters);
    settings->setValue ("parameters", parameters.toBase64Encoding());
    settings->setValue ("calibrated", processor.shellState().calibrated);

    settings->setValue ("midiOutput", currentMidiIdentifier);
    settings->saveIfNeeded();
}

void StandaloneApp::loadSettings()
{
    if (settings == nullptr)
        return;

    // "audioDevice" is the single name older versions saved for both sides.
    const auto legacyName = settings->getValue ("audioDevice");
    const auto inputName  = settings->getValue ("audioInputDevice", legacyName);
    const auto outputName = settings->getValue ("audioOutputDevice", legacyName);

    if (inputName.isNotEmpty() || outputName.isNotEmpty())
    {
        juce::AudioDeviceManager::AudioDeviceSetup setup;
        setup.inputDeviceName  = inputName;
        setup.outputDeviceName = outputName;
        setup.sampleRate       = settings->getDoubleValue ("sampleRate", 48000.0);
        setup.bufferSize       = settings->getIntValue ("bufferSize", 256);

        const auto channels = settings->getValue ("inputChannels");

        if (channels.isNotEmpty())
        {
            setup.useDefaultInputChannels = false;
            setup.inputChannels.parseString (channels, 2);
        }

        // The manager has no device type yet, so setAudioDeviceSetup() would
        // fail and the defaults would win; initialise with the saved setup.
        const auto error = deviceManager.initialise (1, 2, nullptr, true, {}, &setup);

        if (error.isNotEmpty())
            std::cerr << "[dubli] could not reopen the saved device: " << error << std::endl;
    }

    juce::MemoryBlock parameters;

    if (parameters.fromBase64Encoding (settings->getValue ("parameters")) && parameters.getSize() > 0)
        processor.setStateInformation (parameters.getData(), static_cast<int> (parameters.getSize()));

    processor.shellState().calibrated = settings->getBoolValue ("calibrated", false);

    // A first launch sends to the app's own port; a saved choice, even None, stays.
    openMidiPort (settings->getValue ("midiOutput", hasVirtualPort ? virtualPortId : juce::String()));
}

} // namespace dubli
