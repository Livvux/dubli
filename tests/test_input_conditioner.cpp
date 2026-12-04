// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/InputConditioner.h"
#include "alloc_counter.h"
#include "signals.h"

#include <cmath>
#include <vector>

using namespace dubli;

namespace
{
constexpr double sampleRate = 48000.0;

float rmsOf (const std::vector<float>& buffer, int from, int to)
{
    double sum = 0.0;

    for (int i = from; i < to; ++i)
        sum += static_cast<double> (buffer[i]) * static_cast<double> (buffer[i]);

    const auto count = to - from;
    return static_cast<float> (std::sqrt (sum / static_cast<double> (count > 0 ? count : 1)));
}

/** Amplitude of a sine whose RMS level is the given dB value. */
float ampForRmsDb (float db)
{
    return std::pow (10.0f, (db + 3.0103f) / 20.0f);
}

std::vector<float> makeSine (double hz, float amplitude, int numSamples)
{
    std::vector<float> buffer (static_cast<std::size_t> (numSamples));
    dubli::test::addSine (buffer, 0, numSamples, sampleRate, hz, amplitude);
    return buffer;
}
} // namespace

TEST_CASE ("high-pass removes DC")
{
    InputConditioner conditioner;
    conditioner.prepare (sampleRate, 64);

    EngineParams params;
    params.hpfHz = 70.0f;
    params.inputGainDb = 0.0f;

    std::vector<float> buffer (48000, 1.0f);
    conditioner.process (buffer.data(), static_cast<int> (buffer.size()), params);

    CHECK (std::fabs (buffer[47999]) < 0.01f);
}

TEST_CASE ("gain is applied accurately")
{
    InputConditioner conditioner;
    conditioner.prepare (sampleRate, 64);

    EngineParams params;
    params.hpfHz = 20.0f;
    params.inputGainDb = 6.0f;

    auto buffer = makeSine (1000.0, 0.25f, 48000);
    const auto inputRms = rmsOf (buffer, 24000, 48000);

    conditioner.process (buffer.data(), static_cast<int> (buffer.size()), params);
    const auto outputRms = rmsOf (buffer, 24000, 48000);

    CHECK (outputRms / inputRms == doctest::Approx (2.0f).epsilon (0.01));
}

TEST_CASE ("high-pass attenuates frequencies below the cutoff")
{
    InputConditioner conditioner;
    conditioner.prepare (sampleRate, 64);

    EngineParams params;
    params.hpfHz = 200.0f;
    params.inputGainDb = 0.0f;

    auto buffer = makeSine (20.0, 0.5f, 48000);
    const auto inputRms = rmsOf (buffer, 24000, 48000);

    conditioner.process (buffer.data(), static_cast<int> (buffer.size()), params);
    const auto outputRms = rmsOf (buffer, 24000, 48000);

    // Two decades below cutoff: a 2nd-order Butterworth gives roughly -40 dB.
    CHECK (outputRms / inputRms < 0.02f);
}

TEST_CASE ("high-pass passes frequencies well above the cutoff")
{
    InputConditioner conditioner;
    conditioner.prepare (sampleRate, 64);

    EngineParams params;
    params.hpfHz = 70.0f;
    params.inputGainDb = 0.0f;

    auto buffer = makeSine (1000.0, 0.5f, 48000);
    const auto inputRms = rmsOf (buffer, 24000, 48000);

    conditioner.process (buffer.data(), static_cast<int> (buffer.size()), params);
    const auto outputRms = rmsOf (buffer, 24000, 48000);

    CHECK (outputRms / inputRms == doctest::Approx (1.0f).epsilon (0.01));
}

TEST_CASE ("gate opens at the threshold and closes below it, with hysteresis")
{
    InputConditioner conditioner;
    conditioner.prepare (sampleRate, 64);

    EngineParams params;
    params.hpfHz = 20.0f;
    params.gateThresholdDb = -30.0f;

    // Above the threshold: opens.
    auto loud = makeSine (1000.0, ampForRmsDb (-25.0f), 24000);
    conditioner.process (loud.data(), 24000, params);
    CHECK (conditioner.isGateOpen());

    // Below the open threshold but above the close threshold: stays open.
    auto mid = makeSine (1000.0, ampForRmsDb (-31.0f), 24000);
    conditioner.process (mid.data(), 24000, params);
    CHECK (conditioner.isGateOpen());

    // Below the close threshold: closes.
    auto quiet = makeSine (1000.0, ampForRmsDb (-40.0f), 24000);
    conditioner.process (quiet.data(), 24000, params);
    CHECK_FALSE (conditioner.isGateOpen());
}

TEST_CASE ("gate stays closed in silence")
{
    InputConditioner conditioner;
    conditioner.prepare (sampleRate, 64);

    EngineParams params;
    std::vector<float> silence (4800, 0.0f);
    conditioner.process (silence.data(), 4800, params);

    CHECK_FALSE (conditioner.isGateOpen());
}

TEST_CASE ("meters report peak and rms")
{
    InputConditioner conditioner;
    conditioner.prepare (sampleRate, 64);

    EngineParams params;
    params.hpfHz = 20.0f;
    params.inputGainDb = 0.0f;

    auto buffer = makeSine (1000.0, 0.5f, 48000);
    conditioner.process (buffer.data(), 48000, params);

    CHECK (conditioner.getPeakDb() == doctest::Approx (-6.02f).epsilon (0.02));
    CHECK (conditioner.getRmsDb()  == doctest::Approx (-9.03f).epsilon (0.02));
    CHECK (conditioner.getLevelDb() == doctest::Approx (-9.03f).epsilon (0.02));
}

TEST_CASE ("reset clears the gate and the meters")
{
    InputConditioner conditioner;
    conditioner.prepare (sampleRate, 64);

    EngineParams params;
    params.gateThresholdDb = -40.0f;

    auto buffer = makeSine (1000.0, 0.5f, 24000);
    conditioner.process (buffer.data(), 24000, params);
    REQUIRE (conditioner.isGateOpen());

    conditioner.reset();

    CHECK_FALSE (conditioner.isGateOpen());
    CHECK (conditioner.getPeakDb() < -90.0f);
    CHECK (conditioner.getRmsDb() < -90.0f);
}

TEST_CASE ("process does not allocate")
{
    InputConditioner conditioner;
    conditioner.prepare (sampleRate, 64);

    EngineParams params;
    auto buffer = makeSine (440.0, 0.3f, 4096);

    conditioner.process (buffer.data(), 4096, params);   // warm-up

    dubli::test::resetAllocationCount();
    conditioner.process (buffer.data(), 4096, params);

    CHECK (dubli::test::allocationCount() == 0);
}
