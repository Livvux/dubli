// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/ScaleMapper.h"
#include "alloc_counter.h"

#include <algorithm>
#include <vector>

using namespace dubli;

namespace
{
TrackerEvent makeEvent (TrackerEvent::Type type, float continuousMidi,
                        int64_t sampleIndex = 0, int velocity = 100)
{
    TrackerEvent event;
    event.type           = type;
    event.sampleIndex    = sampleIndex;
    event.continuousMidi = continuousMidi;
    event.rmsDb          = -20.0f;
    event.velocity       = velocity;
    return event;
}

int run (ScaleMapper& mapper, const TrackerEvent& event, std::vector<MidiEvent>& out)
{
    MidiEvent buffer[8];
    const auto produced = mapper.process (event, buffer, 8);

    for (int i = 0; i < produced; ++i)
        out.push_back (buffer[i]);

    return produced;
}

int bendValueOf (const MidiEvent& event)
{
    return static_cast<int> (event.data1) | (static_cast<int> (event.data2) << 7);
}

bool isNoteOn (const MidiEvent& event)  { return (event.status & 0xF0) == 0x90; }
bool isNoteOff (const MidiEvent& event) { return (event.status & 0xF0) == 0x80; }
bool isBend (const MidiEvent& event)    { return (event.status & 0xF0) == 0xE0; }

std::vector<int> noteOns (const std::vector<MidiEvent>& events)
{
    std::vector<int> notes;

    for (const auto& e : events)
        if (isNoteOn (e))
            notes.push_back (e.data1);

    return notes;
}

int countBends (const std::vector<MidiEvent>& events)
{
    return static_cast<int> (std::count_if (events.begin(), events.end(),
                                            [] (const MidiEvent& e) { return isBend (e); }));
}

ScaleMapper::Settings chromaticSettings()
{
    ScaleMapper::Settings settings;
    settings.scaleType = ScaleType::chromatic;
    settings.scaleRoot = 0;
    return settings;
}
} // namespace

TEST_CASE ("chromatic scale passes the pitch through")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);
    mapper.setSettings (chromaticSettings());

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.4f, 0, 96), events);

    REQUIRE (events.size() == 1);
    CHECK (isNoteOn (events[0]));
    CHECK (events[0].status == 0x90);      // channel 1
    CHECK (events[0].data1 == 60);
    CHECK (events[0].data2 == 96);
    CHECK (mapper.getHeldNoteCount() == 1);
}

TEST_CASE ("the major scale snaps to the nearest degree")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);

    ScaleMapper::Settings settings;
    settings.scaleType = ScaleType::major;
    mapper.setSettings (settings);

    struct Case { float pitch; int expected; };

    for (const auto& c : { Case { 60.4f, 60 }, Case { 61.2f, 62 }, Case { 63.6f, 64 }, Case { 65.4f, 65 } })
    {
        ScaleMapper fresh;
        fresh.prepare (48000.0, 128);
        fresh.setSettings (settings);

        std::vector<MidiEvent> events;
        run (fresh, makeEvent (TrackerEvent::Type::noteOn, c.pitch), events);

        REQUIRE (events.size() == 1);
        CHECK (events[0].data1 == c.expected);
    }
}

TEST_CASE ("the minor scale snaps to its own degrees")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);

    ScaleMapper::Settings settings;
    settings.scaleType = ScaleType::minor;
    mapper.setSettings (settings);

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 63.6f), events);

    REQUIRE (events.size() == 1);
    CHECK (events[0].data1 == 63);   // E flat is in C minor, E natural is not
}

TEST_CASE ("hysteresis keeps the previous note at a boundary")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);

    ScaleMapper::Settings settings;
    settings.scaleType = ScaleType::major;
    mapper.setSettings (settings);

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 61.2f), events);
    REQUIRE (events.back().data1 == 62);

    // 60.95 is nearer C, but only by 10 cents, which is inside the 15-cent band.
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.95f), events);
    CHECK (noteOns (events).back() == 62);

    // 60.5 is clearly nearer C, so the note moves.
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.5f), events);
    CHECK (noteOns (events).back() == 60);
}

