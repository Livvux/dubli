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
    stableHops     = 0;
    releaseCount   = 0;
    legatoCount    = 0;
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
                state         = TrackerState::pending;
                candidateMidi = continuousMidi;
                stableHops    = 1;

                if (settings.fastOnsetPath && frame.onset && frame.onsetStrength > 0.5f)
                {
                    noteMidi = static_cast<float> (roundMidi (continuousMidi));
                    produced = append (out, maxOut, produced, TrackerEvent::Type::noteOn,
                                       frame.sampleIndex, continuousMidi, frame.rmsDb,
                                       velocityFor (frame.rmsDb));
                    state = TrackerState::sounding;
                    legatoCount = 0;
                }
            }
            break;

        case TrackerState::pending:
            if (! hasPitch)
            {
                state = TrackerState::idle;
                break;
            }

            if (std::fabs (centsBetweenMidi (continuousMidi, candidateMidi)) <= settings.toleranceCents)
            {
                if (++stableHops >= settings.stabilizationHops)
                {
                    noteMidi    = static_cast<float> (roundMidi (continuousMidi));
                    produced    = append (out, maxOut, produced, TrackerEvent::Type::noteOn,
                                          frame.sampleIndex, continuousMidi, frame.rmsDb,
                                          velocityFor (frame.rmsDb));
                    state       = TrackerState::sounding;
                    legatoCount = 0;
                }
            }
            else
            {
                // The pitch moved before the note ever started: restart the count.
                candidateMidi = continuousMidi;
                stableHops    = 1;
            }
            break;

        case TrackerState::sounding:
            if (! hasPitch)
            {
                state        = TrackerState::releasing;
                releaseCount = 1;
                break;
            }

            produced = append (out, maxOut, produced, TrackerEvent::Type::pitchUpdate,
                               frame.sampleIndex, continuousMidi, frame.rmsDb, 0);

            if (std::fabs (centsBetweenMidi (continuousMidi, noteMidi)) > settings.legatoThresholdCents)
            {
                if (++legatoCount >= settings.legatoHops)
                {
                    legatoCount = 0;

                    if (settings.legatoMode == LegatoMode::retrigger)
                    {
                        produced = append (out, maxOut, produced, TrackerEvent::Type::noteOff,
                                           frame.sampleIndex, continuousMidi, frame.rmsDb, 0);

                        noteMidi = static_cast<float> (roundMidi (continuousMidi));

                        produced = append (out, maxOut, produced, TrackerEvent::Type::noteOn,
                                           frame.sampleIndex, continuousMidi, frame.rmsDb,
                                           velocityFor (frame.rmsDb));
                    }
                    else if (settings.legatoMode == LegatoMode::off)
                    {
                        produced = append (out, maxOut, produced, TrackerEvent::Type::noteOff,
                                           frame.sampleIndex, continuousMidi, frame.rmsDb, 0);
                        state = TrackerState::idle;
                    }
                    // LegatoMode::bend: keep the note and let pitch bend carry the move.
                }
            }
            else
            {
                legatoCount = 0;
            }
            break;

        case TrackerState::releasing:
            if (hasPitch && std::fabs (centsBetweenMidi (continuousMidi, noteMidi)) <= settings.toleranceCents)
            {
                // A brief dropout: resume the same note without a new note-on.
                state        = TrackerState::sounding;
                releaseCount = 0;
                legatoCount  = 0;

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
