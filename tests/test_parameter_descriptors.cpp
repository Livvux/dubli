// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/ParameterDescriptors.h"

#include <set>
#include <string>

using namespace dubli;

namespace
{
struct Expected
{
    const char*    id;
    ParameterKind  kind;
    float          minValue;
    float          maxValue;
    float          defaultValue;
    float          step;
    int            numChoices;
};
} // namespace

TEST_CASE ("the parameter table matches the design spec")
{
    // This is the spec's section 8, transcribed. If the table in the code and
    // this one ever disagree, one of them was changed without the other.
    const Expected expected[] =
    {
        { "bypass",                  ParameterKind::boolean,     0.0f,    1.0f,    0.0f, 0.0f,  0 },
        { "inputGainDb",             ParameterKind::floatRange, -24.0f,  24.0f,    0.0f, 0.0f,  0 },
        { "hpfHz",                   ParameterKind::floatRange,  20.0f, 400.0f,   70.0f, 0.0f,  0 },
        { "gateThresholdDb",         ParameterKind::floatRange, -70.0f, -10.0f,  -45.0f, 0.0f,  0 },
        { "sensitivity",             ParameterKind::floatRange,   0.0f,   1.0f,    0.60f, 0.0f, 0 },
        { "stabilization",           ParameterKind::floatRange,   0.0f,   1.0f,    0.72f, 0.0f, 0 },
        { "latencyMode",             ParameterKind::choice,       0.0f,   0.0f,    1.0f, 0.0f,  3 },
        { "pitchRangeLowHz",         ParameterKind::floatRange,  29.0f, 200.0f,   65.0f, 0.0f,  0 },
        { "pitchRangeHighHz",        ParameterKind::floatRange, 500.0f, 2500.0f, 1500.0f, 0.0f, 0 },
        { "noteMode",                ParameterKind::choice,       0.0f,   0.0f,    0.0f, 0.0f,  2 },
        { "chordType",               ParameterKind::choice,       0.0f,   0.0f,    0.0f, 0.0f,  4 },
        { "legatoMode",              ParameterKind::choice,       0.0f,   0.0f,    0.0f, 0.0f,  3 },
        { "bendRangeSemitones",      ParameterKind::floatRange,   0.0f,  12.0f,    2.0f, 1.0f,  0 },
        { "bendDeadZoneCents",       ParameterKind::floatRange,   0.0f,  50.0f,    8.0f, 0.0f,  0 },
        { "velocityMode",            ParameterKind::choice,       0.0f,   0.0f,    0.0f, 0.0f,  2 },
        { "fixedVelocity",           ParameterKind::floatRange,   1.0f, 127.0f,  100.0f, 1.0f,  0 },
        { "scaleRoot",               ParameterKind::choice,       0.0f,   0.0f,    0.0f, 0.0f, 12 },
        { "scaleType",               ParameterKind::choice,       0.0f,   0.0f,    2.0f, 0.0f, 13 },
        { "octaveShift",             ParameterKind::floatRange,  -3.0f,   3.0f,    0.0f, 1.0f,  0 },
        { "transpose",               ParameterKind::floatRange, -24.0f,  24.0f,    0.0f, 1.0f,  0 },
        { "midiChannel",             ParameterKind::floatRange,   1.0f,  16.0f,    1.0f, 1.0f,  0 },
        { "monitorSynth",            ParameterKind::boolean,      0.0f,   1.0f,    0.0f, 0.0f,  0 },
        { "monitorSynthLevelDb",     ParameterKind::floatRange, -60.0f,   0.0f,  -12.0f, 0.0f,  0 },
        { "inputPassThrough",        ParameterKind::boolean,      0.0f,   1.0f,    1.0f, 0.0f,  0 },
        { "inputPassThroughLevelDb", ParameterKind::floatRange, -60.0f,   0.0f,   -6.0f, 0.0f,  0 },
        { "bendAnchor",              ParameterKind::boolean,      0.0f,   1.0f,    0.0f, 0.0f,  0 }
    };

    const auto expectedCount = static_cast<int> (sizeof (expected) / sizeof (expected[0]));
    const auto count = getParameterCount();

    CHECK (count == 26);
    REQUIRE (count == expectedCount);

    const auto* descriptors = getParameterDescriptors();

    for (int i = 0; i < count; ++i)
    {
        const auto& actual = descriptors[i];
        const auto& want   = expected[i];

        INFO ("parameter " << i << ": " << want.id);

        CHECK (std::string (actual.id) == std::string (want.id));
        CHECK (actual.kind == want.kind);
        CHECK (actual.defaultValue == want.defaultValue);

        if (want.kind == ParameterKind::floatRange)
        {
            CHECK (actual.minValue == want.minValue);
            CHECK (actual.maxValue == want.maxValue);
            CHECK (actual.step == want.step);
        }
        else if (want.kind == ParameterKind::choice)
        {
            CHECK (actual.numChoices == want.numChoices);
            CHECK (actual.choices != nullptr);
        }
    }
}

TEST_CASE ("the named parameter indices match the table order")
{
    // If the table is ever reordered, the shells would silently map the wrong
    // parameter onto the engine. This pins the enum to the table.
    const char* const idsInEnumOrder[] =
    {
        "bypass", "inputGainDb", "hpfHz", "gateThresholdDb", "sensitivity",
        "stabilization", "latencyMode", "pitchRangeLowHz", "pitchRangeHighHz",
        "noteMode", "chordType", "legatoMode", "bendRangeSemitones",
        "bendDeadZoneCents", "velocityMode", "fixedVelocity", "scaleRoot",
        "scaleType", "octaveShift", "transpose", "midiChannel", "monitorSynth",
        "monitorSynthLevelDb", "inputPassThrough", "inputPassThroughLevelDb",
        "bendAnchor"
    };

    const auto enumCount = static_cast<int> (sizeof (idsInEnumOrder) / sizeof (idsInEnumOrder[0]));

    CHECK (numParameters == enumCount);
    REQUIRE (getParameterCount() == numParameters);

    const auto* descriptors = getParameterDescriptors();

    for (int i = 0; i < enumCount; ++i)
        CHECK (std::string (descriptors[i].id) == std::string (idsInEnumOrder[i]));
}

TEST_CASE ("every parameter is well formed")
{
    const auto* descriptors = getParameterDescriptors();
    const auto count = getParameterCount();

    std::set<std::string> ids;

    for (int i = 0; i < count; ++i)
    {
        const auto& d = descriptors[i];

        CHECK (d.id != nullptr);
        CHECK (d.name != nullptr);
        CHECK (ids.insert (d.id).second);   // unique

        switch (d.kind)
        {
            case ParameterKind::floatRange:
                CHECK (d.minValue < d.maxValue);
                CHECK (d.defaultValue >= d.minValue);
                CHECK (d.defaultValue <= d.maxValue);
                break;

            case ParameterKind::boolean:
            {
                // doctest cannot decompose an || inside CHECK, so evaluate it first.
                const auto isZeroOrOne = (d.defaultValue == 0.0f) || (d.defaultValue == 1.0f);
                CHECK (isZeroOrOne);
                break;
            }

            case ParameterKind::choice:
                CHECK (d.numChoices > 1);
                CHECK (d.defaultValue >= 0.0f);
                CHECK (d.defaultValue < static_cast<float> (d.numChoices));
                break;
        }
    }
}
