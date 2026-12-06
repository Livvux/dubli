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
    /** noteChange is a legato move to a new note while one sounds: it ends the
        old note and starts the new one, unless both map to the same note. */
    enum class Type { noteOn, noteOff, pitchUpdate, noteChange };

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
        float toleranceCents       = 35.0f;  ///< a starting note may waver this much either side
        float settleCents          = 25.0f;  ///< a run this narrow counts as settled while sounding
        int   releaseHops          = 3;
        int   legatoHops           = 3;
        float legatoThresholdCents = 200.0f;
        int   adjacentHops         = 3;      ///< settling for a move of one semitone
        float adjacentThresholdCents = 60.0f;
        float minConfidence        = 0.7f;
        float reattackDipDb        = 0.0f;   ///< a level dip this deep below the peak ... (0 = off)
        float reattackRiseDb       = 6.0f;   ///< ... and a rise this high from its bottom ...
        int   reattackHops         = 37;     ///< ... within this many hops re-attacks
        float levelDecayDbPerHop   = 0.05f;  ///< how fast the remembered peak level falls
        float doubtfulConfidence   = 0.0f;   ///< a start below this confidence ...
        int   doubtfulHops         = 0;      ///< ... needs this many extra steady hops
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

    /** The candidate pitch is the mean of the hops it has held steady for, so
        a note is named after where the voice sits, not after one frame. */
    void startCandidate (float midi) noexcept;
    void startLevel (float levelDb) noexcept;

    /** False when the pitch would stretch the run wider than spreadCents. */
    bool extendCandidate (float midi, float spreadCents) noexcept;

    /** Moves the sounding note to `midi` as the legato mode says. */
    int changeNote (float midi, const HopFrame& frame, TrackerEvent* out, int maxOut, int produced) noexcept;

    Settings settings;
    TrackerState state = TrackerState::idle;

    float   noteMidi      = 0.0f;   ///< rounded pitch of the sounding note
    float   candidateMidi = 0.0f;   ///< mean pitch of the steady hops so far
    float   candidateSum  = 0.0f;
    float   candidateLow  = 0.0f;
    float   candidateHigh = 0.0f;
    float   candidateMinConfidence = 0.0f;
    float   levelPeakDb   = -100.0f;   ///< the note's loudest level, slowly decaying
    float   levelLowDb    = -100.0f;   ///< bottom of the current dip
    bool    dipped        = false;
    int     hopsSinceLow  = 0;
    int     stableHops    = 0;
    int     releaseCount  = 0;
    int64_t lastSampleIndex = 0;
    float   lastRmsDb     = -100.0f;
};

} // namespace dubli
