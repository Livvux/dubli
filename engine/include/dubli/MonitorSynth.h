// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

namespace dubli
{

/** A small polyphonic audition voice, so the standalone app and the plugin can
    play back what was detected without a separate synth.

    Deliberately unambitious: a sine with a little second harmonic through a
    one-pole low-pass and a linear envelope. It is not part of the detection
    pipeline and never touches the audio thread's allocations. */
class MonitorSynth
{
public:
    static constexpr int maxVoices = 8;

    void prepare (double sampleRate, int maxBlockSize);
    void reset() noexcept;

    void setEnabled (bool shouldBeEnabled) noexcept { enabled = shouldBeEnabled; }
    bool isEnabled() const noexcept { return enabled; }

    void setLevelDb (float decibels) noexcept;

    void noteOn (int note, int velocity) noexcept;
    void noteOff (int note) noexcept;
    void allNotesOff() noexcept;

    /** Adds the synth to the two channels. Either may be null. */
    void render (float* left, float* right, int numSamples) noexcept;

private:
    struct Voice
    {
        bool  active     = false;
        int   note       = 0;
        float phase      = 0.0f;
        float phaseStep  = 0.0f;
        float envelope   = 0.0f;
        float peakGain   = 0.0f;
        float lowPass    = 0.0f;
        int   stage      = 0;   ///< 0 attack, 1 decay, 2 sustain, 3 release
        int   age        = 0;
    };

    Voice voices[maxVoices];

    double sampleRate = 48000.0;
    float  level      = 0.25f;
    bool   enabled    = false;

    float attackStep   = 0.0f;
    float decayStep    = 0.0f;
    float releaseStep  = 0.0f;
    float sustainLevel = 0.7f;
    float lowPassCoeff = 0.0f;
};

} // namespace dubli
