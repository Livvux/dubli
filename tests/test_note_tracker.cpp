// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/NoteTracker.h"
#include "dubli/NoteMath.h"
#include "alloc_counter.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace dubli;

namespace
{
constexpr int64_t hopSize = 128;

HopFrame makeFrame (int64_t index, float f0Hz, float rmsDb = -20.0f,
                    bool gateOpen = true, float confidence = 0.9f)
{
    HopFrame frame;
    frame.sampleIndex = index * hopSize;
    frame.f0Hz        = f0Hz;
    frame.confidence  = confidence;
    frame.rmsDb       = rmsDb;
    frame.gateOpen    = gateOpen;
    return frame;
}

void feed (NoteTracker& tracker, const std::vector<HopFrame>& frames, std::vector<TrackerEvent>& events)
{
    TrackerEvent buffer[8];

    for (const auto& frame : frames)
    {
        const auto produced = tracker.process (frame, buffer, 8);

        for (int i = 0; i < produced; ++i)
            events.push_back (buffer[i]);
    }
}

int countOf (const std::vector<TrackerEvent>& events, TrackerEvent::Type type)
{
    return static_cast<int> (std::count_if (events.begin(), events.end(),
                                            [type] (const TrackerEvent& e) { return e.type == type; }));
}

/** The settings the engine uses, at 48 kHz with a 128-sample hop. */
NoteTracker::Settings engineLike()
{
    NoteTracker::Settings settings;
    settings.stabilizationHops      = 2;
    settings.toleranceCents         = 35.0f;
    settings.settleCents            = 25.0f;
    settings.releaseHops            = 6;
    settings.legatoHops             = 4;
    settings.adjacentHops           = 6;
    settings.legatoThresholdCents   = 60.0f;
    settings.adjacentThresholdCents = 70.0f;
    settings.legatoMode             = LegatoMode::retrigger;
    return settings;
}

/** Frames following a pitch curve given in fractional MIDI notes per hop. */
template <typename Curve>
std::vector<HopFrame> sung (int first, int count, Curve midiAt)
{
    std::vector<HopFrame> frames;

    for (int i = 0; i < count; ++i)
        frames.push_back (makeFrame (first + i, midiToHz (midiAt (i))));

    return frames;
}

std::vector<int> notesOf (const std::vector<TrackerEvent>& events)
{
    std::vector<int> notes;

    for (const auto& e : events)
        if (e.type == TrackerEvent::Type::noteOn || e.type == TrackerEvent::Type::noteChange)
            notes.push_back (roundMidi (e.continuousMidi));

    return notes;
}

std::vector<HopFrame> steady (int count, float f0Hz, float rmsDb = -20.0f, bool gateOpen = true)
{
    std::vector<HopFrame> frames;

    for (int i = 0; i < count; ++i)
        frames.push_back (makeFrame (i, f0Hz, rmsDb, gateOpen));

    return frames;
}
} // namespace

TEST_CASE ("a stable pitch starts a note after the stabilisation hops")
{
    NoteTracker tracker;
    NoteTracker::Settings settings;
    settings.stabilizationHops = 2;
    tracker.setSettings (settings);

    std::vector<TrackerEvent> events;
    feed (tracker, steady (10, 440.0f), events);

    CHECK (countOf (events, TrackerEvent::Type::noteOn) == 1);
    CHECK (events.front().type == TrackerEvent::Type::noteOn);
    CHECK (events.front().sampleIndex == 1 * hopSize);   // the second hop
    CHECK (tracker.getState() == TrackerState::sounding);
}

TEST_CASE ("an unstable pitch never starts a note")
{
    NoteTracker tracker;
    NoteTracker::Settings settings;
    settings.stabilizationHops = 2;
    tracker.setSettings (settings);

    std::vector<HopFrame> frames;

    for (int i = 0; i < 20; ++i)
        frames.push_back (makeFrame (i, (i % 2 == 0) ? 440.0f : 500.0f));

    std::vector<TrackerEvent> events;
    feed (tracker, frames, events);

    CHECK (countOf (events, TrackerEvent::Type::noteOn) == 0);
    CHECK (tracker.getState() != TrackerState::sounding);
}

TEST_CASE ("a note survives a short dropout")
{
    NoteTracker tracker;
    NoteTracker::Settings settings;
    settings.releaseHops = 3;
    tracker.setSettings (settings);

    auto frames = steady (5, 440.0f);

    for (int i = 0; i < 2; ++i)
        frames.push_back (makeFrame (5 + i, 0.0f, -80.0f, false));

    for (int i = 0; i < 5; ++i)
        frames.push_back (makeFrame (7 + i, 440.0f));

    std::vector<TrackerEvent> events;
    feed (tracker, frames, events);

    CHECK (countOf (events, TrackerEvent::Type::noteOn) == 1);
    CHECK (countOf (events, TrackerEvent::Type::noteOff) == 0);
    CHECK (tracker.getState() == TrackerState::sounding);
}

