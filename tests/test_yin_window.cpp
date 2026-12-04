// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/YinWindow.h"
#include "dubli/NoteMath.h"
#include "alloc_counter.h"
#include "signals.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace dubli;

namespace
{
constexpr double sampleRate = 48000.0;

std::vector<float> makeSineFrame (int windowSize, double f0Hz, float amplitude)
{
    std::vector<float> frame (static_cast<std::size_t> (windowSize));
    dubli::test::addSine (frame, 0, windowSize, sampleRate, f0Hz, amplitude);
    return frame;
}

std::vector<float> makeVoiceFrame (int windowSize, double f0Hz, float amplitude,
                                   double vibratoCents = 0.0, float noise = 0.0f)
{
    std::vector<float> frame (static_cast<std::size_t> (windowSize));
    dubli::test::addVoiceLike (frame, 0, windowSize, sampleRate, f0Hz, amplitude,
                               12, vibratoCents, 5.5, noise, 4242u);
    return frame;
}

YinWindow makeWindow (int windowSize, double lowHz, double highHz)
{
    YinWindow window;
    window.prepare (sampleRate, windowSize);
    window.setLagRange (static_cast<int> (sampleRate / highHz) - 1,
                        static_cast<int> (sampleRate / lowHz) + 1);
    return window;
}
} // namespace

TEST_CASE ("YinWindow tracks pure sines across the range")
{
    auto window = makeWindow (2048, 55.0, 1500.0);

    for (double f0 : { 60.0, 82.4, 110.0, 146.8, 196.0, 220.0, 261.6, 329.6,
                       440.0, 587.3, 880.0, 1174.7, 1500.0 })
    {
        const auto frame  = makeSineFrame (2048, f0, 0.5f);
        const auto result = window.analyse (frame.data());

        CHECK (result.hasPitch);
        CHECK (std::fabs (centsBetween (result.f0Hz, static_cast<float> (f0))) <= 10.0f);
    }
}

TEST_CASE ("YinWindow tracks voice-like harmonic signals without octave errors")
{
    auto window = makeWindow (2048, 55.0, 1500.0);

    for (double f0 : { 73.4, 110.0, 196.0, 261.6, 440.0, 659.3 })
    {
        const auto frame  = makeVoiceFrame (2048, f0, 0.3f);
        const auto result = window.analyse (frame.data());

        CHECK (result.hasPitch);
        CHECK (std::fabs (centsBetween (result.f0Hz, static_cast<float> (f0))) <= 10.0f);
        CHECK (result.confidence > 0.8f);
    }
}

TEST_CASE ("YinWindow survives vibrato")
{
    auto window = makeWindow (2048, 55.0, 1500.0);

    for (double f0 : { 110.0, 220.0, 440.0 })
    {
        const auto frame  = makeVoiceFrame (2048, f0, 0.3f, 15.0);
        const auto result = window.analyse (frame.data());

        CHECK (result.hasPitch);
        // Vibrato moves the pitch inside the window, so allow for the sweep.
        CHECK (std::fabs (centsBetween (result.f0Hz, static_cast<float> (f0))) <= 30.0f);
    }
}

TEST_CASE ("YinWindow survives noise at roughly 30 dB SNR")
{
    auto window = makeWindow (2048, 55.0, 1500.0);

    for (double f0 : { 110.0, 220.0, 440.0 })
    {
        const auto frame  = makeVoiceFrame (2048, f0, 0.3f, 0.0, 0.01f);
        const auto result = window.analyse (frame.data());

        CHECK (result.hasPitch);
        CHECK (std::fabs (centsBetween (result.f0Hz, static_cast<float> (f0))) <= 15.0f);
    }
}

TEST_CASE ("YinWindow reports no pitch for silence")
{
    auto window = makeWindow (2048, 55.0, 1500.0);

    const std::vector<float> silence (2048, 0.0f);
    const auto result = window.analyse (silence.data());

    CHECK_FALSE (result.hasPitch);
    CHECK (result.f0Hz == 0.0f);
}

