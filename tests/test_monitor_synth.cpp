// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/MonitorSynth.h"
#include "alloc_counter.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace dubli;

namespace
{
constexpr double sampleRate = 48000.0;

float peakOf (const std::vector<float>& buffer)
{
    auto peak = 0.0f;

    for (const auto value : buffer)
        peak = std::max (peak, std::fabs (value));

    return peak;
}

/** Peak of the last stretch only, so a decaying tail can be checked at rest. */
float peakOfTail (const std::vector<float>& buffer, int tailSamples)
{
    const auto start = static_cast<int> (buffer.size()) - tailSamples;
    auto peak = 0.0f;

    for (int i = start; i < static_cast<int> (buffer.size()); ++i)
        peak = std::max (peak, std::fabs (buffer[static_cast<std::size_t> (i)]));

    return peak;
}
} // namespace

TEST_CASE ("a note produces sound and then decays")
{
    MonitorSynth synth;
    synth.prepare (sampleRate, 64);
    synth.setEnabled (true);
    synth.setLevelDb (0.0f);

    synth.noteOn (69, 127);

    std::vector<float> left (4800, 0.0f);
    synth.render (left.data(), nullptr, 4800);

    CHECK (peakOf (left) > 0.5f);
    CHECK (peakOf (left) <= 1.3f);   // sine plus a quarter of a second harmonic

    synth.noteOff (69);

    std::vector<float> tail (48000, 0.0f);
    synth.render (tail.data(), nullptr, 48000);

    // The release takes 200 ms, so the last half second must be silent.
    CHECK (peakOfTail (tail, 24000) < 0.01f);
}

TEST_CASE ("all notes off silences the synth")
{
    MonitorSynth synth;
    synth.prepare (sampleRate, 64);
    synth.setEnabled (true);
    synth.setLevelDb (0.0f);

    synth.noteOn (60, 127);
    synth.noteOn (64, 127);
    synth.noteOn (67, 127);

    std::vector<float> warm (4800, 0.0f);
    synth.render (warm.data(), nullptr, 4800);
    REQUIRE (peakOf (warm) > 0.5f);

    synth.allNotesOff();

    std::vector<float> tail (48000, 0.0f);
    synth.render (tail.data(), nullptr, 48000);

    CHECK (peakOfTail (tail, 24000) < 0.01f);
}

TEST_CASE ("a disabled synth produces nothing")
{
    MonitorSynth synth;
    synth.prepare (sampleRate, 64);
    synth.setEnabled (false);

    synth.noteOn (69, 127);

    std::vector<float> left (4800, 0.0f);
    synth.render (left.data(), nullptr, 4800);

    CHECK (peakOf (left) == 0.0f);
}

TEST_CASE ("two notes sound together")
{
    MonitorSynth synth;
    synth.prepare (sampleRate, 64);
    synth.setEnabled (true);
    synth.setLevelDb (0.0f);

    synth.noteOn (60, 127);

    std::vector<float> one (4800, 0.0f);
    synth.render (one.data(), nullptr, 4800);
    const auto singlePeak = peakOf (one);

    synth.reset();
    synth.noteOn (60, 127);
    synth.noteOn (67, 127);

    std::vector<float> two (4800, 0.0f);
    synth.render (two.data(), nullptr, 4800);

    CHECK (peakOf (two) > singlePeak);
}

TEST_CASE ("level follows the decibel setting")
{
    const auto peakAt = [] (float decibels)
    {
        MonitorSynth synth;
        synth.prepare (sampleRate, 64);
        synth.setEnabled (true);
        synth.setLevelDb (decibels);
        synth.noteOn (69, 127);

        std::vector<float> left (4800, 0.0f);
        synth.render (left.data(), nullptr, 4800);
        return peakOf (left);
    };

    const auto loud = peakAt (0.0f);
    const auto quiet = peakAt (-12.0f);

    CHECK (quiet / loud == doctest::Approx (0.251f).epsilon (0.05));
}

TEST_CASE ("velocity scales the output")
{
    const auto peakAt = [] (int velocity)
    {
        MonitorSynth synth;
        synth.prepare (sampleRate, 64);
        synth.setEnabled (true);
        synth.setLevelDb (0.0f);
        synth.noteOn (69, velocity);

        std::vector<float> left (4800, 0.0f);
        synth.render (left.data(), nullptr, 4800);
        return peakOf (left);
    };

    CHECK (peakAt (64) / peakAt (127) == doctest::Approx (0.504f).epsilon (0.05));
}

TEST_CASE ("the synth writes to both channels")
{
    MonitorSynth synth;
    synth.prepare (sampleRate, 64);
    synth.setEnabled (true);
    synth.setLevelDb (0.0f);
    synth.noteOn (69, 127);

    std::vector<float> left (4800, 0.0f);
    std::vector<float> right (4800, 0.0f);
    synth.render (left.data(), right.data(), 4800);

    CHECK (peakOf (left) > 0.5f);
    CHECK (peakOf (right) == doctest::Approx (peakOf (left)));
}

TEST_CASE ("render does not allocate")
{
    MonitorSynth synth;
    synth.prepare (sampleRate, 64);
    synth.setEnabled (true);
    synth.noteOn (69, 127);

    std::vector<float> left (512, 0.0f);
    synth.render (left.data(), nullptr, 512);   // warm-up

    dubli::test::resetAllocationCount();

    for (int i = 0; i < 20; ++i)
        synth.render (left.data(), nullptr, 512);

    CHECK (dubli::test::allocationCount() == 0);
}
