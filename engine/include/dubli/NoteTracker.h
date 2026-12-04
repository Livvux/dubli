// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "dubli/Types.h"

namespace dubli
{

/** What the note tracker reports. The tracker works in continuous pitch space:
    the scale mapper decides which MIDI notes that becomes, so pitch bend stays
    correct even under scale lock. */
struct TrackerEvent
{
    enum class Type { noteOn, noteOff, pitchUpdate };

    Type    type           = Type::noteOn;
    int64_t sampleIndex    = 0;
    float   continuousMidi = 0.0f;   ///< raw detected pitch, before transpose and scale
    float   rmsDb          = -100.0f;
    int     velocity       = 0;      ///< meaningful for noteOn only
};

/** Turns a stream of hops into note on, note off and pitch-update events.

    Idle -> Pending -> Sounding -> Releasing -> Idle. A note only starts after
    the pitch has been stable for a few hops, survives short dropouts, and is
    always ended: flush() guarantees a note-off for anything still sounding. */
class NoteTracker
{
public:
    struct Settings
    {
        int   stabilizationHops    = 2;
        float toleranceCents       = 35.0f;
        int   releaseHops          = 3;
        int   legatoHops           = 3;
        float legatoThresholdCents = 200.0f;
        float minConfidence        = 0.7f;
        float gateThresholdDb      = -45.0f;
        VelocityMode velocityMode  = VelocityMode::fromLevel;
        int   fixedVelocity        = 100;
        LegatoMode legatoMode      = LegatoMode::retrigger;
        bool  fastOnsetPath        = false;
    };

    void setSettings (const Settings& newSettings) noexcept { settings = newSettings; }
    const Settings& getSettings() const noexcept { return settings; }

    void reset() noexcept;

    /** Consumes one hop and writes the events it produced. Never allocates. */
    int process (const HopFrame& frame, TrackerEvent* out, int maxOut) noexcept;

    /** Ends any sounding note and returns to idle. Returns the events written. */
    int flush (TrackerEvent* out, int maxOut) noexcept;

    TrackerState getState() const noexcept { return state; }
    bool isNoteSounding() const noexcept   { return state == TrackerState::sounding
                                                 || state == TrackerState::releasing; }

private:
    int append (TrackerEvent* out, int maxOut, int count, TrackerEvent::Type type,
                int64_t sampleIndex, float continuousMidi, float rmsDb, int velocity) noexcept;

    int velocityFor (float rmsDb) const noexcept;

    Settings settings;
    TrackerState state = TrackerState::idle;

    float   noteMidi      = 0.0f;   ///< rounded pitch of the sounding note
    float   candidateMidi = 0.0f;
    int     stableHops    = 0;
    int     releaseCount  = 0;
    int     legatoCount   = 0;
    int64_t lastSampleIndex = 0;
    float   lastRmsDb     = -100.0f;
};

} // namespace dubli