TEST_CASE ("YinWindow gives low confidence for white noise")
{
    auto window = makeWindow (2048, 55.0, 1500.0);

    std::vector<float> frame (2048);
    dubli::test::addNoise (frame, 0, 2048, 0.3f, 777u);

    const auto result = window.analyse (frame.data());

    CHECK (result.confidence < 0.5f);
}

TEST_CASE ("each window declares the lowest pitch it is trusted for")
{
    // The floor is a heuristic: 2.5 periods must fit. A clean sine below the
    // floor can still be detected exactly, which is precisely why the adaptive
    // estimator refuses to trust a window there.
    struct Case { int windowSize; float expectedFloorHz; };

    for (const auto& c : { Case { 256, 468.75f }, Case { 512, 234.375f },
                           Case { 1024, 117.1875f }, Case { 2048, 58.59375f },
                           Case { 4096, 29.296875f } })
    {
        YinWindow window;
        window.prepare (sampleRate, c.windowSize);
        CHECK (window.getMinReliableHz() == doctest::Approx (c.expectedFloorHz).epsilon (0.0001));
    }
}

TEST_CASE ("a short window is accurate inside its own range")
{
    auto window = makeWindow (512, 55.0, 1500.0);

    const auto frame  = makeSineFrame (512, 500.0, 0.5f);
    const auto result = window.analyse (frame.data());

    CHECK (result.hasPitch);
    CHECK (std::fabs (centsBetween (result.f0Hz, 500.0f)) <= 10.0f);
}

TEST_CASE ("a window shorter than the fundamental's needs reports a harmonic")
{
    // Measured, then asserted: for an 80 Hz tone a 512-sample window cannot
    // hold the fundamental and reports something else entirely — with
    // confidence near 1.0, which is why the adaptive estimator must never let
    // such an estimate reach the note tracker.
    {
        YinWindow window;
        window.prepare (sampleRate, 512);
        window.setLagRange (static_cast<int> (sampleRate / 1500.0) - 1,
                            static_cast<int> (sampleRate / 65.0) + 1);

        const auto result = window.analyse (makeVoiceFrame (512, 80.0, 0.3f).data());

        CHECK (std::fabs (centsBetween (result.f0Hz, 80.0f)) > 100.0f);
    }

    // The 1024-sample window does hold it, and gets it exactly right.
    {
        YinWindow window;
        window.prepare (sampleRate, 1024);
        window.setLagRange (static_cast<int> (sampleRate / 1500.0) - 1,
                            static_cast<int> (sampleRate / 65.0) + 1);

        const auto result = window.analyse (makeVoiceFrame (1024, 80.0, 0.3f).data());

        CHECK (result.hasPitch);
        CHECK (std::fabs (centsBetween (result.f0Hz, 80.0f)) <= 10.0f);
    }
}

TEST_CASE ("analyse does not allocate")
{
    auto window = makeWindow (2048, 55.0, 1500.0);
    const auto frame = makeVoiceFrame (2048, 220.0, 0.3f);

    window.analyse (frame.data());   // warm-up

    dubli::test::resetAllocationCount();

    for (int i = 0; i < 100; ++i)
        window.analyse (frame.data());

    CHECK (dubli::test::allocationCount() == 0);
}

TEST_CASE ("analyse is cheap enough for real time")
{
    auto window = makeWindow (2048, 55.0, 1500.0);
    const auto frame = makeVoiceFrame (2048, 220.0, 0.3f);

    constexpr int iterations = 2000;

    const auto start = std::chrono::steady_clock::now();

    for (int i = 0; i < iterations; ++i)
        window.analyse (frame.data());

    const auto elapsed = std::chrono::steady_clock::now() - start;
    const auto microsecondsPerFrame =
        std::chrono::duration<double, std::micro> (elapsed).count() / iterations;

    std::printf ("\n[bench] YinWindow 2048 samples: %.2f us per frame\n", microsecondsPerFrame);

    // 128-sample hop at 48 kHz means 375 frames per second, so the budget per
    // frame is 2667 us; anything near that would be a disaster.
    CHECK (microsecondsPerFrame < 500.0);
}