TEST_CASE ("transpose and octave shift are applied")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);

    auto settings = chromaticSettings();
    settings.transpose   = 12;
    settings.octaveShift = 1;
    mapper.setSettings (settings);

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);

    REQUIRE (events.size() == 1);
    CHECK (events[0].data1 == 84);
}

TEST_CASE ("the MIDI channel appears in the status byte")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);

    auto settings = chromaticSettings();
    settings.midiChannel = 5;
    mapper.setSettings (settings);

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);

    REQUIRE (events.size() == 1);
    CHECK (events[0].status == 0x94);
}

TEST_CASE ("a triad is voiced around C4")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);

    ScaleMapper::Settings settings;
    settings.scaleType = ScaleType::major;
    settings.noteMode  = NoteMode::chords;
    settings.chordType = ChordType::triad;
    mapper.setSettings (settings);

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);

    const auto notes = noteOns (events);
    REQUIRE (notes.size() == 3);
    CHECK (notes == std::vector<int> { 55, 60, 64 });
}

TEST_CASE ("a seventh chord adds the seventh")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);

    ScaleMapper::Settings settings;
    settings.scaleType = ScaleType::major;
    settings.noteMode  = NoteMode::chords;
    settings.chordType = ChordType::seventh;
    mapper.setSettings (settings);

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);

    const auto notes = noteOns (events);
    REQUIRE (notes.size() == 4);
    CHECK (notes == std::vector<int> { 55, 59, 60, 64 });
}

TEST_CASE ("a power chord is root and fifth")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);

    ScaleMapper::Settings settings;
    settings.scaleType = ScaleType::major;
    settings.noteMode  = NoteMode::chords;
    settings.chordType = ChordType::power;
    mapper.setSettings (settings);

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);

    const auto notes = noteOns (events);
    REQUIRE (notes.size() == 2);
    CHECK (notes == std::vector<int> { 55, 60 });
}

TEST_CASE ("an octave chord is two distinct notes an octave apart")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);

    ScaleMapper::Settings settings;
    settings.scaleType = ScaleType::major;
    settings.noteMode  = NoteMode::chords;
    settings.chordType = ChordType::octave;
    mapper.setSettings (settings);

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);

    const auto notes = noteOns (events);
    REQUIRE (notes.size() == 2);
    CHECK (notes[1] - notes[0] == 12);
}

TEST_CASE ("note-off releases every held chord note")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);

    ScaleMapper::Settings settings;
    settings.scaleType = ScaleType::major;
    settings.noteMode  = NoteMode::chords;
    mapper.setSettings (settings);

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);
    run (mapper, makeEvent (TrackerEvent::Type::noteOff, 60.0f), events);

    const auto offs = static_cast<int> (std::count_if (events.begin(), events.end(),
                                                       [] (const MidiEvent& e) { return isNoteOff (e); }));

    CHECK (offs == 3);
    CHECK (mapper.getHeldNoteCount() == 0);
}

TEST_CASE ("a new note releases the previous one first")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);
    mapper.setSettings (chromaticSettings());

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 64.0f), events);

    REQUIRE (events.size() == 3);
    CHECK (isNoteOn (events[0]));
    CHECK (isNoteOff (events[1]));
    CHECK (isNoteOn (events[2]));
    CHECK (events[2].data1 == 64);
}

TEST_CASE ("bend follows the deviation from the emitted note")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);
    mapper.setSettings (chromaticSettings());

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);

    for (int i = 0; i < 60; ++i)
        run (mapper, makeEvent (TrackerEvent::Type::pitchUpdate, 60.5f, i * 128), events);

    REQUIRE (countBends (events) >= 1);

    // Half a semitone of a two-semitone range is a quarter of the bend travel.
    const auto last = bendValueOf (events.back());
    CHECK (last == doctest::Approx (10240.0).epsilon (0.002));
}

