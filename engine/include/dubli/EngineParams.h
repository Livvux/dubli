// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "dubli/Types.h"

namespace dubli
{

/** Every setting the engine itself cares about. The shells map their host
    parameters onto this struct; monitor levels and device selection stay in the
    shell because they never reach the analysis path. */
struct EngineParams
{
    // input conditioning
    float inputGainDb      = 0.0f;
    float hpfHz            = 70.0f;
    float gateThresholdDb  = -45.0f;

    // detection
    float       sensitivity     = 0.60f;
    float       stabilization   = 0.72f;
    LatencyMode latencyMode     = LatencyMode::balanced;
    float       pitchRangeLowHz = 65.0f;
    float       pitchRangeHighHz = 1500.0f;

    // notes
    NoteMode     noteMode           = NoteMode::monophonic;
    ChordType    chordType          = ChordType::triad;
    LegatoMode   legatoMode         = LegatoMode::retrigger;
    int          bendRangeSemitones = 2;
    float        bendDeadZoneCents  = 8.0f;
    bool         bendAnchor         = false;   ///< bend from where each note settled, not from the grid
    VelocityMode velocityMode       = VelocityMode::fromLevel;
    int          fixedVelocity      = 100;

    // mapping
    int       scaleRoot   = 0;                    ///< 0 = C
    ScaleType scaleType   = ScaleType::minor;
    int       octaveShift = 0;
    int       transpose   = 0;

    // output
    int midiChannel = 1;
    bool bypass     = false;
};

} // namespace dubli
