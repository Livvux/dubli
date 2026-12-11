// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginProcessor.h"

#include "ParameterLayout.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace dubli
{

DubliProcessor::DubliProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Audio", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Audio", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout()),
      engine (estimator)
{
    cacheParameterPointers();

    const auto presetDirectory = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                     .getChildFile ("Dubli")
                                     .getChildFile ("Presets")
                                     .getFullPathName()
                                     .toStdString();

    presets = std::make_unique<PresetStore> (presetDirectory);
    refreshPresets();
}

void DubliProcessor::refreshPresets()
{
    if (presets == nullptr)
        return;

    presets->ensureBuiltins();
    shell.presets = presets->list();
}

float DubliProcessor::getParameterValue (int index) const noexcept
{
    if (index < 0 || index >= numParameters)
        return 0.0f;

    return rawParameters[static_cast<std::size_t> (index)]->load (std::memory_order_relaxed);
}

PresetValues DubliProcessor::currentValues() const
{
    PresetValues values;
    const auto* descriptors = getParameterDescriptors();

    values.reserve (static_cast<std::size_t> (numParameters));

    for (int i = 0; i < numParameters; ++i)
        values.emplace_back (descriptors[i].id, getParameterValue (i));

    return values;
}

void DubliProcessor::applyValues (const PresetValues& values)
{
    for (const auto& [id, value] : values)
    {
        auto* parameter = apvts.getParameter (id);

        if (parameter == nullptr)
            continue;

        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    }

    // A loaded preset must not inherit a note from before it loaded. This runs
    // on the message thread, so the audio thread ends the note.
    engine.requestFlush();
}

void DubliProcessor::handleCommand (const ShellCommand& command)
{
    if (command.type == "loadPreset")
    {
        PresetValues values;

        if (presets != nullptr && presets->load (command.text, values))
        {
            applyValues (values);
            shell.currentPreset = command.text;
        }

        return;
    }

    if (command.type == "savePreset")
    {
        if (presets != nullptr && presets->save (command.text, currentValues()))
        {
            refreshPresets();
            shell.currentPreset = command.text;
        }

        return;
    }

    if (commandHandler != nullptr)
        commandHandler (command);
}

void DubliProcessor::cacheParameterPointers()
{
    const auto* descriptors = getParameterDescriptors();

    for (int i = 0; i < numParameters; ++i)
        rawParameters[static_cast<std::size_t> (i)] = apvts.getRawParameterValue (descriptors[i].id);
}

EngineParams DubliProcessor::readParams() const noexcept
{
    EngineParams params;

    const auto value = [this] (int index)
    {
        return rawParameters[static_cast<std::size_t> (index)]->load (std::memory_order_relaxed);
    };

    const auto whole = [&value] (int index)
    {
        return static_cast<int> (std::lround (value (index)));
    };

    params.bypass             = value (paramBypass) > 0.5f;
    params.inputGainDb        = value (paramInputGainDb);
    params.hpfHz              = value (paramHpfHz);
    params.gateThresholdDb    = value (paramGateThresholdDb);
    params.sensitivity        = value (paramSensitivity);
    params.stabilization      = value (paramStabilization);
    params.latencyMode        = static_cast<LatencyMode> (whole (paramLatencyMode));
    params.pitchRangeLowHz    = value (paramPitchRangeLowHz);
    params.pitchRangeHighHz   = value (paramPitchRangeHighHz);
    params.noteMode           = static_cast<NoteMode> (whole (paramNoteMode));
    params.chordType          = static_cast<ChordType> (whole (paramChordType));
    params.legatoMode         = static_cast<LegatoMode> (whole (paramLegatoMode));
    params.bendRangeSemitones = whole (paramBendRangeSemitones);
    params.bendDeadZoneCents  = value (paramBendDeadZoneCents);
    params.bendAnchor         = value (paramBendAnchor) > 0.5f;
    params.velocityMode       = static_cast<VelocityMode> (whole (paramVelocityMode));
    params.fixedVelocity      = whole (paramFixedVelocity);
    params.scaleRoot          = whole (paramScaleRoot);
    params.scaleType          = static_cast<ScaleType> (whole (paramScaleType));
    params.octaveShift        = whole (paramOctaveShift);
    params.transpose          = whole (paramTranspose);
    params.midiChannel        = whole (paramMidiChannel);

    return params;
}

MonitorSettings DubliProcessor::readMonitorSettings() const noexcept
{
    MonitorSettings settings;

    const auto value = [this] (int index)
    {
        return rawParameters[static_cast<std::size_t> (index)]->load (std::memory_order_relaxed);
    };

    settings.synthEnabled       = value (paramMonitorSynth) > 0.5f;
    settings.synthLevelDb       = value (paramMonitorSynthLevelDb);
    settings.passThrough        = value (paramInputPassThrough) > 0.5f;
    settings.passThroughLevelDb = value (paramInputPassThroughLevelDb);

    return settings;
}

bool DubliProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    const auto acceptable = [] (const juce::AudioChannelSet& set)
    {
        return set == juce::AudioChannelSet::mono() || set == juce::AudioChannelSet::stereo();
    };

    return acceptable (in) && acceptable (out);
}

void DubliProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    monitorSynth.prepare (sampleRate, samplesPerBlock);

    // Some hosts send larger blocks than they announce; growing the buffer then
    // would allocate on the audio thread.
    monoScratch.setSize (1, std::max (samplesPerBlock, 8192));
    samplesProcessed = 0;
}

void DubliProcessor::releaseResources()
{
    // Nothing can be sent through the host bus from here. The next block, or
    // the next prepareToPlay(), ends any sounding note.
    engine.requestFlush();
    monitorSynth.allNotesOff();
}

void DubliProcessor::spreadMonoInput (juce::AudioBuffer<float>& buffer) const noexcept
{
    // The standalone hands over fewer channels than the bus layout names.
    const auto numInputs = std::max (1, std::min (getTotalNumInputChannels(), buffer.getNumChannels()));

    for (int ch = numInputs; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, buffer.getNumSamples());
}

void DubliProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    // Nothing consumes incoming MIDI, so only generated events reach the host.
    midiMessages.clear();

    spreadMonoInput (buffer);

    const auto params   = readParams();
    const auto monitor  = readMonitorSettings();
    const auto numSamples  = buffer.getNumSamples();
    const auto numChannels = buffer.getNumChannels();

    engine.setParams (params);

    // Stopping the transport ends a held note, so nothing hangs in a host that
    // stops calling us or records only while playing.
    if (auto* playHead = getPlayHead())
    {
        if (const auto position = playHead->getPosition())
        {
            const auto playing = position->getIsPlaying();

            if (wasPlaying && ! playing)
                engine.requestFlush();

            wasPlaying = playing;
        }
    }

    // Mono-sum for analysis without touching the buffer, which stays intact
    // for the dry pass-through below.
    monoScratch.setSize (1, numSamples, false, false, true);
    monoScratch.clear();

    for (int ch = 0; ch < numChannels; ++ch)
        monoScratch.addFrom (0, 0, buffer, ch, 0, numSamples, 1.0f / static_cast<float> (numChannels));

    hostSink.beginBlock (&midiMessages, samplesProcessed, numSamples);
    engine.process (monoScratch.getReadPointer (0), numSamples, samplesProcessed, hostSink);
    samplesProcessed += numSamples;

    // Dry pass-through at its own level.
    const auto passThroughGain = monitor.passThrough
                               ? juce::Decibels::decibelsToGain (monitor.passThroughLevelDb)
                               : 0.0f;

    for (int ch = 0; ch < numChannels; ++ch)
        buffer.applyGain (ch, 0, numSamples, passThroughGain);

    // Audition synth, fed from the MIDI this block just produced.
    monitorSynth.setEnabled (monitor.synthEnabled);
    monitorSynth.setLevelDb (monitor.synthLevelDb);

    if (monitor.synthEnabled)
    {
        for (const auto metadata : midiMessages)
            feedMonitor (metadata.getMessage());

        monitorSynth.render (buffer.getWritePointer (0),
                             numChannels > 1 ? buffer.getWritePointer (1) : nullptr,
                             numSamples);
    }
    else
    {
        // Switched off, it hears no note-offs, so nothing may sound when it returns.
        monitorSynth.reset();
    }
}

void DubliProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    // The audio is left untouched, exactly as when active. A note that was
    // sounding when the bypass began must still end, or it hangs until the
    // plugin is re-enabled.
    midiMessages.clear();
    spreadMonoInput (buffer);

    const auto numSamples = buffer.getNumSamples();

    // A bypassed engine ends its notes, including any carried over a
    // re-prepare, and reads no audio, so silence is enough.
    auto params = readParams();
    params.bypass = true;
    engine.setParams (params);

    monoScratch.setSize (1, numSamples, false, false, true);
    monoScratch.clear();

    hostSink.beginBlock (&midiMessages, samplesProcessed, numSamples);
    engine.process (monoScratch.getReadPointer (0), numSamples, samplesProcessed, hostSink);
    samplesProcessed += numSamples;

    monitorSynth.allNotesOff();
}

void DubliProcessor::feedMonitor (const juce::MidiMessage& message) noexcept
{
    if (message.isNoteOn())
        monitorSynth.noteOn (message.getNoteNumber(), message.getVelocity());
    else if (message.isNoteOff())
        monitorSynth.noteOff (message.getNoteNumber());
}

juce::AudioProcessorEditor* DubliProcessor::createEditor()
{
    return new DubliEditor (*this);
}

void DubliProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
    {
        xml->setAttribute ("editorWidth", editorWidth.load());
        xml->setAttribute ("editorHeight", editorHeight.load());
        copyXmlToBinary (*xml, destData);
    }
}

void DubliProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    // Anything else would replace every setting with its default.
    if (auto xml = getXmlFromBinary (data, sizeInBytes); xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        editorWidth  = xml->getIntAttribute ("editorWidth");
        editorHeight = xml->getIntAttribute ("editorHeight");
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
    }

    // A restored session must not inherit a note from before it loaded. Hosts
    // call this from any thread, so the audio thread ends the note.
    engine.requestFlush();
}

} // namespace dubli

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new dubli::DubliProcessor();
}
