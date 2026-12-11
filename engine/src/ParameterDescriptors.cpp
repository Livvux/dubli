// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/ParameterDescriptors.h"

namespace dubli
{

namespace
{
const char* const latencyModeChoices[]  = { "Low", "Balanced", "Stable" };
const char* const noteModeChoices[]     = { "Monophonic", "Chords" };
const char* const chordTypeChoices[]    = { "Triad", "7th", "Power", "Octave" };
const char* const legatoModeChoices[]   = { "Retrigger", "Bend", "Off" };
const char* const velocityModeChoices[] = { "From level", "Fixed" };
const char* const scaleRootChoices[]    = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

const char* const scaleTypeChoices[] =
{
    "Chromatic", "Major", "Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian",
    "Locrian", "Harmonic minor", "Melodic minor", "Major pentatonic",
    "Minor pentatonic", "Blues"
};

#define DUBLI_FLOAT(id, name, minV, maxV, def, stepV, unitV) \
    { id, name, ParameterKind::floatRange, minV, maxV, def, stepV, nullptr, 0, unitV }

#define DUBLI_BOOL(id, name, def) \
    { id, name, ParameterKind::boolean, 0.0f, 1.0f, def, 0.0f, nullptr, 0, "" }

#define DUBLI_CHOICE(id, name, def, list) \
    { id, name, ParameterKind::choice, 0.0f, 0.0f, def, 0.0f, list, \
      static_cast<int> (sizeof (list) / sizeof (list[0])), "" }

const ParameterDescriptor descriptors[] =
{
    DUBLI_BOOL   ("bypass",                  "Bypass",              0.0f),
    DUBLI_FLOAT  ("inputGainDb",             "Input gain",         -24.0f,   24.0f,    0.0f, 0.0f, "dB"),
    DUBLI_FLOAT  ("hpfHz",                   "High-pass",           20.0f,  400.0f,   70.0f, 0.0f, "Hz"),
    DUBLI_FLOAT  ("gateThresholdDb",         "Gate threshold",     -70.0f,  -10.0f,  -45.0f, 0.0f, "dB"),
    DUBLI_FLOAT  ("sensitivity",             "Sensitivity",          0.0f,    1.0f,    0.60f, 0.0f, ""),
    DUBLI_FLOAT  ("stabilization",           "Stabilization",        0.0f,    1.0f,    0.72f, 0.0f, ""),
    DUBLI_CHOICE ("latencyMode",             "Latency mode",         1.0f,    latencyModeChoices),
    DUBLI_FLOAT  ("pitchRangeLowHz",         "Lowest pitch",        29.0f,  200.0f,   65.0f, 0.0f, "Hz"),
    DUBLI_FLOAT  ("pitchRangeHighHz",        "Highest pitch",      500.0f, 2500.0f, 1500.0f, 0.0f, "Hz"),
    DUBLI_CHOICE ("noteMode",                "Note mode",            0.0f,    noteModeChoices),
    DUBLI_CHOICE ("chordType",               "Chord type",           0.0f,    chordTypeChoices),
    DUBLI_CHOICE ("legatoMode",              "Legato",               0.0f,    legatoModeChoices),
    DUBLI_FLOAT  ("bendRangeSemitones",      "Bend range",           0.0f,   12.0f,    2.0f, 1.0f, "st"),
    DUBLI_FLOAT  ("bendDeadZoneCents",       "Bend dead zone",       0.0f,   50.0f,    8.0f, 0.0f, "cents"),
    DUBLI_CHOICE ("velocityMode",            "Velocity",             0.0f,    velocityModeChoices),
    DUBLI_FLOAT  ("fixedVelocity",           "Fixed velocity",       1.0f,  127.0f,  100.0f, 1.0f, ""),
    DUBLI_CHOICE ("scaleRoot",               "Scale root",           0.0f,    scaleRootChoices),
    DUBLI_CHOICE ("scaleType",               "Scale",                2.0f,    scaleTypeChoices),
    DUBLI_FLOAT  ("octaveShift",             "Octave",              -3.0f,    3.0f,    0.0f, 1.0f, ""),
    DUBLI_FLOAT  ("transpose",               "Transpose",          -24.0f,   24.0f,    0.0f, 1.0f, "st"),
    DUBLI_FLOAT  ("midiChannel",             "MIDI channel",         1.0f,   16.0f,    1.0f, 1.0f, ""),
    DUBLI_BOOL   ("monitorSynth",            "Monitor synth",        0.0f),
    DUBLI_FLOAT  ("monitorSynthLevelDb",     "Monitor level",      -60.0f,    0.0f,  -12.0f, 0.0f, "dB"),
    DUBLI_BOOL   ("inputPassThrough",        "Input pass-through",   1.0f),
    DUBLI_FLOAT  ("inputPassThroughLevelDb", "Pass-through level", -60.0f,    0.0f,   -6.0f, 0.0f, "dB"),
    DUBLI_BOOL   ("bendAnchor",              "Anchor bend",          0.0f)
};

#undef DUBLI_FLOAT
#undef DUBLI_BOOL
#undef DUBLI_CHOICE
} // namespace

const ParameterDescriptor* getParameterDescriptors() noexcept
{
    return descriptors;
}

int getParameterCount() noexcept
{
    return static_cast<int> (sizeof (descriptors) / sizeof (descriptors[0]));
}

} // namespace dubli
