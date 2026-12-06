// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/OnsetDetector.h"

#include <cmath>

using namespace dubli;

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int    hopSize    = 128;

HopFrame makeFrame (int64_t sampleIndex, float f0Hz, float rmsDb, bool gateOpen = true)
{
    HopFrame frame;
    frame.sampleIndex = sampleIndex;
    frame.f0Hz        = f0Hz;
    frame.confidence  = 0.9f;
    frame.rmsDb       = rmsDb;
    frame.gateOpen    = gateOpen;
    return frame;
}
} // namespace

TEST_CASE ("a level jump fires exactly one onset")
{
    OnsetDetector detector;
    detector.prepare (sampleRate, hopSize);

    for (int i = 0; i < 20; ++i)
    {
        auto frame = makeFrame (i * hopSize, 220.0f, -60.0f);
        detector.process (frame);
        CHECK_FALSE (frame.onset);
    }

    auto onsets = 0;

    for (int i = 20; i < 80; ++i)
    {
        auto frame = makeFrame (i * hopSize, 220.0f, -20.0f);
        detector.process (frame);

        if (frame.onset)
            ++onsets;
    }

    CHECK (onsets == 1);
}

TEST_CASE ("onsets cannot fire faster than the minimum interval")
{
    OnsetDetector detector;
    detector.prepare (sampleRate, hopSize);

    auto onsets = 0;

    // The level flips every 8 hops, roughly 21 ms, which is inside the 40 ms
    // minimum interval between onsets.
    for (int i = 0; i < 120; ++i)
    {
        const auto level = ((i / 8) % 2 == 0) ? -30.0f : -20.0f;

        auto frame = makeFrame (i * hopSize, 220.0f, level);
        detector.process (frame);

        if (frame.onset)
            ++onsets;
    }

    // 120 hops is 320 ms, so at most eight onsets can fit.
    CHECK (onsets >= 1);
    CHECK (onsets <= 8);
}

TEST_CASE ("a pitch step is reported as an onset candidate")
{
    OnsetDetector detector;
    detector.prepare (sampleRate, hopSize);

    for (int i = 0; i < 20; ++i)
    {
        auto frame = makeFrame (i * hopSize, 220.0f, -20.0f);
        detector.process (frame);
    }

    auto onsets = 0;

    // 220 Hz to 277.18 Hz is 400 cents, with the level unchanged.
    for (int i = 20; i < 40; ++i)
    {
        auto frame = makeFrame (i * hopSize, 277.18f, -20.0f);
        detector.process (frame);

        if (frame.onset)
            ++onsets;
    }

    CHECK (onsets == 1);
}

TEST_CASE ("a small pitch drift is not an onset")
{
    OnsetDetector detector;
    detector.prepare (sampleRate, hopSize);

    auto onsets = 0;

    for (int i = 0; i < 40; ++i)
    {
        // 30 cents of drift over the whole run, at a constant level.
        const auto hz = 220.0f * std::pow (2.0f, 30.0f / 1200.0f * static_cast<float> (i) / 39.0f);

        auto frame = makeFrame (i * hopSize, hz, -20.0f);
        detector.process (frame);

        if (frame.onset)
            ++onsets;
    }

    CHECK (onsets == 0);
}

TEST_CASE ("onset strength stays inside the unit range")
{
    OnsetDetector detector;
    detector.prepare (sampleRate, hopSize);

    for (int i = 0; i < 60; ++i)
    {
        auto frame = makeFrame (i * hopSize, 220.0f, i < 20 ? -60.0f : -20.0f);
        detector.process (frame);

        CHECK (frame.onsetStrength >= 0.0f);
        CHECK (frame.onsetStrength <= 1.0f);
    }
}

TEST_CASE ("reset clears the pitch history")
{
    OnsetDetector detector;
    detector.prepare (sampleRate, hopSize);

    for (int i = 0; i < 20; ++i)
    {
        auto frame = makeFrame (i * hopSize, 220.0f, -20.0f);
        detector.process (frame);
    }

    detector.reset();

    // With no history there is nothing to compare against, so no pitch-step onset.
    auto frame = makeFrame (20 * hopSize, 277.18f, -20.0f);
    detector.process (frame);

    CHECK_FALSE (frame.onset);
}