TEST_CASE ("a sustained dropout ends the note")
{
    NoteTracker tracker;
    NoteTracker::Settings settings;
    settings.releaseHops = 3;
    tracker.setSettings (settings);

    auto frames = steady (5, 440.0f);

    for (int i = 0; i < 6; ++i)
        frames.push_back (makeFrame (5 + i, 0.0f, -80.0f, false));

    std::vector<TrackerEvent> events;
    feed (tracker, frames, events);

    CHECK (countOf (events, TrackerEvent::Type::noteOn) == 1);
    CHECK (countOf (events, TrackerEvent::Type::noteOff) == 1);
    CHECK (tracker.getState() == TrackerState::idle);
}

TEST_CASE ("a pitch jump changes the note in retrigger mode")
{
    NoteTracker tracker;
    NoteTracker::Settings settings;
    settings.legatoMode = LegatoMode::retrigger;
    settings.legatoHops = 3;
    settings.legatoThresholdCents = 200.0f;
    tracker.setSettings (settings);

    auto frames = steady (5, 440.0f);

    for (int i = 0; i < 8; ++i)
        frames.push_back (makeFrame (5 + i, 660.0f));

    std::vector<TrackerEvent> events;
    feed (tracker, frames, events);

    // One event for the move, so the scale mapper can tell a legato change
    // from a new attack.
    std::vector<TrackerEvent> notes;
    for (const auto& e : events)
        if (e.type != TrackerEvent::Type::pitchUpdate)
            notes.push_back (e);

    REQUIRE (notes.size() == 2);
    CHECK (notes[0].type == TrackerEvent::Type::noteOn);
    CHECK (notes[1].type == TrackerEvent::Type::noteChange);
    CHECK (roundMidi (notes[1].continuousMidi) == 76);   // 660 Hz
}

TEST_CASE ("a glide between two notes commits no note in between")
{
    NoteTracker tracker;
    tracker.setSettings (engineLike());

    // A4, a glide up a major third at about 4 cents per ms, then C#5.
    auto frames = sung (0, 40, [] (int) { return 69.0f; });
    auto glide  = sung (40, 40, [] (int i) { return 69.0f + 0.1f * static_cast<float> (i); });
    auto landed = sung (80, 40, [] (int) { return 73.0f; });
    frames.insert (frames.end(), glide.begin(), glide.end());
    frames.insert (frames.end(), landed.begin(), landed.end());

    std::vector<TrackerEvent> events;
    feed (tracker, frames, events);

    CHECK (notesOf (events) == std::vector<int> { 69, 73 });
}

TEST_CASE ("a held note with vibrato stays one note")
{
    // 5.5 Hz vibrato: 50 cents deep on pitch, and 40 cents deep sung 25 cents
    // sharp. The limit is the swing reaching 70 cents past the note.
    struct Case { float centre; float depth; };

    for (const auto& c : { Case { 69.0f, 0.5f }, Case { 69.25f, 0.4f } })
    {
        NoteTracker tracker;
        tracker.setSettings (engineLike());

        const auto frames = sung (0, 375, [c] (int i)
        {
            return c.centre + c.depth * std::sin (6.2831853f * 5.5f * static_cast<float> (i) * 128.0f / 48000.0f);
        });

        std::vector<TrackerEvent> events;
        feed (tracker, frames, events);

        CHECK (notesOf (events) == std::vector<int> { 69 });
        CHECK (countOf (events, TrackerEvent::Type::noteOff) == 0);
    }
}

TEST_CASE ("a note sung sharp survives a short dropout")
{
    NoteTracker tracker;
    tracker.setSettings (engineLike());

    auto frames = sung (0, 20, [] (int) { return 69.4f; });

    for (int i = 0; i < 3; ++i)
        frames.push_back (makeFrame (20 + i, 0.0f, -80.0f, false));

    const auto back = sung (23, 20, [] (int) { return 69.45f; });
    frames.insert (frames.end(), back.begin(), back.end());

    std::vector<TrackerEvent> events;
    feed (tracker, frames, events);

    CHECK (notesOf (events) == std::vector<int> { 69 });
    CHECK (countOf (events, TrackerEvent::Type::noteOff) == 0);
}

