// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

#include "dubli/Recorder.h"
#include "dubli/ShellState.h"
#include "dubli/SpscQueue.h"

#include <functional>
#include <memory>

namespace dubli
{

/** The standalone shell.

    The plugin cannot choose an audio device, so this shell exists to give the
    engine a device of its own: it owns the device manager, the input channel
    selection, the MIDI output port and the recorder, and it drives the very
    same processor the plugin uses. Everything the user sees is the web
    interface; this class only keeps the shell state current and acts on the
    commands the interface sends. */
class StandaloneApp : public juce::Component,
                      private juce::AudioIODeviceCallback,
                      private juce::ChangeListener,
                      private juce::Timer
{
public:
    StandaloneApp();
    ~StandaloneApp() override;

    void resized() override;

private:
    class MidiSender;

    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                           float* const* outputChannelData, int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext& context) override;

    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;
    void changeListenerCallback (juce::ChangeBroadcaster* source) override;
    void timerCallback() override;

    void handleCommand (const ShellCommand& command);
    void refreshShellState();
    void refreshMidiPorts();
    void openMidiPort (const juce::String& identifier);
    void applyDeviceSetup (const std::function<void (juce::AudioDeviceManager::AudioDeviceSetup&)>& change);
    void startRecording();
    void stopRecording();
    void saveSettings (bool withDevice = false);
    void loadSettings();

    DubliProcessor processor;

    /** The editor is created by hand here rather than by a plugin host, so this
        is the pointer resized() must use: the processor's own active-editor
        pointer is only set by host wrappers. Declared after the processor, so
        it is destroyed before it. */
    std::unique_ptr<juce::AudioProcessorEditor> editor;

    juce::AudioDeviceManager deviceManager;

    juce::AudioBuffer<float> workBuffer;
    juce::MidiBuffer midiBuffer;

    SpscQueue<MidiEvent> midiQueue { 4096 };
    std::unique_ptr<MidiSender> midiSender;

    Recorder recorder;
    std::unique_ptr<juce::FileChooser> takeChooser;   // must outlive its asynchronous dialog

    int64_t samplesProcessed = 0;
    juce::String currentMidiIdentifier;
    juce::StringArray knownMidiIdentifiers;

    std::unique_ptr<juce::PropertiesFile> settings;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StandaloneApp)
};

} // namespace dubli