TEST_CASE ("bend is clamped to the range")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);
    mapper.setSettings (chromaticSettings());

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);

    for (int i = 0; i < 60; ++i)
        run (mapper, makeEvent (TrackerEvent::Type::pitchUpdate, 66.0f, i * 128), events);

    CHECK (bendValueOf (events.back()) == 16383);
}

TEST_CASE ("the dead zone suppresses small deviations")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);
    mapper.setSettings (chromaticSettings());

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);

    for (int i = 0; i < 20; ++i)
        run (mapper, makeEvent (TrackerEvent::Type::pitchUpdate, 60.03f, i * 128), events);

    CHECK (countBends (events) == 0);
}

TEST_CASE ("bend settles instead of spamming")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);
    mapper.setSettings (chromaticSettings());

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);

    for (int i = 0; i < 60; ++i)
        run (mapper, makeEvent (TrackerEvent::Type::pitchUpdate, 60.5f, i * 128), events);

    const auto settled = countBends (events);
    CHECK (settled >= 1);

    for (int i = 60; i < 80; ++i)
        run (mapper, makeEvent (TrackerEvent::Type::pitchUpdate, 60.5f, i * 128), events);

    CHECK (countBends (events) == settled);   // nothing further once it has settled
}

TEST_CASE ("an anchored bend stays centred where the voice settled and follows it away")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);

    auto settings = chromaticSettings();
    settings.bendAnchor = true;
    mapper.setSettings (settings);

    // The singer scoops up from a quarter tone flat, then sits 30 cents sharp
    // of C4 for half a second: well outside the dead zone, but no bend.
    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 59.75f), events);

    for (int i = 0; i < 180; ++i)
        run (mapper, makeEvent (TrackerEvent::Type::pitchUpdate, i < 15 ? 59.75f + 0.04f * static_cast<float> (i) : 60.3f, i * 128), events);

    CHECK (countBends (events) == 0);

    // Bending up half a semitone from there bends by half a semitone.
    for (int i = 180; i < 240; ++i)
        run (mapper, makeEvent (TrackerEvent::Type::pitchUpdate, 60.8f, i * 128), events);

    REQUIRE (countBends (events) >= 1);
    CHECK (bendValueOf (events.back()) == doctest::Approx (10240.0).epsilon (0.002));

    // The next note recentres the bend and anchors afresh.
    events.clear();
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 64.1f, 240 * 128), events);

    for (int i = 241; i < 420; ++i)
        run (mapper, makeEvent (TrackerEvent::Type::pitchUpdate, 64.1f, i * 128), events);

    REQUIRE (countBends (events) == 1);
    const auto bend = std::find_if (events.begin(), events.end(), isBend);
    CHECK (bendValueOf (*bend) == ScaleMapper::centreBend);
}

TEST_CASE ("without the anchor the same voice bends from the grid")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);
    mapper.setSettings (chromaticSettings());

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.3f), events);

    for (int i = 0; i < 60; ++i)
        run (mapper, makeEvent (TrackerEvent::Type::pitchUpdate, 60.3f, i * 128), events);

    REQUIRE (countBends (events) >= 1);
    CHECK (bendValueOf (events.back()) > ScaleMapper::centreBend + 1000);
}

