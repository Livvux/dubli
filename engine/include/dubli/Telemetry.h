// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "dubli/Types.h"

namespace dubli
{

/** What the UI needs to draw, published once per processed block.

    Deliberately small and trivially copyable: it travels through a lock-free
    triple buffer from the audio thread to the message thread. */
struct Telemetry
{
    float f0Hz         = 0.0f;
    float confidence   = 0.0f;
    float rmsDb        = -100.0f;
    float peakDb       = -100.0f;
    bool  gateOpen     = false;

    int   heldNotes[4] = { -1, -1, -1, -1 };
    int   heldNoteCount = 0;

    float bendSemitones = 0.0f;

    /** Measured time from the gate opening to the last note-on, in ms. This is
        engine latency only; the shell adds the device's own input latency. */
    float latencyMs = 0.0f;

    TrackerState state = TrackerState::idle;
};

} // namespace dubli
