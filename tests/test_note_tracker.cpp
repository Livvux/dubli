// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/NoteTracker.h"
#include "alloc_counter.h"

#include <algorithm>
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

TEST_CASE ("a pitch jump retriggers in retrigger mode")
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

    CHECK (countOf (events, TrackerEvent::Type::noteOn) == 2);
    CHECK (countOf (events, TrackerEvent::Type::noteOff) == 1);

    // The order must be on, off, on.
    std::vector<TrackerEvent::Type> types;
    for (const auto& e : events)
        if (e.type != TrackerEvent::Type::pitchUpdate)
            types.push_back (e.type);

    REQUIRE (types.size() == 3);
    CHECK (types[0] == TrackerEvent::Type::noteOn);
    CHECK (types[1] == TrackerEvent::Type::noteOff);
    CHECK (types[2] == TrackerEvent::Type::noteOn);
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