TEST_CASE ("a MIDI channel change mid-note ends the note and its bend on the channel it began on")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);
    auto settings = chromaticSettings();
    mapper.setSettings (settings);

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);

    for (int i = 0; i < 20; ++i)
        run (mapper, makeEvent (TrackerEvent::Type::pitchUpdate, 60.5f, i * 128), events);

    settings.midiChannel = 5;
    mapper.setSettings (settings);
    events.clear();

    run (mapper, makeEvent (TrackerEvent::Type::pitchUpdate, 60.6f, 20 * 128), events);
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 62.0f, 21 * 128), events);

    // The bend update, the note-off and the bend reset stay on channel 1; only
    // the new note moves to channel 5.
    REQUIRE (events.size() >= 3);

    for (const auto& e : events)
        CHECK ((e.status & 0x0F) == (isNoteOn (e) ? 4 : 0));

    CHECK (std::count_if (events.begin(), events.end(), isNoteOff) == 1);
    CHECK (std::count_if (events.begin(), events.end(), isNoteOn) == 1);

    std::vector<MidiEvent> flushed (8);
    flushed.resize (static_cast<std::size_t> (mapper.flush (flushed.data(), 8)));
    REQUIRE (flushed.size() == 1);
    CHECK (flushed[0].status == 0x84);
}

TEST_CASE ("an octave change mid-note moves the held note instead of bending it")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);
    auto settings = chromaticSettings();
    mapper.setSettings (settings);

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);

    settings.octaveShift = 1;
    mapper.setSettings (settings);
    events.clear();

    for (int i = 0; i < 40; ++i)
        run (mapper, makeEvent (TrackerEvent::Type::pitchUpdate, 60.0f, i * 128), events);

    CHECK (std::count_if (events.begin(), events.end(), isNoteOff) == 1);
    CHECK (noteOns (events) == std::vector<int> { 72 });
    CHECK (countBends (events) == 0);
}

TEST_CASE ("a bend range of zero disables bend")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);

    auto settings = chromaticSettings();
    settings.bendRangeSemitones = 0;
    mapper.setSettings (settings);

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);

    for (int i = 0; i < 20; ++i)
        run (mapper, makeEvent (TrackerEvent::Type::pitchUpdate, 62.0f, i * 128), events);

    CHECK (countBends (events) == 0);
}

TEST_CASE ("flush releases held notes")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);
    mapper.setSettings (chromaticSettings());

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);
    REQUIRE (mapper.getHeldNoteCount() == 1);

    MidiEvent buffer[8];
    const auto produced = mapper.flush (buffer, 8);

    CHECK (produced == 1);
    CHECK (isNoteOff (buffer[0]));
    CHECK (mapper.getHeldNoteCount() == 0);
}

TEST_CASE ("process does not allocate")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);
    mapper.setSettings (chromaticSettings());

    MidiEvent buffer[8];
    std::vector<MidiEvent> warmup;

    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), warmup);
    mapper.process (makeEvent (TrackerEvent::Type::pitchUpdate, 60.5f), buffer, 8);

    dubli::test::resetAllocationCount();

    for (int i = 0; i < 20; ++i)
        mapper.process (makeEvent (TrackerEvent::Type::pitchUpdate, 60.5f), buffer, 8);

    CHECK (dubli::test::allocationCount() == 0);
}

TEST_CASE ("a legato change the scale lock maps onto the held note is no new note")
{
    ScaleMapper mapper;
    mapper.prepare (48000.0, 128);

    auto settings = chromaticSettings();
    settings.scaleType = ScaleType::major;   // C major: C# is not in it
    settings.bendRangeSemitones = 2;
    mapper.setSettings (settings);

    std::vector<MidiEvent> events;
    run (mapper, makeEvent (TrackerEvent::Type::noteOn, 60.0f), events);
    run (mapper, makeEvent (TrackerEvent::Type::noteChange, 60.9f), events);   // C#, snaps back to C

    CHECK (noteOns (events) == std::vector<int> { 60 });
    CHECK (std::none_of (events.begin(), events.end(), isNoteOff));

    // A change that lands on another scale note ends the old note first.
    run (mapper, makeEvent (TrackerEvent::Type::noteChange, 62.0f), events);

    CHECK (noteOns (events) == std::vector<int> { 60, 62 });
    CHECK (std::count_if (events.begin(), events.end(), isNoteOff) == 1);
}
