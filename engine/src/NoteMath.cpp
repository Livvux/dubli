// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/NoteMath.h"

#include <cmath>
#include <cstdio>

namespace dubli
{

float midiToHz (float midi) noexcept
{
    return referenceA4Hz * std::exp2 ((midi - static_cast<float> (referenceA4Midi)) / 12.0f);
}

float hzToMidi (float hz) noexcept
{
    if (hz <= 0.0f)
        return -1.0f;

    return static_cast<float> (referenceA4Midi) + 12.0f * std::log2 (hz / referenceA4Hz);
}

float centsBetween (float hzA, float hzB) noexcept
{
    if (hzA <= 0.0f || hzB <= 0.0f)
        return 0.0f;

    return 1200.0f * std::log2 (hzA / hzB);
}

float centsBetweenMidi (float midiA, float midiB) noexcept
{
    return 100.0f * (midiA - midiB);
}

int roundMidi (float midi) noexcept
{
    const auto rounded = static_cast<int> (std::lround (midi));

    if (rounded < 0)
        return 0;

    if (rounded > 127)
        return 127;

    return rounded;
}

void noteName (int midi, char* out, int outSize) noexcept
{
    static constexpr const char* names[12] =
    {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };

    if (out == nullptr || outSize <= 0)
        return;

    if (midi < 0 || midi > 127)
    {
        out[0] = '\0';
        return;
    }

    std::snprintf (out, static_cast<std::size_t> (outSize), "%s%d", names[midi % 12], midi / 12 - 1);
}

} // namespace dubli