TEST_CASE ("a semitone step sung flat still changes the note")
{
    NoteTracker tracker;
    tracker.setSettings (engineLike());

    auto frames = sung (0, 30, [] (int) { return 69.0f; });
    const auto step = sung (30, 30, [] (int) { return 69.75f; });
    frames.insert (frames.end(), step.begin(), step.end());

    std::vector<TrackerEvent> events;
    feed (tracker, frames, events);

    CHECK (notesOf (events) == std::vector<int> { 69, 70 });
}

TEST_CASE ("wavering just past a semitone boundary does not flip-flop")
{
    NoteTracker tracker;
    tracker.setSettings (engineLike());

    // Sits at A4 + 55 cents, wobbling by 10 cents every hop: closer to Bb4 on
    // paper, but never clearly past the boundary from A4.
    const auto frames = sung (0, 300, [] (int i) { return 69.55f + (i % 2 == 0 ? 0.05f : -0.05f); });

    std::vector<TrackerEvent> events;
    feed (tracker, frames, events);

    CHECK (notesOf (events).size() == 1);
}

TEST_CASE ("a note named while the voice scooped in is corrected once it settles")
{
    NoteTracker tracker;
    tracker.setSettings (engineLike());

    auto frames = sung (0, 3, [] (int) { return 68.3f; });
    const auto settled = sung (3, 40, [] (int) { return 69.05f; });
    frames.insert (frames.end(), settled.begin(), settled.end());

    std::vector<TrackerEvent> events;
    feed (tracker, frames, events);

    CHECK (notesOf (events) == std::vector<int> { 68, 69 });
}

TEST_CASE ("a doubtful start waits for more proof when asked to")
{
    auto settings = engineLike();
    settings.doubtfulConfidence = 0.9f;
    settings.doubtfulHops       = 8;

    NoteTracker tracker;
    tracker.setSettings (settings);

    std::vector<HopFrame> frames;

    for (int i = 0; i < 20; ++i)
        frames.push_back (makeFrame (i, 440.0f, -20.0f, true, i < 5 ? 0.8f : 0.97f));

    std::vector<TrackerEvent> events;
    feed (tracker, frames, events);

    REQUIRE (countOf (events, TrackerEvent::Type::noteOn) == 1);
    CHECK (events.front().sampleIndex == 9 * hopSize);   // 2 + 8 steady hops

    // A confident start keeps the short path.
    NoteTracker confident;
    confident.setSettings (settings);

    std::vector<TrackerEvent> quick;
    feed (confident, steady (10, 440.0f), quick);

    REQUIRE (countOf (quick, TrackerEvent::Type::noteOn) == 1);
    CHECK (quick.front().sampleIndex == 1 * hopSize);
}

TEST_CASE ("bend mode keeps the note through a pitch jump")
{
    NoteTracker tracker;
    NoteTracker::Settings settings;
    settings.legatoMode = LegatoMode::bend;
    settings.legatoHops = 3;
    settings.legatoThresholdCents = 200.0f;
    tracker.setSettings (settings);

    auto frames = steady (5, 440.0f);

    for (int i = 0; i < 8; ++i)
        frames.push_back (makeFrame (5 + i, 660.0f));

    std::vector<TrackerEvent> events;
    feed (tracker, frames, events);

    CHECK (countOf (events, TrackerEvent::Type::noteOn) == 1);
    CHECK (countOf (events, TrackerEvent::Type::noteOff) == 0);
    CHECK (tracker.getState() == TrackerState::sounding);
}

TEST_CASE ("off mode ends the note without retriggering")
{
    NoteTracker tracker;
    NoteTracker::Settings settings;
    settings.legatoMode = LegatoMode::off;
    settings.legatoHops = 3;
    settings.legatoThresholdCents = 200.0f;
    tracker.setSettings (settings);

    auto frames = steady (5, 440.0f);

    // Exactly enough hops at the new pitch to trip the legato rule.
    for (int i = 0; i < 3; ++i)
        frames.push_back (makeFrame (5 + i, 660.0f));

    std::vector<TrackerEvent> events;
    feed (tracker, frames, events);

    CHECK (countOf (events, TrackerEvent::Type::noteOn) == 1);
    CHECK (countOf (events, TrackerEvent::Type::noteOff) == 1);
    CHECK (tracker.getState() == TrackerState::idle);
}

TEST_CASE ("after an off-mode release the next note starts through the normal debounce")
{
    NoteTracker tracker;
    NoteTracker::Settings settings;
    settings.legatoMode = LegatoMode::off;
    settings.legatoHops = 3;
    settings.legatoThresholdCents = 200.0f;
    tracker.setSettings (settings);

    auto frames = steady (5, 440.0f);

    for (int i = 0; i < 8; ++i)
        frames.push_back (makeFrame (5 + i, 660.0f));

    std::vector<TrackerEvent> events;
    feed (tracker, frames, events);

    // One note at 440, released, then a fresh note at 660 after the debounce.
    CHECK (countOf (events, TrackerEvent::Type::noteOn) == 2);
    CHECK (countOf (events, TrackerEvent::Type::noteOff) == 1);
    CHECK (tracker.getState() == TrackerState::sounding);
}

