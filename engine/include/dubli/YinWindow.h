// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "dubli/Types.h"
#include "dubli/detail/Fft.h"

#include <vector>

namespace dubli
{

/** What one analysis window found. */
struct WindowResult
{
    float f0Hz       = 0.0f;
    float confidence = 0.0f;
    bool  hasPitch   = false;
};

/** One fixed-length YIN analysis window.

    The cumulative mean normalised difference function is computed with an
    FFT-based correlation, restricted to a lag range, and refined with parabolic
    interpolation. All buffers are allocated in prepare(). */
class YinWindow
{
public:
    /** Absolute threshold on the normalised difference function. */
    static constexpr float defaultThreshold = 0.15f;

    /** @param windowSize analysis length in samples; the FFT is padded to twice it */
    void prepare (double sampleRate, int windowSize);

    /** Restricts the lag search; clamped to [1, windowSize - 2]. */
    void setLagRange (int tauMin, int tauMax) noexcept;

    void setThreshold (float newThreshold) noexcept { threshold = newThreshold; }

    /** Analyses exactly getWindowSize() samples. Never allocates. */
    WindowResult analyse (const float* frame) noexcept;

    int    getWindowSize() const noexcept  { return windowSize; }
    int    getTauMin() const noexcept      { return tauMin; }
    int    getTauMax() const noexcept      { return tauMax; }
    double getSampleRate() const noexcept  { return sampleRate; }

    /** Lowest pitch this window resolves reliably: 2.5 periods must fit. */
    float getMinReliableHz() const noexcept;

    /** RMS level in dBFS of the most recently analysed frame. */
    float getLastFrameRmsDb() const noexcept { return lastFrameRmsDb; }

private:
    double sampleRate = 48000.0;
    int    windowSize = 0;
    int    fftSize    = 0;
    int    tauMin     = 1;
    int    tauMax     = 1;
    float  threshold  = defaultThreshold;
    float  lastFrameRmsDb = -100.0f;

    detail::Fft fft;

    std::vector<float> re;          ///< fftSize
    std::vector<float> im;          ///< fftSize
    std::vector<float> cumulative;  ///< windowSize + 1, cumulative[0] == 0
    std::vector<float> difference;  ///< windowSize
    std::vector<float> normalised;  ///< windowSize
};

} // namespace dubli
