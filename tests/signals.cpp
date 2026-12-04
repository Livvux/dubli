// SPDX-License-Identifier: AGPL-3.0-only
#include "signals.h"

#include <cmath>

namespace dubli::test
{

namespace
{
constexpr double twoPi = 6.283185307179586476925286766559;

float nextNoise (std::uint32_t& state) noexcept
{
    // Small deterministic LCG, mapped to [-1, 1].
    state = state * 1664525u + 1013904223u;
    const auto scaled = static_cast<float> (state >> 8) / 16777216.0f; // 24 bits
    return scaled * 2.0f - 1.0f;
}
} // namespace

void addVoiceLike (std::vector<float>& buffer, int startSample, int numSamples,
                   double sampleRate, double f0Hz, float amplitude, int numHarmonics,
                   double vibratoDepthCents, double vibratoRateHz, float noiseAmplitude,
                   std::uint32_t seed)
{
    std::uint32_t noiseState = seed;
    double phase = 0.0;

    for (int i = 0; i < numSamples; ++i)
    {
        const auto index = startSample + i;
        if (index < 0 || index >= static_cast<int> (buffer.size()))
            continue;

        const auto t = static_cast<double> (i) / sampleRate;

        const auto vibrato = vibratoDepthCents != 0.0
                           ? std::pow (2.0, (vibratoDepthCents / 1200.0) * std::sin (twoPi * vibratoRateHz * t))
                           : 1.0;

        const auto instantHz = f0Hz * vibrato;
        phase += twoPi * instantHz / sampleRate;

        auto sample = 0.0;
        for (int h = 1; h <= numHarmonics; ++h)
        {
            // Stop before the harmonic reaches Nyquist.
            if (instantHz * h > sampleRate * 0.45)
                break;

            sample += std::sin (phase * h) / static_cast<double> (h);
        }

        auto value = static_cast<float> (sample) * amplitude;

        if (noiseAmplitude > 0.0f)
            value += nextNoise (noiseState) * noiseAmplitude;

        buffer[static_cast<std::size_t> (index)] += value;
    }
}

void addSine (std::vector<float>& buffer, int startSample, int numSamples,
              double sampleRate, double f0Hz, float amplitude)
{
    for (int i = 0; i < numSamples; ++i)
    {
        const auto index = startSample + i;
        if (index < 0 || index >= static_cast<int> (buffer.size()))
            continue;

        const auto t = static_cast<double> (i) / sampleRate;
        buffer[static_cast<std::size_t> (index)] +=
            static_cast<float> (std::sin (twoPi * f0Hz * t)) * amplitude;
    }
}

void addNoise (std::vector<float>& buffer, int startSample, int numSamples,
               float amplitude, std::uint32_t seed)
{
    std::uint32_t state = seed;

    for (int i = 0; i < numSamples; ++i)
    {
        const auto index = startSample + i;
        if (index < 0 || index >= static_cast<int> (buffer.size()))
            continue;

        buffer[static_cast<std::size_t> (index)] += nextNoise (state) * amplitude;
    }
}

} // namespace dubli::test
