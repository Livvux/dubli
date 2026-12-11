// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

namespace dubli
{

enum class ParameterKind
{
    floatRange,
    boolean,
    choice
};

/** One host-automatable parameter, described without any framework types.

    This table is the single source of truth for the parameter list in the
    design spec: the JUCE layer builds its parameters from it, and a golden test
    checks it against the spec so the two cannot drift apart. Order matters —
    parameter IDs must stay stable for saved sessions. */
struct ParameterDescriptor
{
    const char* id;
    const char* name;
    ParameterKind kind;

    float minValue;      ///< floatRange only
    float maxValue;      ///< floatRange only
    float defaultValue;  ///< the value, 0 or 1 for a boolean, the index for a choice

    /** 0 for a continuous range, 1 for a whole-number one. Whole-number
        parameters become integer parameters in the host, so a DAW cannot
        automate them to a meaningless fraction. */
    float step;

    const char* const* choices;   ///< choice only
    int                numChoices;

    /** What the host prints after the value, such as "dB". Empty for none. */
    const char* unit;
};

/** The table, in order. */
const ParameterDescriptor* getParameterDescriptors() noexcept;

int getParameterCount() noexcept;

/** Named positions in the table, so the shells can map parameters onto the
    engine without searching by string. A test checks that this enum and the
    table cannot drift apart. */
enum ParameterIndex
{
    paramBypass = 0,
    paramInputGainDb,
    paramHpfHz,
    paramGateThresholdDb,
    paramSensitivity,
    paramStabilization,
    paramLatencyMode,
    paramPitchRangeLowHz,
    paramPitchRangeHighHz,
    paramNoteMode,
    paramChordType,
    paramLegatoMode,
    paramBendRangeSemitones,
    paramBendDeadZoneCents,
    paramVelocityMode,
    paramFixedVelocity,
    paramScaleRoot,
    paramScaleType,
    paramOctaveShift,
    paramTranspose,
    paramMidiChannel,
    paramMonitorSynth,
    paramMonitorSynthLevelDb,
    paramInputPassThrough,
    paramInputPassThroughLevelDb,
    paramBendAnchor,
    numParameters
};

} // namespace dubli
