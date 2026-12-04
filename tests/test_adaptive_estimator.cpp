// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/AdaptiveYinEstimator.h"
#include "dubli/NoteMath.h"
#include "alloc_counter.h"
#include "signals.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace dubli;

namespace
{
constexpr double sampleRate = 48000.0;
constexpr double twoPi = 6.283185307179586476925286766559;

struct RunResult
{
    PitchEstimate last;
    int produced   = 0;
    int windowSize = 0;
};

RunResult run (AdaptiveYinEstimator& estimator, const std::vector<float>& audio, int blockSize)
{
    PitchEstimate buffer[32];
    RunResult result;

    for (int offset = 0; offset < static_cast<int> (audio.size()); offset += blockSize)
    {
        const auto count = std::min (blockSize, static_cast<int> (audio.size()) - offset);
        const auto produced = estimator.process (audio.data() + offset, count, offset, buffer, 32);

        for (int i = 0; i < produced; ++i)
            result.last = buffer[i];

        result.produced += produced;
    }

    result.windowSize = estimator.getLastWindowSize();
    return result;
}

std::vector<float> makeSine (double hz, int numSamples)
{
    std::vector<float> audio (static_cast<std::size_t> (numSamples));
    dubli::test::addSine (audio, 0, numSamples, sampleRate, hz, 0.5f);
    return audio;
}

PitchEstimatorSettings makeSettings (float lowHz = 65.0f, float highHz = 1500.0f, float confidence = 0.7f)
{
    PitchEstimatorSettings settings;
    settings.pitchRangeLowHz  = lowHz;
    settings.pitchRangeHighHz = highHz;
    settings.minConfidence    = confidence;
    return settings;
}

/** Exponential glide with 12 harmonics, for hunting octave errors. */
std::vector<float> makeGlide (double fromHz, double toHz, int numSamples)
{
    std::vector<float> audio (static_cast<std::size_t> (numSamples));

    auto phase = 0.0;

    for (int i = 0; i < numSamples; ++i)
    {
        const auto t  = static_cast<double> (i) / static_cast<double> (numSamples);
        const auto hz = fromHz * std::pow (toHz / fromHz, t);

        phase += twoPi * hz / sampleRate;

        auto sample = 0.0;
        for (int h = 1; h <= 12; ++h)
            sample += std::sin (phase * static_cast<double> (h)) / static_cast<double> (h);

        audio[static_cast<std::size_t> (i)] = static_cast<float> (sample) * 0.3f;
    }

    return audio;
}
} // namespace

TEST_CASE ("AdaptiveYinEstimator picks the shortest window that can resolve the pitch")
{
    AdaptiveYinEstimator estimator;
    estimator.prepare (sampleRate, 64);
    estimator.setSettings (makeSettings());

    struct Case { double hz; int expectedWindow; };

    for (const auto& c : { Case { 600.0, 256 }, Case { 300.0, 512 }, Case { 150.0, 1024 }, Case { 80.0, 2048 } })
    {
        const auto audio  = makeSine (c.hz, 48000);
        const auto result = run (estimator, audio, 64);

        CHECK (result.last.f0Hz > 0.0f);
        CHECK (std::fabs (centsBetween (result.last.f0Hz, static_cast<float> (c.hz))) <= 10.0f);
        CHECK (result.windowSize == c.expectedWindow);
    }
}

TEST_CASE ("the longest window only runs when the pitch range needs it")
{
    AdaptiveYinEstimator estimator;
    estimator.prepare (sampleRate, 64);

    estimator.setSettings (makeSettings());
    CHECK (estimator.getEnabledWindowCount() == 4);

    estimator.setSettings (makeSettings (40.0f));
    CHECK (estimator.getEnabledWindowCount() == 5);

    const auto audio  = makeSine (45.0, 48000);
    const auto result = run (estimator, audio, 64);

    CHECK (result.windowSize == 4096);
    CHECK (std::fabs (centsBetween (result.last.f0Hz, 45.0f)) <= 10.0f);
}

