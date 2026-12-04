// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/MonitorSynth.h"

#include "dubli/NoteMath.h"

#include <algorithm>
#include <cmath>

namespace dubli
{

namespace
{
constexpr float twoPi = 6.283185307179586476925286766559f;
} // namespace

void MonitorSynth::prepare (double newSampleRate, int)
{
    sampleRate = newSampleRate;

    const auto fs = static_cast<float> (sampleRate);

    attackStep   = 1.0f / (0.005f * fs);   // 5 ms
    decayStep    = 1.0f / (0.100f * fs);   // 100 ms
    releaseStep  = 1.0f / (0.200f * fs);   // 200 ms
    lowPassCoeff = 1.0f - std::exp (-2.0f * 3.14159265f * 4000.0f / fs);

    reset();
}

void MonitorSynth::reset() noexcept
{
    for (auto& voice : voices)
        voice = Voice{};
}

void MonitorSynth::setLevelDb (float decibels) noexcept
{
    level = std::pow (10.0f, decibels / 20.0f);
}

void MonitorSynth::noteOn (int note, int velocity) noexcept
{
    auto target = -1;

    for (int i = 0; i < maxVoices; ++i)
        if (! voices[i].active)
        {
            target = i;
            break;
        }

    if (target < 0)
    {
        // Steal the oldest voice.
        target = 0;

        for (int i = 1; i < maxVoices; ++i)
            if (voices[i].age > voices[target].age)
                target = i;
    }

    auto& voice = voices[target];

    voice.active    = true;
    voice.note      = note;
    voice.phase     = 0.0f;
    voice.phaseStep = twoPi * midiToHz (static_cast<float> (note)) / static_cast<float> (sampleRate);
    voice.envelope  = 0.0f;
    voice.peakGain  = std::clamp (static_cast<float> (velocity) / 127.0f, 0.0f, 1.0f);
    voice.lowPass   = 0.0f;
    voice.stage     = 0;
    voice.age       = 0;
}

void MonitorSynth::noteOff (int note) noexcept
{
    for (auto& voice : voices)
        if (voice.active && voice.note == note && voice.stage != 3)
            voice.stage = 3;
}

void MonitorSynth::allNotesOff() noexcept
{
    for (auto& voice : voices)
        if (voice.active)
            voice.stage = 3;
}

void MonitorSynth::render (float* left, float* right, int numSamples) noexcept
{
    if (! enabled || left == nullptr || numSamples <= 0)
        return;

    for (int i = 0; i < numSamples; ++i)
    {
        auto sample = 0.0f;

        for (auto& voice : voices)
        {
            if (! voice.active)
                continue;

            switch (voice.stage)
            {
                case 0:
                    voice.envelope += attackStep;
                    if (voice.envelope >= 1.0f)
                    {
                        voice.envelope = 1.0f;
                        voice.stage = 1;
                    }
                    break;

                case 1:
                    voice.envelope -= decayStep;
                    if (voice.envelope <= sustainLevel)
                    {
                        voice.envelope = sustainLevel;
                        voice.stage = 2;
                    }
                    break;

                case 2:
                    break;

                case 3:
                default:
                    voice.envelope -= releaseStep;
                    if (voice.envelope <= 0.0f)
                    {
                        voice.envelope = 0.0f;
                        voice.active = false;
                        continue;
                    }
                    break;
            }

            ++voice.age;

            const auto oscillator = std::sin (voice.phase) + 0.25f * std::sin (2.0f * voice.phase);

            voice.phase += voice.phaseStep;
            if (voice.phase > twoPi)
                voice.phase -= twoPi;

            voice.lowPass += (oscillator - voice.lowPass) * lowPassCoeff;

            sample += voice.lowPass * voice.envelope * voice.peakGain;
        }

        sample *= level;

        left[i] += sample;

        if (right != nullptr)
            right[i] += sample;
    }
}

} // namespace dubli
