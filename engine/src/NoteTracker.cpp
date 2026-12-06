// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/NoteTracker.h"

#include "dubli/NoteMath.h"

#include <algorithm>
#include <cmath>

namespace dubli
{

void NoteTracker::reset() noexcept
{
    state          = TrackerState::idle;
    noteMidi       = 0.0f;
    candidateMidi  = 0.0f;
    candidateSum   = 0.0f;
    candidateLow   = 0.0f;
    candidateHigh  = 0.0f;
    stableHops     = 0;
    releaseCount   = 0;
    lastRmsDb      = -100.0f;
}

int NoteTracker::append (TrackerEvent* out, int maxOut, int count, TrackerEvent::Type type,
                         int64_t sampleIndex, float continuousMidi, float rmsDb, int velocity) noexcept
{
    if (out == nullptr || count >= maxOut)
        return count;

    auto& event = out[count];
    event.type           = type;
    event.sampleIndex    = sampleIndex;
    event.continuousMidi = continuousMidi;
    event.rmsDb          = rmsDb;
    event.velocity       = velocity;

    return count + 1;
}

int NoteTracker::velocityFor (float rmsDb) const noexcept
{
    if (settings.velocityMode == VelocityMode::fixed)
        return std::clamp (settings.fixedVelocity, 1, 127);

    // 1 at the gate threshold, 127 at -6 dBFS.
    const auto span = std::max (-6.0f - settings.gateThresholdDb, 1.0f);
    const auto position = std::clamp ((rmsDb - settings.gateThresholdDb) / span, 0.0f, 1.0f);

    return std::clamp (static_cast<int> (std::lround (1.0f + 126.0f * position)), 1, 127);
}

int NoteTracker::process (const HopFrame& frame, TrackerEvent* out, int maxOut) noexcept
{
    auto produced = 0;

    lastSampleIndex = frame.sampleIndex;
    lastRmsDb      = frame.rmsDb;

    const auto hasPitch = frame.gateOpen
                       && frame.f0Hz > 0.0f
                       && frame.confidence >= settings.minConfidence;

    const auto continuousMidi = hasPitch ? hzToMidi (frame.f0Hz) : 0.0f;

    switch (state)
    {
        case TrackerState::idle:
            if (hasPitch)
            {
                state = TrackerState::pending;
                startCandidate (continuousMidi);
                candidateMinConfidence = frame.confidence;

                if (settings.fastOnsetPath && frame.onset && frame.onsetStrength > 0.5f)
                {
                    noteMidi = static_cast<float> (roundMidi (continuousMidi));
                    produced = append (out, maxOut, produced, TrackerEvent::Type::noteOn,
                                       frame.sampleIndex, continuousMidi, frame.rmsDb,
                                       velocityFor (frame.rmsDb));
                    state = TrackerState::sounding;
                    startLevel (frame.levelDb);
                }
            }
            break;

        case TrackerState::pending:
            if (! hasPitch)
            {
                state = TrackerState::idle;
                break;
            }

            // Within the tolerance either side of the run, as before notes
            // started on a run: this keeps the note-on latency where it was.
            if (extendCandidate (continuousMidi, 2.0f * settings.toleranceCents))
            {
                // A start the estimator is unsure about (breath, creak, a
                // consonant) may wait for more proof, where the mode allows it.
                candidateMinConfidence = std::min (candidateMinConfidence, frame.confidence);

                const auto needed = settings.stabilizationHops
                                  + (candidateMinConfidence < settings.doubtfulConfidence ? settings.doubtfulHops : 0);

                if (stableHops >= needed)
                {
                    noteMidi    = static_cast<float> (roundMidi (candidateMidi));
                    produced    = append (out, maxOut, produced, TrackerEvent::Type::noteOn,
                                          frame.sampleIndex, candidateMidi, frame.rmsDb,
                                          velocityFor (frame.rmsDb));
                    state       = TrackerState::sounding;
                    startLevel (frame.levelDb);
                }
            }
            else
            {
                // The pitch moved before the note ever started: restart the count.
                startCandidate (continuousMidi);
                candidateMinConfidence = frame.confidence;
            }
            break;

        case TrackerState::sounding:
            if (! hasPitch)
            {
                state        = TrackerState::releasing;
                releaseCount = 1;
                stableHops   = 0;
                break;
            }

            // Re-articulation ("da-da" on one pitch): the level drops well below
            // the note's peak and comes back. The pitch never leaves the note,
            // so only the level can tell a new attack from a held note.
            if (settings.reattackDipDb > 0.0f)
            {
                const auto level = frame.levelDb;

                levelPeakDb = std::max (levelPeakDb - settings.levelDecayDbPerHop, level);

                if (level < levelLowDb)
                {
                    levelLowDb   = level;
                    hopsSinceLow = 0;
                }
                else
                {
                    ++hopsSinceLow;
                }

                if (level < levelPeakDb - settings.reattackDipDb)
                    dipped = true;

                if (dipped && level > levelLowDb + settings.reattackRiseDb)
                {
                    // End the note and start the next one the normal way, so
                    // a new syllable on a new pitch is one note, not two.
                    produced = append (out, maxOut, produced, TrackerEvent::Type::noteOff,
                                       frame.sampleIndex, continuousMidi, frame.rmsDb, 0);
                    state = TrackerState::pending;
                    startCandidate (continuousMidi);
                    candidateMinConfidence = frame.confidence;
                    break;
                }

                if (! dipped)
                {
                    levelLowDb   = level;
                    hopsSinceLow = 0;
                }
                else if (hopsSinceLow > settings.reattackHops)
                {
                    // A slow swell after a fade is phrasing, not a new attack.
                    startLevel (level);
                }
            }

            produced = append (out, maxOut, produced, TrackerEvent::Type::pitchUpdate,
                               frame.sampleIndex, continuousMidi, frame.rmsDb, 0);

            // The note follows the voice only once it has settled: a run of hops
            // that stays within the tolerance. A glide passing through, or
            // vibrato around the note, never settles. The settled pitch must sit
            // clearly past the boundary to the next semitone, and a move to the
            // neighbouring semitone must settle longer, since that is also what
            // wavering intonation looks like. This also corrects a note named
            // while the voice was still scooping into it.
            if (stableHops == 0 || ! extendCandidate (continuousMidi, settings.settleCents))
                startCandidate (continuousMidi);

            {
                const auto step     = std::abs (roundMidi (candidateMidi) - static_cast<int> (noteMidi));
                const auto distance = std::fabs (centsBetweenMidi (candidateMidi, noteMidi));
                const auto settled  = step == 1
                    ? stableHops >= std::max (settings.adjacentHops, settings.legatoHops)
                          && distance > std::max (settings.adjacentThresholdCents, settings.legatoThresholdCents)
                    : step > 1 && stableHops >= settings.legatoHops && distance > settings.legatoThresholdCents;

                if (settled)
                    produced = changeNote (candidateMidi, frame, out, maxOut, produced);
            }
            break;

        case TrackerState::releasing:
            if (hasPitch && std::fabs (centsBetweenMidi (continuousMidi, noteMidi)) <= settings.legatoThresholdCents)
            {
                // A brief dropout: resume the same note without a new note-on.
                state        = TrackerState::sounding;
                releaseCount = 0;
                startCandidate (continuousMidi);

                produced = append (out, maxOut, produced, TrackerEvent::Type::pitchUpdate,
                                   frame.sampleIndex, continuousMidi, frame.rmsDb, 0);
                break;
            }

            if (++releaseCount >= settings.releaseHops)
            {
                produced = append (out, maxOut, produced, TrackerEvent::Type::noteOff,
                                   frame.sampleIndex, continuousMidi, frame.rmsDb, 0);
                state = TrackerState::idle;
            }
            break;
    }

    return produced;
}

int NoteTracker::changeNote (float midi, const HopFrame& frame, TrackerEvent* out, int maxOut, int produced) noexcept
{
    if (settings.legatoMode == LegatoMode::retrigger)
    {
        noteMidi = static_cast<float> (roundMidi (midi));
        return append (out, maxOut, produced, TrackerEvent::Type::noteChange,
                       frame.sampleIndex, midi, frame.rmsDb, velocityFor (frame.rmsDb));
    }

    if (settings.legatoMode == LegatoMode::off)
    {
        state = TrackerState::idle;
        return append (out, maxOut, produced, TrackerEvent::Type::noteOff,
                       frame.sampleIndex, midi, frame.rmsDb, 0);
    }

    // LegatoMode::bend: keep the note and let pitch bend carry the move.
    return produced;
}

void NoteTracker::startLevel (float levelDb) noexcept
{
    levelPeakDb  = levelDb;
    levelLowDb   = levelDb;
    hopsSinceLow = 0;
    dipped       = false;
}

void NoteTracker::startCandidate (float midi) noexcept
{
    candidateSum  = midi;
    candidateMidi = midi;
    candidateLow  = midi;
    candidateHigh = midi;
    stableHops    = 1;
}

bool NoteTracker::extendCandidate (float midi, float spreadCents) noexcept
{
    const auto low  = std::min (candidateLow, midi);
    const auto high = std::max (candidateHigh, midi);

    // The whole run must stay this narrow, so a glide that covers more than
    // the spread in the time a note needs to settle never counts as settled.
    if (100.0f * (high - low) > spreadCents)
        return false;

    candidateLow  = low;
    candidateHigh = high;
    candidateSum += midi;
    ++stableHops;
    candidateMidi = candidateSum / static_cast<float> (stableHops);
    return true;
}

int NoteTracker::flush (TrackerEvent* out, int maxOut) noexcept
{
    auto produced = 0;

    if (state == TrackerState::sounding || state == TrackerState::releasing)
        produced = append (out, maxOut, produced, TrackerEvent::Type::noteOff,
                           lastSampleIndex, noteMidi, lastRmsDb, 0);

    reset();

    return produced;
}

} // namespace dubli
