// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "dubli/PitchEstimator.h"
#include "dubli/YinWindow.h"

#include <vector>

namespace dubli
{

/** Multi-window YIN estimator.

    Several analysis windows run side by side, from very short to long. The
    shortest window that can resolve the pitch it sees wins, which keeps latency
    low for high notes while still reaching the bottom octaves. An octave guard
    stops the estimate jumping by a factor of two on ambiguous frames. */
class AdaptiveYinEstimator : public PitchEstimator
{
public:
    static constexpr int maxWindows = 5;

    /** Below this confidence an octave-sized jump is treated as suspicious. */
    static constexpr float octaveGuardConfidence = 0.85f;

    /** Two neighbouring windows must agree this closely for the shorter one to
        be trusted on its own. */
    static constexpr float agreementCents = 50.0f;

    void prepare (double sampleRate, int maxBlockSize) override;

    int process (const float* mono, int numSamples, int64_t startSample,
                 PitchEstimate* out, int maxOut) override;

    void setSettings (const PitchEstimatorSettings& settings) noexcept override;

    int getHopSize() const noexcept override { return hopSize; }

    int latencySamples() const override { return lastWindowSize; }

    const char* name() const override { return "adaptive-yin"; }

    int getEnabledWindowCount() const noexcept { return enabledWindows; }
    int getWindowSize (int index) const noexcept;
    int getLastWindowSize() const noexcept     { return lastWindowSize; }

private:
    void analyseHop (int64_t endSample, PitchEstimate& estimate) noexcept;

    double sampleRate = 48000.0;
    int    hopSize    = 128;

    std::vector<YinWindow> windows;
    int windowSizes[maxWindows] = {};
    int enabledWindows = 0;

    /** Contiguous sliding buffer: the most recent maxWindow samples always end
        at writeIndex, so any window can read a contiguous frame. */
    std::vector<float> buffer;
    int maxWindow  = 0;
    int writeIndex = 0;

    int64_t samplesSinceHop = 0;
    int64_t samplesSeen     = 0;   ///< real audio received, for the warm-up guard

    float minConfidence = 0.7f;

    float previousHz  = 0.0f;
    bool  hasPrevious = false;
    int   lastWindowSize = 0;

    WindowResult results[maxWindows];
};

} // namespace dubli
