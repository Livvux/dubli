// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "dubli/Types.h"

namespace dubli
{

/** Marks the hops where a new note probably starts.

    Two signals are used: a level rise (a fast envelope against a slow one) and
    a pitch step (a jump of more than a semitone or so within a short window).
    The note tracker decides what to do with the result; this stage only reports
    it. */
class OnsetDetector
{
public:
    static constexpr float  riseThresholdDb     = 6.0f;
    static constexpr float  pitchStepCents      = 80.0f;
    static constexpr double fastTimeSeconds     = 0.005;

    /** The slow envelope has to be much slower than the fast one. With 50 ms a
        10 dB level step peaks at only 5.6 dB of rise, because both envelopes
        converge at similar rates, so it never reaches the 6 dB threshold. At
        200 ms the same step registers at 6.3 dB. */
    static constexpr double slowTimeSeconds     = 0.200;

    static constexpr double minIntervalSeconds  = 0.040;
    static constexpr double pitchWindowSeconds  = 0.020;

    void prepare (double sampleRate, int hopSize);
    void reset() noexcept;

    /** Fills frame.onset and frame.onsetStrength. Never allocates. */
    void process (HopFrame& frame) noexcept;

private:
    static constexpr int historySize = 16;

    float fastLevel = 0.0f;
    float slowLevel = 0.0f;
    float fastCoeff = 0.0f;
    float slowCoeff = 0.0f;

    float previousRiseDb = 0.0f;
    bool  primed         = false;   ///< envelopes seeded from the first frame

    int minIntervalHops = 0;
    int pitchWindowHops = 0;
    int hopsSinceOnset  = 0;

    float history[historySize] = {};
    int   historyCount = 0;
    int   historyIndex = 0;
};

} // namespace dubli
