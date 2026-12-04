// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/ScaleTables.h"

namespace dubli
{

namespace
{
constexpr int chromaticDegrees[12] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
constexpr int majorDegrees[7]      = { 0, 2, 4, 5, 7, 9, 11 };
constexpr int minorDegrees[7]      = { 0, 2, 3, 5, 7, 8, 10 };
constexpr int dorianDegrees[7]     = { 0, 2, 3, 5, 7, 9, 10 };
constexpr int phrygianDegrees[7]   = { 0, 1, 3, 5, 7, 8, 10 };
constexpr int lydianDegrees[7]     = { 0, 2, 4, 6, 7, 9, 11 };
constexpr int mixolydianDegrees[7] = { 0, 2, 4, 5, 7, 9, 10 };
constexpr int locrianDegrees[7]    = { 0, 1, 3, 5, 6, 8, 10 };
constexpr int harmonicMinorDegrees[7] = { 0, 2, 3, 5, 7, 8, 11 };
constexpr int melodicMinorDegrees[7]  = { 0, 2, 3, 5, 7, 9, 11 };
constexpr int majorPentatonicDegrees[5] = { 0, 2, 4, 7, 9 };
constexpr int minorPentatonicDegrees[5] = { 0, 3, 5, 7, 10 };
constexpr int bluesDegrees[6]       = { 0, 3, 5, 6, 7, 10 };
} // namespace

ScaleDefinition getScale (ScaleType type) noexcept
{
    switch (type)
    {
        case ScaleType::major:           return { majorDegrees, 7 };
        case ScaleType::minor:           return { minorDegrees, 7 };
        case ScaleType::dorian:          return { dorianDegrees, 7 };
        case ScaleType::phrygian:        return { phrygianDegrees, 7 };
        case ScaleType::lydian:          return { lydianDegrees, 7 };
        case ScaleType::mixolydian:      return { mixolydianDegrees, 7 };
        case ScaleType::locrian:         return { locrianDegrees, 7 };
        case ScaleType::harmonicMinor:   return { harmonicMinorDegrees, 7 };
        case ScaleType::melodicMinor:    return { melodicMinorDegrees, 7 };
        case ScaleType::majorPentatonic: return { majorPentatonicDegrees, 5 };
        case ScaleType::minorPentatonic: return { minorPentatonicDegrees, 5 };
        case ScaleType::blues:           return { bluesDegrees, 6 };
        case ScaleType::chromatic:
        default:                         return { chromaticDegrees, 12 };
    }
}

int scalePitchClasses (ScaleType type, int root, int* out, int maxOut) noexcept
{
    if (out == nullptr || maxOut <= 0)
        return 0;

    const auto scale = getScale (type);
    const auto count = scale.count < maxOut ? scale.count : maxOut;

    for (int i = 0; i < count; ++i)
        out[i] = ((root + scale.degrees[i]) % 12 + 12) % 12;

    return count;
}

} // namespace dubli
