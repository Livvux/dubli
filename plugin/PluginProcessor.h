// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "dubli/AdaptiveYinEstimator.h"
#include "dubli/Engine.h"
#include "dubli/MonitorSynth.h"
#include "dubli/ParameterDescriptors.h"
#include "dubli/PresetStore.h"
#include "dubli/ShellState.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <functional>
#include <memory>

namespace dubli
{

/** The settings that shape the output but never reach the analysis path. */
struct MonitorSettings
{
    bool  synthEnabled       = false;
    float synthLevelDb       = -12.0f;
    bool  passThrough        = true;
    float passThroughLevelDb = -6.0f;
};

/** The JUCE wrapper around the engine.

    Audio comes in from the host, is mono-summed for analysis, and passes
    through to the output dry so the host can monitor and record the
    performance. Generated MIDI goes to the host's MIDI output bus. */
class DubliProcessor : public juce::AudioProcessor
{
public:
    DubliProcessor();
    ~DubliProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Dubli"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    int getNumPrograms() override                    { return 1; }
    int getCurrentProgram() override                 { return 0; }
    void setCurrentProgram (int) override            {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    /** Exposed so the editor can read telemetry and the standalone shell can
        share the same instance. */
    Engine& getEngine() noexcept { return engine; }

    /** Current parameter values, ready for the engine. */
    EngineParams readParams() const noexcept;

    /** Current monitor and pass-through settings. */
    MonitorSettings readMonitorSettings() const noexcept;

    /** Everything the interface needs to know about the shell. The standalone
        fills this in; the plugin leaves the device fields empty. */
    ShellState& shellState() noexcept { return shell; }
    const ShellState& shellState() const noexcept { return shell; }

    /** Commands from the interface that the shell itself must act on, such as
        changing the audio device. The plugin leaves this unset. */
    std::function<void (const ShellCommand&)> commandHandler;

    /** The editor's last size, saved with the session; 0 before it first opens.
        Atomic because hosts save state from any thread. */
    std::atomic<int> editorWidth { 0 }, editorHeight { 0 };

    /** Applies a command, handling presets here and forwarding the rest. */
    void handleCommand (const ShellCommand& command);

    /** Every parameter's current value, by id. Message thread. */
    PresetValues currentValues() const;

    void applyValues (const PresetValues& values);

    /** Current value of a parameter by descriptor index. Message thread. */
    float getParameterValue (int index) const noexcept;

    /** Reloads the preset list into the shell state. */
    void refreshPresets();

private:
    /** Turns the engine's absolute sample positions into offsets inside the
        block the host is currently processing. */
    class HostSink : public MidiEventSink
    {
    public:
        void beginBlock (juce::MidiBuffer* buffer, int64_t startSample, int numSamples) noexcept
        {
            target      = buffer;
            blockStart  = startSample;
            blockLength = numSamples;
        }

        void handle (const MidiEvent& event) override
        {
            if (target == nullptr || blockLength <= 0)
                return;

            const auto offset = std::clamp<int64_t> (event.sampleIndex - blockStart, 0, blockLength - 1);

            target->addEvent (juce::MidiMessage (event.status, event.data1, event.data2),
                              static_cast<int> (offset));
        }

    private:
        juce::MidiBuffer* target = nullptr;
        int64_t blockStart  = 0;
        int     blockLength = 0;
    };

    void cacheParameterPointers();

    /** A mono input on a stereo output: the host leaves garbage in the channel
        that has no input, so the input goes there too, for both ears. */
    void spreadMonoInput (juce::AudioBuffer<float>& buffer) const noexcept;
    void feedMonitor (const juce::MidiMessage& message) noexcept;

    AdaptiveYinEstimator estimator;
    Engine engine;
    MonitorSynth monitorSynth;
    HostSink hostSink;

    ShellState shell;
    std::unique_ptr<PresetStore> presets;

    std::array<std::atomic<float>*, numParameters> rawParameters {};

    juce::AudioBuffer<float> monoScratch;
    int64_t samplesProcessed = 0;
    bool    wasPlaying = false;
};

} // namespace dubli
