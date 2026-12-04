// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/AdaptiveYinEstimator.h"

#include "dubli/NoteMath.h"

#include <algorithm>
#include <cmath>

namespace dubli
{

namespace
{
/** Window lengths at 48 kHz, shortest first. Scaled by sample rate in prepare()
    so the durations stay the same on other rates. */
constexpr int baseWindowSizes[AdaptiveYinEstimator::maxWindows] = { 256, 512, 1024, 2048, 4096 };
constexpr int baseHopSize = 128;
} // namespace

void AdaptiveYinEstimator::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;

    const auto scale = sampleRate / 48000.0;

    hopSize = std::max (16, static_cast<int> (std::lround (baseHopSize * scale)));

    windows.clear();
    windows.resize (maxWindows);

    maxWindow = 0;

    for (int w = 0; w < maxWindows; ++w)
    {
        windowSizes[w] = std::max (64, static_cast<int> (std::lround (baseWindowSizes[w] * scale)));
        windows[static_cast<std::size_t> (w)].prepare (sampleRate, windowSizes[w]);
        maxWindow = std::max (maxWindow, windowSizes[w]);
    }

    // Two blocks of the longest window: the newest maxWindow samples always sit
    // contiguously just before writeIndex.
    buffer.assign (static_cast<std::size_t> (2 * maxWindow), 0.0f);
    writeIndex = maxWindow;

    samplesSinceHop = 0;
    samplesSeen     = 0;
    previousHz      = 0.0f;
    hasPrevious     = false;
    lastWindowSize  = windowSizes[0];
    enabledWindows  = maxWindows - 1;

    // Unused, but keeps the signature honest about what the caller may pass.
    static_cast<void> (maxBlockSize);

    setSettings (PitchEstimatorSettings{});
}

int AdaptiveYinEstimator::getWindowSize (int index) const noexcept
{
    if (index < 0 || index >= maxWindows)
        return 0;

    return windowSizes[index];
}

void AdaptiveYinEstimator::setSettings (const PitchEstimatorSettings& settings) noexcept
{
    minConfidence = settings.minConfidence;

    const auto fs = static_cast<float> (sampleRate);

    const auto tauMin = std::max (1, static_cast<int> (fs / std::max (settings.pitchRangeHighHz, 1.0f)) - 1);
    const auto tauMax = static_cast<int> (fs / std::max (settings.pitchRangeLowHz, 1.0f)) + 1;

    for (int w = 0; w < maxWindows; ++w)
        windows[static_cast<std::size_t> (w)].setLagRange (tauMin, tauMax);

    // The longest window costs latency nothing else needs, so it only runs when
    // the requested range reaches below what the second-longest window resolves.
    const auto secondLongestFloor =
        windows[static_cast<std::size_t> (maxWindows - 2)].getMinReliableHz();

    enabledWindows = settings.pitchRangeLowHz < secondLongestFloor ? maxWindows : maxWindows - 1;
}

int AdaptiveYinEstimator::process (const float* mono, int numSamples, int64_t startSample,
                                   PitchEstimate* out, int maxOut)
{
    if (mono == nullptr || out == nullptr || numSamples <= 0 || maxOut <= 0)
        return 0;

    auto produced = 0;
    const auto capacity = static_cast<int> (buffer.size());

    for (int i = 0; i < numSamples; ++i)
    {
        buffer[static_cast<std::size_t> (writeIndex)] = mono[i];
        ++writeIndex;
        ++samplesSeen;

        if (writeIndex == capacity)
        {
            // Slide the newest half back to the front.
            std::copy (buffer.begin() + maxWindow, buffer.end(), buffer.begin());
            writeIndex = maxWindow;
        }

        if (++samplesSinceHop < hopSize)
            continue;

        samplesSinceHop = 0;

        if (produced >= maxOut)
            break;

        analyseHop (startSample + i + 1, out[produced]);
        ++produced;
    }

    return produced;
}

