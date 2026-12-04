// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/OnsetDetector.h"

#include "dubli/NoteMath.h"

#include <algorithm>
#include <cmath>

namespace dubli
{

void OnsetDetector::prepare (double sampleRate, int hopSize)
{
    const auto hop = static_cast<double> (hopSize > 0 ? hopSize : 128);
    const auto hopsPerSecond = sampleRate / hop;

    const auto onePole = [hopsPerSecond] (double seconds)
    {
        return static_cast<float> (1.0 - std::exp (-1.0 / (seconds * hopsPerSecond)));
    };

    fastCoeff = onePole (fastTimeSeconds);
    slowCoeff = onePole (slowTimeSeconds);

    minIntervalHops = std::max (1, static_cast<int> (minIntervalSeconds * hopsPerSecond));
    pitchWindowHops = std::clamp (static_cast<int> (pitchWindowSeconds * hopsPerSecond), 1, historySize - 1);

    reset();
}

void OnsetDetector::reset() noexcept
{
    fastLevel = 0.0f;
    slowLevel = 0.0f;
    previousRiseDb = 0.0f;
    primed = false;
    hopsSinceOnset = minIntervalHops;   // allow an onset straight away

    for (auto& value : history)
        value = 0.0f;

    historyCount = 0;
    historyIndex = 0;
}

void OnsetDetector::process (HopFrame& frame) noexcept
{
    const auto meanSquare = std::pow (10.0f, frame.rmsDb / 10.0f);

    if (! primed)
    {
        // Seed both envelopes from the first frame. Otherwise the fast one
        // always leads the slow one at stream start and fires a spurious onset.
        fastLevel = meanSquare;
        slowLevel = meanSquare;
        primed    = true;
    }
    else
    {
        fastLevel += (meanSquare - fastLevel) * fastCoeff;
        slowLevel += (meanSquare - slowLevel) * slowCoeff;
    }

    auto riseDb = 0.0f;

    if (fastLevel > 1.0e-12f && slowLevel > 1.0e-12f)
        riseDb = 10.0f * std::log10 (fastLevel / slowLevel);

    // Only a rising crossing counts, so one level step cannot fire twice while
    // the slow envelope is still catching up.
    const auto energyOnset = riseDb > riseThresholdDb && previousRiseDb <= riseThresholdDb;
    previousRiseDb = riseDb;

    // Pitch step against the pitch a short window ago.
    auto stepCents = 0.0f;

    if (frame.gateOpen && frame.f0Hz > 0.0f && historyCount >= pitchWindowHops)
    {
        const auto olderIndex = (historyIndex - pitchWindowHops + historySize) % historySize;
        const auto olderHz = history[olderIndex];

        if (olderHz > 0.0f)
            stepCents = std::fabs (centsBetween (frame.f0Hz, olderHz));
    }

    const auto pitchStep = stepCents > pitchStepCents;

    history[historyIndex] = frame.f0Hz;
    historyIndex = (historyIndex + 1) % historySize;

    if (historyCount < historySize)
        ++historyCount;

    frame.onsetStrength = std::max (std::clamp (riseDb / 20.0f, 0.0f, 1.0f),
                                    std::clamp (stepCents / 400.0f, 0.0f, 1.0f));

    const auto wanted = energyOnset || pitchStep;

    if (wanted && hopsSinceOnset >= minIntervalHops)
    {
        frame.onset = true;
        hopsSinceOnset = 0;
    }
    else
    {
        frame.onset = false;
        ++hopsSinceOnset;
    }
}

} // namespace dubli
