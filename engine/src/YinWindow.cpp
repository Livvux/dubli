// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/YinWindow.h"

#include <algorithm>
#include <cmath>

namespace dubli
{

namespace
{
int nextPowerOfTwo (int value)
{
    auto result = 1;

    while (result < value)
        result <<= 1;

    return result;
}
} // namespace

void YinWindow::prepare (double newSampleRate, int newWindowSize)
{
    sampleRate = newSampleRate;
    windowSize = std::max (newWindowSize, 8);
    fftSize    = nextPowerOfTwo (2 * windowSize);

    fft.prepare (fftSize);

    re.assign (static_cast<std::size_t> (fftSize), 0.0f);
    im.assign (static_cast<std::size_t> (fftSize), 0.0f);
    cumulative.assign (static_cast<std::size_t> (windowSize) + 1, 0.0f);
    difference.assign (static_cast<std::size_t> (windowSize), 0.0f);
    normalised.assign (static_cast<std::size_t> (windowSize), 0.0f);

    tauMin = 1;
    tauMax = windowSize - 2;
}

void YinWindow::setLagRange (int newTauMin, int newTauMax) noexcept
{
    tauMin = std::clamp (newTauMin, 1, windowSize - 2);
    tauMax = std::clamp (newTauMax, tauMin, windowSize - 2);
}

float YinWindow::getMinReliableHz() const noexcept
{
    return 2.5f * static_cast<float> (sampleRate) / static_cast<float> (windowSize);
}

WindowResult YinWindow::analyse (const float* frame) noexcept
{
    WindowResult result;
    lastFrameRmsDb = -100.0f;

    if (frame == nullptr || windowSize < 8)
        return result;

    const auto w = windowSize;

    // Copy the frame and zero-pad to the FFT size.
    for (int i = 0; i < w; ++i)
    {
        re[static_cast<std::size_t> (i)] = frame[i];
        im[static_cast<std::size_t> (i)] = 0.0f;
    }

    for (int i = w; i < fftSize; ++i)
    {
        re[static_cast<std::size_t> (i)] = 0.0f;
        im[static_cast<std::size_t> (i)] = 0.0f;
    }

    // Cumulative energy, so the two energy terms of the difference function are O(1).
    cumulative[0] = 0.0f;

    for (int i = 0; i < w; ++i)
        cumulative[static_cast<std::size_t> (i) + 1] =
            cumulative[static_cast<std::size_t> (i)] + frame[i] * frame[i];

    const auto totalEnergy = cumulative[static_cast<std::size_t> (w)];

    if (totalEnergy <= 1.0e-12f)
        return result;   // silence

    lastFrameRmsDb = 10.0f * std::log10 (totalEnergy / static_cast<float> (w) + 1.0e-20f);

    // Correlation via FFT: inverse(|forward|^2) gives sum_j x[j] x[j+tau].
    fft.forward (re.data(), im.data());

    for (int i = 0; i < fftSize; ++i)
    {
        const auto index = static_cast<std::size_t> (i);
        const auto power = re[index] * re[index] + im[index] * im[index];
        re[index] = power;
        im[index] = 0.0f;
    }

    fft.inverse (re.data(), im.data());

    // Difference function and its cumulative mean normalisation.
    difference[0] = 0.0f;
    normalised[0] = 1.0f;

    auto runningSum = 0.0f;

    for (int tau = 1; tau <= tauMax; ++tau)
    {
        const auto energyHead = cumulative[static_cast<std::size_t> (w - tau)];
        const auto energyTail = totalEnergy - cumulative[static_cast<std::size_t> (tau)];
        const auto d = energyHead + energyTail - 2.0f * re[static_cast<std::size_t> (tau)];

        difference[static_cast<std::size_t> (tau)] = d;
        runningSum += d;

        normalised[static_cast<std::size_t> (tau)] =
            runningSum > 0.0f ? d * static_cast<float> (tau) / runningSum : 1.0f;
    }

    // First lag below the threshold, then walk down to the bottom of that valley.
    auto best = -1;

    for (int tau = tauMin; tau <= tauMax; ++tau)
    {
        if (normalised[static_cast<std::size_t> (tau)] < threshold)
        {
            best = tau;

            while (best + 1 <= tauMax
                   && normalised[static_cast<std::size_t> (best + 1)] < normalised[static_cast<std::size_t> (best)])
                ++best;

            break;
        }
    }

    if (best < 0)
    {
        // Nothing below the threshold: report the deepest minimum with low confidence.
        for (int tau = tauMin; tau <= tauMax; ++tau)
            if (best < 0 || normalised[static_cast<std::size_t> (tau)] < normalised[static_cast<std::size_t> (best)])
                best = tau;
    }

    if (best < 0)
        return result;

    // Parabolic interpolation around the minimum for sub-sample precision.
    auto refined = static_cast<float> (best);

    if (best > tauMin && best < tauMax)
    {
        const auto y0 = normalised[static_cast<std::size_t> (best - 1)];
        const auto y1 = normalised[static_cast<std::size_t> (best)];
        const auto y2 = normalised[static_cast<std::size_t> (best + 1)];
        const auto denominator = 2.0f * (y0 + y2 - 2.0f * y1);

        if (std::fabs (denominator) > 1.0e-12f)
            refined += (y0 - y2) / denominator;
    }

    refined = std::max (refined, 1.0f);

    result.f0Hz       = static_cast<float> (sampleRate) / refined;
    result.confidence = std::clamp (1.0f - normalised[static_cast<std::size_t> (best)], 0.0f, 1.0f);
    result.hasPitch   = result.f0Hz > 0.0f;

    return result;
}

} // namespace dubli
