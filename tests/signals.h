// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <cstdint>
#include <vector>

namespace dubli::test
{

/** Adds a harmonic-rich, voice-like tone: 1/n harmonics, optional vibrato and
    a little deterministic noise. Phase starts at zero so tests are repeatable. */
void addVoiceLike (std::vector<float>& buffer,
                   int startSample,
                   int numSamples,
                   double sampleRate,
                   double f0Hz,
                   float amplitude,
                   int numHarmonics = 12,
                   double vibratoDepthCents = 0.0,
                   double vibratoRateHz = 5.5,
                   float noiseAmplitude = 0.0f,
                   std::uint32_t seed = 12345u);

/** Adds a pure sine. */
void addSine (std::vector<float>& buffer,
              int startSample,
              int numSamples,
              double sampleRate,
              double f0Hz,
              float amplitude);

/** Adds deterministic white noise. */
void addNoise (std::vector<float>& buffer,
               int startSample,
               int numSamples,
               float amplitude,
               std::uint32_t seed = 999u);

} // namespace dubli::test
