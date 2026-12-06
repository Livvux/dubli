// SPDX-License-Identifier: AGPL-3.0-only
//
// Every way a note can be cut short — a flush asked for from another thread, a
// re-prepare after a device or buffer change, a bypass — must end with a
// note-off on the audio thread, in the right block, with the bend recentred.

#include <doctest/doctest.h>

#include "dubli/Engine.h"
#include "dubli/AdaptiveYinEstimator.h"
#include "alloc_counter.h"
#include "signals.h"

#include <algorithm>
#include <thread>
#include <vector>

using namespace dubli;

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int    blockSize  = 64;

struct CollectingSink : MidiEventSink
{
    std::vector<MidiEvent> events;

    void handle (const MidiEvent& event) override { events.push_back (event); }
};

bool isNoteOn (const MidiEvent& e)  { return (e.status & 0xF0) == 0x90 && e.data2 > 0; }
bool isNoteOff (const MidiEvent& e) { return (e.status & 0xF0) == 0x80; }
bool isBend (const MidiEvent& e)    { return (e.status & 0xF0) == 0xE0; }

int count (const std::vector<MidiEvent>& events, bool (*predicate) (const MidiEvent&))
{
    return static_cast<int> (std::count_if (events.begin(), events.end(), predicate));
}

/** Runs half a second of a sung note, so a note is sounding when it returns.
    Returns the sample position after the last block. */
int64_t singNote (Engine& engine, MidiEventSink& sink, double hz = 220.0, double vibratoCents = 0.0)
{
    std::vector<float> audio (24000);
    test::addVoiceLike (audio, 0, 24000, sampleRate, hz, 0.3f, 12, vibratoCents);

    for (int offset = 0; offset < 24000; offset += blockSize)
        engine.process (audio.data() + offset, blockSize, offset, sink);

    return 24000;
}

EngineParams chromatic()
{
    EngineParams params;
    params.scaleType = ScaleType::chromatic;
    return params;
}
} // namespace

TEST_CASE ("a flush requested from another thread ends the note in the next block")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (chromatic());

    CollectingSink sink;
    const auto next = singNote (engine, sink);
    REQUIRE (count (sink.events, isNoteOn) == 1);
    REQUIRE (count (sink.events, isNoteOff) == 0);

    // The message thread asks; nothing may reach the sink until the audio
    // thread runs again.
    std::thread messageThread ([&engine] { engine.requestFlush(); });
    messageThread.join();

    CHECK (count (sink.events, isNoteOff) == 0);

    const std::vector<float> silence (blockSize, 0.0f);
    sink.events.clear();
    engine.process (silence.data(), blockSize, next, sink);

    REQUIRE (count (sink.events, isNoteOff) == 1);
    CHECK (sink.events.front().sampleIndex == next);
}

TEST_CASE ("re-preparing mid-note ends the note in the first block afterwards")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (chromatic());

    CollectingSink sink;
    singNote (engine, sink);
    REQUIRE (count (sink.events, isNoteOn) == 1);

    // A device change: new buffer size, sample positions restart at zero.
    engine.prepare (sampleRate, 256);

    const std::vector<float> silence (256, 0.0f);
    sink.events.clear();
    engine.process (silence.data(), 256, 0, sink);

    REQUIRE (count (sink.events, isNoteOff) == 1);
    CHECK (isNoteOff (sink.events.front()));
    CHECK (sink.events.front().sampleIndex == 0);
}

TEST_CASE ("two prepares before the next block still end the note")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (chromatic());

    CollectingSink sink;
    singNote (engine, sink);
    REQUIRE (count (sink.events, isNoteOn) == 1);

    // Hosts may deactivate and reactivate, or switch to offline rendering,
    // preparing twice with no block in between.
    engine.prepare (sampleRate, 256);
    engine.prepare (sampleRate, 512);

    const std::vector<float> silence (512, 0.0f);
    sink.events.clear();
    engine.process (silence.data(), 512, 0, sink);

    CHECK (count (sink.events, isNoteOff) == 1);
}

TEST_CASE ("re-preparing mid-chord ends every chord note")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);

    auto params = chromatic();
    params.noteMode  = NoteMode::chords;
    params.scaleType = ScaleType::major;
    engine.setParams (params);

    CollectingSink sink;
    singNote (engine, sink, 261.63);
    const auto ons = count (sink.events, isNoteOn);
    REQUIRE (ons == 3);

    engine.prepare (sampleRate, blockSize);

    const std::vector<float> silence (blockSize, 0.0f);
    sink.events.clear();
    engine.process (silence.data(), blockSize, 0, sink);

    CHECK (count (sink.events, isNoteOff) == ons);
}

TEST_CASE ("a flush recentres a pitch bend the synth is still holding")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);

    auto params = chromatic();
    params.bendRangeSemitones = 2;
    params.bendDeadZoneCents  = 0.0f;
    engine.setParams (params);

    // Sing 30 cents sharp of A3, so the note carries a bend away from centre.
    CollectingSink sink;
    const auto next = singNote (engine, sink, 220.0 * 1.0175);
    REQUIRE (count (sink.events, isBend) > 0);

    const auto& lastBend = *std::find_if (sink.events.rbegin(), sink.events.rend(),
                                          [] (const MidiEvent& e) { return isBend (e); });
    REQUIRE ((lastBend.data1 | (lastBend.data2 << 7)) != 8192);

    engine.requestFlush();

    const std::vector<float> silence (blockSize, 0.0f);
    sink.events.clear();
    engine.process (silence.data(), blockSize, next, sink);

    REQUIRE (count (sink.events, isBend) == 1);

    const auto& centre = *std::find_if (sink.events.begin(), sink.events.end(),
                                        [] (const MidiEvent& e) { return isBend (e); });
    CHECK ((centre.data1 | (centre.data2 << 7)) == 8192);
}

TEST_CASE ("a flush during a block is stamped at that block, not at sample zero")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (chromatic());

    CollectingSink sink;
    const auto next = singNote (engine, sink);

    auto params = chromatic();
    params.bypass = true;
    engine.setParams (params);

    const std::vector<float> silence (blockSize, 0.0f);
    sink.events.clear();
    engine.process (silence.data(), blockSize, next, sink);

    REQUIRE (count (sink.events, isNoteOff) == 1);

    for (const auto& event : sink.events)
        CHECK (event.sampleIndex == next);
}

TEST_CASE ("a requested flush does not allocate on the audio thread")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (chromatic());

    struct NullSink : MidiEventSink
    {
        void handle (const MidiEvent&) override {}
    } sink;

    const auto next = singNote (engine, sink);
    engine.requestFlush();

    const std::vector<float> silence (blockSize, 0.0f);

    test::resetAllocationCount();
    engine.process (silence.data(), blockSize, next, sink);

    CHECK (test::allocationCount() == 0);
}