TEST_CASE ("pitch updates are emitted while a note sounds")
{
    NoteTracker tracker;

    std::vector<TrackerEvent> events;
    feed (tracker, steady (10, 440.0f), events);

    CHECK (countOf (events, TrackerEvent::Type::pitchUpdate) >= 7);
}

TEST_CASE ("velocity follows the level")
{
    NoteTracker::Settings settings;
    settings.gateThresholdDb = -45.0f;
    settings.velocityMode = VelocityMode::fromLevel;

    struct Case { float rmsDb; int expected; };

    for (const auto& c : { Case { -6.0f, 127 }, Case { -45.0f, 1 }, Case { -25.5f, 64 } })
    {
        NoteTracker tracker;
        tracker.setSettings (settings);

        std::vector<TrackerEvent> events;
        feed (tracker, steady (4, 440.0f, c.rmsDb), events);

        REQUIRE (countOf (events, TrackerEvent::Type::noteOn) == 1);
        CHECK (events.front().velocity == c.expected);
    }
}

TEST_CASE ("fixed velocity is used when asked for")
{
    NoteTracker tracker;
    NoteTracker::Settings settings;
    settings.velocityMode = VelocityMode::fixed;
    settings.fixedVelocity = 100;
    tracker.setSettings (settings);

    std::vector<TrackerEvent> events;
    feed (tracker, steady (4, 440.0f, -30.0f), events);

    REQUIRE (countOf (events, TrackerEvent::Type::noteOn) == 1);
    CHECK (events.front().velocity == 100);
}

TEST_CASE ("flush ends a sounding note")
{
    NoteTracker tracker;

    std::vector<TrackerEvent> events;
    feed (tracker, steady (5, 440.0f), events);
    REQUIRE (tracker.isNoteSounding());

    TrackerEvent buffer[4];
    const auto produced = tracker.flush (buffer, 4);

    CHECK (produced == 1);
    CHECK (buffer[0].type == TrackerEvent::Type::noteOff);
    CHECK (tracker.getState() == TrackerState::idle);
}

TEST_CASE ("flush on a pending note emits nothing")
{
    NoteTracker tracker;
    NoteTracker::Settings settings;
    settings.stabilizationHops = 5;
    tracker.setSettings (settings);

    std::vector<TrackerEvent> events;
    feed (tracker, steady (2, 440.0f), events);
    REQUIRE (tracker.getState() == TrackerState::pending);

    TrackerEvent buffer[4];
    CHECK (tracker.flush (buffer, 4) == 0);
}

TEST_CASE ("every note-on is matched by a note-off")
{
    NoteTracker tracker;
    NoteTracker::Settings settings;
    settings.legatoMode = LegatoMode::retrigger;
    tracker.setSettings (settings);

    // A short melody with dropouts between phrases.
    std::vector<HopFrame> frames;
    auto index = 0;

    const auto addPhrase = [&] (float f0Hz, int length)
    {
        for (int i = 0; i < length; ++i)
            frames.push_back (makeFrame (index++, f0Hz));

        for (int i = 0; i < 6; ++i)
            frames.push_back (makeFrame (index++, 0.0f, -80.0f, false));
    };

    addPhrase (261.63f, 8);
    addPhrase (329.63f, 8);
    addPhrase (392.00f, 8);
    addPhrase (523.25f, 8);

    std::vector<TrackerEvent> events;
    feed (tracker, frames, events);

    TrackerEvent buffer[4];
    const auto flushed = tracker.flush (buffer, 4);

    for (int i = 0; i < flushed; ++i)
        events.push_back (buffer[i]);

    CHECK (countOf (events, TrackerEvent::Type::noteOn) == 4);
    CHECK (countOf (events, TrackerEvent::Type::noteOn) == countOf (events, TrackerEvent::Type::noteOff));
}

TEST_CASE ("process does not allocate")
{
    NoteTracker tracker;
    const auto frames = steady (64, 440.0f);
    TrackerEvent buffer[8];

    for (const auto& frame : frames)
        tracker.process (frame, buffer, 8);

    dubli::test::resetAllocationCount();

    for (const auto& frame : frames)
        tracker.process (frame, buffer, 8);

    CHECK (dubli::test::allocationCount() == 0);
}