void AdaptiveYinEstimator::analyseHop (int64_t endSample, PitchEstimate& estimate) noexcept
{
    estimate = PitchEstimate{};
    estimate.sampleIndex = endSample;

    const auto frameFor = [this] (int windowSize)
    {
        return buffer.data() + (writeIndex - windowSize);
    };

    auto anyAnalysed = false;

    for (int w = 0; w < enabledWindows; ++w)
    {
        // A window that has not yet seen a full frame of real audio is looking
        // at start-up zeros mixed with the signal, which can produce a
        // confident but wrong pitch. Stay silent until it is properly filled.
        if (samplesSeen < windowSizes[w])
        {
            results[w] = WindowResult{};
            continue;
        }

        results[w] = windows[static_cast<std::size_t> (w)].analyse (frameFor (windowSizes[w]));
        anyAnalysed = true;
    }

    const auto eligible = [this] (int w)
    {
        const auto& result = results[w];

        return result.hasPitch
            && result.confidence >= minConfidence
            && result.f0Hz >= windows[static_cast<std::size_t> (w)].getMinReliableHz();
    };

    // The shortest window that is eligible AND confirmed by the next longer one.
    // A window too short to hold the fundamental will happily report a harmonic
    // of it, and that harmonic passes the short window's own floor check; the
    // longer window is what catches the mistake.
    auto chosen = -1;
    auto reliable = true;

    for (int w = 0; w + 1 < enabledWindows; ++w)
    {
        if (! eligible (w))
            continue;

        const auto& next = results[w + 1];

        if (! next.hasPitch)
            continue;

        if (std::fabs (centsBetween (next.f0Hz, results[w].f0Hz)) > agreementCents)
            continue;

        chosen = w;
        break;
    }

    // Otherwise the longest eligible window, which is the most trustworthy one.
    if (chosen < 0)
    {
        for (int w = enabledWindows - 1; w >= 0; --w)
        {
            if (eligible (w))
            {
                chosen = w;
                break;
            }
        }
    }

    if (chosen < 0)
    {
        // Nothing reliable: report the most confident estimate so the tracker
        // can hold or release, or silence when there is nothing at all.
        auto bestConfidence = -1.0f;
        auto bestWindow = 0;

        for (int w = 0; w < enabledWindows; ++w)
        {
            if (results[w].hasPitch && results[w].confidence > bestConfidence)
            {
                bestConfidence = results[w].confidence;
                bestWindow = w;
            }
        }

        if (bestConfidence < 0.0f)
        {
            estimate.rmsDb = anyAnalysed ? windows[0].getLastFrameRmsDb() : -100.0f;
            lastWindowSize = windowSizes[0];
            hasPrevious = false;
            return;
        }

        chosen   = bestWindow;
        reliable = false;
    }

    auto selected       = results[chosen];
    auto selectedWindow = windowSizes[chosen];
    auto selectedRms    = windows[static_cast<std::size_t> (chosen)].getLastFrameRmsDb();

    if (! reliable)
    {
        // This estimate failed the window's own reliability floor, which is
        // exactly what happens when a window too short to hold the fundamental
        // reports a harmonic of it instead — and it does so with high
        // confidence. Keep the pitch for the UI, but report a confidence the
        // note tracker will refuse, so it can never start a note from it.
        selected.confidence = std::min (selected.confidence, minConfidence * 0.5f);

        estimate.f0Hz       = selected.f0Hz;
        estimate.confidence = selected.confidence;
        estimate.rmsDb      = selectedRms;
        lastWindowSize      = selectedWindow;
        hasPrevious         = false;   // never let a doubtful pitch anchor the guard
        return;
    }

    // Octave guard: on an ambiguous frame, a jump of exactly an octave away
    // from the previous pitch is more likely an error than a real leap. The
    // alternative has to be clearly closer, so a genuine leap still gets through
    // once nothing plausible remains near the old pitch.
    if (hasPrevious && previousHz > 0.0f && selected.confidence < octaveGuardConfidence)
    {
        const auto ratio = selected.f0Hz / previousHz;
        const auto nearDouble = std::fabs (ratio - 2.0f) < 0.06f;
        const auto nearHalf   = std::fabs (ratio - 0.5f) < 0.015f;

        if (nearDouble || nearHalf)
        {
            const auto primaryDistance = std::fabs (std::log2 (ratio));

            auto alternative = -1;
            auto alternativeDistance = 1.0e9f;

            for (int w = 0; w < enabledWindows; ++w)
            {
                const auto& candidate = results[w];

                if (! candidate.hasPitch || candidate.confidence < minConfidence * 0.75f)
                    continue;

                const auto distance = std::fabs (std::log2 (candidate.f0Hz / previousHz));

                if (distance < alternativeDistance)
                {
                    alternativeDistance = distance;
                    alternative = w;
                }
            }

            if (alternative >= 0 && alternativeDistance < primaryDistance * 0.5f)
            {
                selected       = results[alternative];
                selectedWindow = windowSizes[alternative];
                selectedRms    = windows[static_cast<std::size_t> (alternative)].getLastFrameRmsDb();
            }
        }
    }

    estimate.f0Hz       = selected.f0Hz;
    estimate.confidence = selected.confidence;
    estimate.rmsDb      = selectedRms;

    previousHz     = selected.f0Hz;
    hasPrevious    = true;
    lastWindowSize = selectedWindow;
}

} // namespace dubli