TEST_CASE ("octave errors stay rare on a glide")
{
    AdaptiveYinEstimator estimator;
    estimator.prepare (sampleRate, 64);
    estimator.setSettings (makeSettings());

    const auto audio = makeGlide (100.0, 800.0, 48000 * 4);

    PitchEstimate buffer[32];
    int frames = 0;
    int errors = 0;

    for (int offset = 0; offset < static_cast<int> (audio.size()); offset += 64)
    {
        const auto count = std::min (64, static_cast<int> (audio.size()) - offset);
        const auto produced = estimator.process (audio.data() + offset, count, offset, buffer, 32);

        for (int i = 0; i < produced; ++i)
        {
            const auto t = static_cast<double> (buffer[i].sampleIndex) / static_cast<double> (audio.size());
            const auto expected = 100.0 * std::pow (8.0, t);

            ++frames;

            if (buffer[i].f0Hz <= 0.0f
                || std::fabs (centsBetween (buffer[i].f0Hz, static_cast<float> (expected))) > 300.0f)
                ++errors;
        }
    }

    CHECK (frames > 1000);
    CHECK (errors <= frames / 100);   // at most one frame in a hundred
}

TEST_CASE ("estimates do not depend on the block size")
{
    const auto audio = makeSine (220.0, 48000);

    AdaptiveYinEstimator small;
    small.prepare (sampleRate, 64);
    small.setSettings (makeSettings());

    AdaptiveYinEstimator large;
    large.prepare (sampleRate, 1024);
    large.setSettings (makeSettings());

    const auto a = run (small, audio, 64);
    const auto b = run (large, audio, 1024);

    CHECK (a.produced == b.produced);
    CHECK (a.last.sampleIndex == b.last.sampleIndex);
    CHECK (a.last.f0Hz == doctest::Approx (b.last.f0Hz).epsilon (1e-4));
}

TEST_CASE ("silence produces no pitch")
{
    AdaptiveYinEstimator estimator;
    estimator.prepare (sampleRate, 64);
    estimator.setSettings (makeSettings());

    const std::vector<float> silence (48000, 0.0f);
    const auto result = run (estimator, silence, 64);

    CHECK (result.last.f0Hz == 0.0f);
    CHECK (result.last.confidence == 0.0f);
}

TEST_CASE ("process does not allocate")
{
    AdaptiveYinEstimator estimator;
    estimator.prepare (sampleRate, 64);
    estimator.setSettings (makeSettings());

    const auto audio = makeSine (220.0, 2048);
    PitchEstimate buffer[32];

    estimator.process (audio.data(), 2048, 0, buffer, 32);   // warm-up

    dubli::test::resetAllocationCount();

    for (int i = 0; i < 20; ++i)
        estimator.process (audio.data(), 2048, 0, buffer, 32);

    CHECK (dubli::test::allocationCount() == 0);
}

TEST_CASE ("the adaptive estimator is cheap enough to be plausible")
{
    AdaptiveYinEstimator estimator;
    estimator.prepare (sampleRate, 64);
    estimator.setSettings (makeSettings());

    const auto audio = makeSine (220.0, 48000);   // one second
    PitchEstimate buffer[32];

    const auto start = std::chrono::steady_clock::now();

    for (int offset = 0; offset < 48000; offset += 64)
        estimator.process (audio.data() + offset, 64, offset, buffer, 32);

    const auto elapsed = std::chrono::steady_clock::now() - start;
    const auto seconds = std::chrono::duration<double> (elapsed).count();

    std::printf ("\n[bench] AdaptiveYinEstimator: %.2f%% of one core for real-time audio\n",
                seconds * 100.0);

    // The real budget is asserted by dubli_bench; this only catches regressions
    // that would make the estimator obviously unusable.
    CHECK (seconds * 100.0 < 30.0);
}
