// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/Engine.h"
#include "dubli/AdaptiveYinEstimator.h"
#include "dubli/ScriptedEstimator.h"
#include "alloc_counter.h"
#include "signals.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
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

struct CountingSink : MidiEventSink
{
    int count = 0;

    void handle (const MidiEvent&) override { ++count; }
};

bool isNoteOn (const MidiEvent& e)  { return (e.status & 0xF0) == 0x90 && e.data2 > 0; }
bool isNoteOff (const MidiEvent& e) { return (e.status & 0xF0) == 0x80; }

int countOns (const std::vector<MidiEvent>& events)
{
    return static_cast<int> (std::count_if (events.begin(), events.end(),
                                            [] (const MidiEvent& e) { return isNoteOn (e); }));
}

int countOffs (const std::vector<MidiEvent>& events)
{
    return static_cast<int> (std::count_if (events.begin(), events.end(),
                                            [] (const MidiEvent& e) { return isNoteOff (e); }));
}

std::vector<int> noteNumbers (const std::vector<MidiEvent>& events)
{
    std::vector<int> notes;

    for (const auto& e : events)
        if (isNoteOn (e))
            notes.push_back (e.data1);

    return notes;
}

void runAudio (Engine& engine, const std::vector<float>& audio, MidiEventSink& sink, int block = blockSize)
{
    for (int offset = 0; offset < static_cast<int> (audio.size()); offset += block)
    {
        const auto count = std::min (block, static_cast<int> (audio.size()) - offset);
        engine.process (audio.data() + offset, count, offset, sink);
    }
}

EngineParams chromaticParams()
{
    EngineParams params;
    params.scaleType = ScaleType::chromatic;
    return params;
}

std::vector<float> makeToneThenSilence (double hz, int toneSamples, int totalSamples, int onset = 0)
{
    std::vector<float> audio (static_cast<std::size_t> (totalSamples));
    dubli::test::addVoiceLike (audio, onset, toneSamples, sampleRate, hz, 0.3f);
    return audio;
}
} // namespace

TEST_CASE ("a sung note produces a note-on and a note-off")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (chromaticParams());

    const auto audio = makeToneThenSilence (220.0, 24000, 48000);

    CollectingSink sink;
    runAudio (engine, audio, sink);

    CHECK (countOns (sink.events) == 1);
    CHECK (countOffs (sink.events) == 1);

    const auto notes = noteNumbers (sink.events);
    REQUIRE (notes.size() == 1);
    CHECK (notes[0] == 57);   // A3
}

TEST_CASE ("with the default bend range a whole-tone step still changes the note")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);

    auto params = chromaticParams();
    params.bendRangeSemitones = 2;
    params.legatoMode = LegatoMode::retrigger;
    engine.setParams (params);

    // C4 then D4 sung legato, no gap.
    const auto half = static_cast<int> (sampleRate * 0.4);
    std::vector<float> audio (static_cast<std::size_t> (3 * half));
    dubli::test::addVoiceLike (audio, 0, half, sampleRate, 261.63, 0.3f);
    dubli::test::addVoiceLike (audio, half, half, sampleRate, 293.66, 0.3f);

    CollectingSink sink;
    runAudio (engine, audio, sink);

    CHECK (noteNumbers (sink.events) == std::vector<int> { 60, 62 });
    CHECK (countOns (sink.events) == countOffs (sink.events));
}

TEST_CASE ("the same note sung twice with a dip between re-attacks it")
{
    // "da-da": the level drops by 20 dB for 25 ms while the voice keeps its
    // pitch, as a voiced consonant does. Low voices are analysed with windows
    // longer than the dip, so they are the hard case.
    struct Case { double hz; int note; };

    for (const auto& c : { Case { 220.0, 57 }, Case { 146.83, 50 }, Case { 103.83, 44 }, Case { 82.41, 40 } })
    {
        AdaptiveYinEstimator estimator;
        Engine engine (estimator);
        engine.prepare (sampleRate, blockSize);
        engine.setParams (chromaticParams());

        const auto total = static_cast<int> (sampleRate * 0.8);
        std::vector<float> audio (static_cast<std::size_t> (total));
        dubli::test::addVoiceLike (audio, 0, total, sampleRate, c.hz, 0.3f);

        const auto dipStart = static_cast<int> (sampleRate * 0.4);
        const auto dipEnd   = dipStart + static_cast<int> (sampleRate * 0.025);

        for (int i = dipStart; i < dipEnd; ++i)
            audio[static_cast<std::size_t> (i)] *= 0.1f;

        CollectingSink sink;
        runAudio (engine, audio, sink);

        CAPTURE (c.hz);
        CHECK (noteNumbers (sink.events) == std::vector<int> { c.note, c.note });
    }
}

TEST_CASE ("a note that fades and swells again is not re-attacked")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (chromaticParams());

    // A3 fading by 15 dB over 400 ms, then swelling back over 400 ms.
    const auto total = static_cast<int> (sampleRate * 1.2);
    std::vector<float> audio (static_cast<std::size_t> (total));
    dubli::test::addVoiceLike (audio, 0, total, sampleRate, 220.0, 0.3f);

    for (int i = 0; i < total; ++i)
    {
        const auto t = static_cast<float> (i) / 48000.0f;
        const auto db = t < 0.2f ? 0.0f : t < 0.6f ? -15.0f * (t - 0.2f) / 0.4f
                      : t < 1.0f ? -15.0f + 15.0f * (t - 0.6f) / 0.4f : 0.0f;
        audio[static_cast<std::size_t> (i)] *= std::pow (10.0f, db / 20.0f);
    }

    CollectingSink sink;
    runAudio (engine, audio, sink);

    CHECK (noteNumbers (sink.events) == std::vector<int> { 57 });
}

TEST_CASE ("a held note with vibrato and tremolo stays one note")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (chromaticParams());

    // A3 with 50 cents of vibrato and 4 dB of tremolo at 5.5 Hz, for 1.5 s.
    const auto total = static_cast<int> (sampleRate * 1.5);
    std::vector<float> audio (static_cast<std::size_t> (total));
    dubli::test::addVoiceLike (audio, 0, total, sampleRate, 220.0, 0.3f, 12, 50.0, 5.5);

    for (int i = 0; i < total; ++i)
        audio[static_cast<std::size_t> (i)] *= std::pow (10.0f, -0.1f * (1.0f + std::sin (6.2831853f * 5.5f * static_cast<float> (i) / 48000.0f)));

    CollectingSink sink;
    runAudio (engine, audio, sink);

    CHECK (noteNumbers (sink.events) == std::vector<int> { 57 });
}

TEST_CASE ("silence produces no MIDI at all")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (chromaticParams());

    const std::vector<float> silence (48000, 0.0f);

    CollectingSink sink;
    runAudio (engine, silence, sink);

    CHECK (sink.events.empty());
}

TEST_CASE ("latency from audio onset to note-on meets the engine targets")
{
    // The spec's targets include a 64-sample device buffer; the engine itself
    // is that figure minus 1.33 ms.
    struct Case { double hz; double maxMs; };

    for (const auto& c : { Case { 600.0, 13.7 }, Case { 300.0, 18.7 }, Case { 150.0, 28.7 }, Case { 80.0, 50.7 } })
    {
        AdaptiveYinEstimator estimator;
        Engine engine (estimator);
        engine.prepare (sampleRate, blockSize);
        engine.setParams (chromaticParams());

        const auto onset = 4800;
        const auto audio = makeToneThenSilence (c.hz, 48000 - onset, 48000, onset);

        CollectingSink sink;
        runAudio (engine, audio, sink);

        auto noteOnSample = static_cast<int64_t> (-1);

        for (const auto& e : sink.events)
            if (isNoteOn (e))
            {
                noteOnSample = e.sampleIndex;
                break;
            }

        REQUIRE (noteOnSample >= 0);

        const auto latencyMs = 1000.0 * static_cast<double> (noteOnSample - onset) / sampleRate;

        std::printf ("[latency] %6.1f Hz: %.2f ms from onset to note-on (budget %.1f ms)\n",
                     c.hz, latencyMs, c.maxMs);

        CHECK (latencyMs <= c.maxMs);
    }
}

TEST_CASE ("the engine reports the note it is holding and the measured latency")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (chromaticParams());

    const auto audio = makeToneThenSilence (220.0, 48000, 48000);

    CollectingSink sink;

    // Telemetry is a snapshot of the latest state, so read it while the note
    // is still sounding rather than after the audio has ended.
    for (int offset = 0; offset < 24000; offset += blockSize)
        engine.process (audio.data() + offset, blockSize, offset, sink);

    Telemetry telemetry;
    REQUIRE (engine.readTelemetry (telemetry));

    CHECK (telemetry.heldNoteCount == 1);
    CHECK (telemetry.heldNotes[0] == 57);
    CHECK (telemetry.gateOpen);
    CHECK (telemetry.latencyMs > 0.0f);
    CHECK (telemetry.latencyMs < 60.0f);
    CHECK (telemetry.state == TrackerState::sounding);
}

TEST_CASE ("scale lock moves an off-scale pitch to the nearest degree")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);

    EngineParams params;
    params.scaleType = ScaleType::minor;   // C minor, the default
    params.scaleRoot = 0;
    engine.setParams (params);

    // 249.8 Hz is MIDI 59.2, which sits between B3 (not in C minor) and C4;
    // C4 is the nearer degree.
    const auto audio = makeToneThenSilence (249.8, 24000, 48000);

    CollectingSink sink;
    runAudio (engine, audio, sink);

    const auto notes = noteNumbers (sink.events);
    REQUIRE (notes.size() == 1);
    CHECK (notes[0] == 60);
}

TEST_CASE ("chord mode emits several note-ons for one sung note")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);

    EngineParams params;
    params.scaleType = ScaleType::chromatic;
    params.noteMode  = NoteMode::chords;
    params.chordType = ChordType::triad;
    engine.setParams (params);

    const auto audio = makeToneThenSilence (261.63, 24000, 48000);   // C4

    CollectingSink sink;
    runAudio (engine, audio, sink);

    CHECK (countOns (sink.events) == 3);
    CHECK (countOffs (sink.events) == 3);
}

TEST_CASE ("flush ends a sounding note")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (chromaticParams());

    const auto audio = makeToneThenSilence (220.0, 48000, 48000);

    CollectingSink sink;
    runAudio (engine, audio, sink);
    REQUIRE (countOns (sink.events) == 1);

    engine.flush (sink);

    CHECK (countOffs (sink.events) == 1);
    CHECK (countOns (sink.events) == 1);
}

TEST_CASE ("bypass ends a sounding note and emits nothing more")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (chromaticParams());

    const auto audio = makeToneThenSilence (220.0, 48000, 48000);

    CollectingSink sink;
    runAudio (engine, audio, sink);
    REQUIRE (countOns (sink.events) == 1);

    auto params = chromaticParams();
    params.bypass = true;
    engine.setParams (params);

    runAudio (engine, audio, sink);

    CHECK (countOns (sink.events) == 1);
    CHECK (countOffs (sink.events) == 1);
}

TEST_CASE ("the engine works with a different estimator")
{
    std::vector<PitchEstimate> script;

    const auto addHops = [&script] (float hz, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            PitchEstimate estimate;
            estimate.f0Hz       = hz;
            estimate.confidence = hz > 0.0f ? 0.9f : 0.0f;
            estimate.rmsDb      = -20.0f;
            script.push_back (estimate);
        }
    };

    addHops (220.0f, 40);
    addHops (330.0f, 40);
    addHops (0.0f,   40);

    ScriptedEstimator estimator (script);
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (chromaticParams());

    // The audio only has to hold the gate open; the script decides the pitch.
    std::vector<float> audio (48000);
    dubli::test::addVoiceLike (audio, 0, 48000, sampleRate, 220.0, 0.3f);

    CollectingSink sink;
    runAudio (engine, audio, sink);

    CHECK (countOns (sink.events) == 2);
    CHECK (countOffs (sink.events) == 2);

    const auto notes = noteNumbers (sink.events);
    REQUIRE (notes.size() == 2);
    CHECK (notes[0] == 57);   // A3
    CHECK (notes[1] == 64);   // E4
}

TEST_CASE ("process does not allocate over ten seconds of audio")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (chromaticParams());

    // Ten seconds with the pitch changing every half second, so the tracker and
    // the mapper are both busy.
    std::vector<float> audio (static_cast<std::size_t> (sampleRate * 10));

    const double notes[] = { 220.0, 261.63, 329.63, 392.0, 440.0, 523.25 };
    auto index = 0;

    for (int offset = 0; offset < static_cast<int> (audio.size()); offset += 24000, ++index)
        dubli::test::addVoiceLike (audio, offset, 24000, sampleRate,
                                   notes[index % 6], 0.3f, 12, 15.0, 5.5, 0.005f, 1234u);

    CountingSink sink;

    engine.process (audio.data(), blockSize, 0, sink);   // warm-up

    dubli::test::resetAllocationCount();

    runAudio (engine, audio, sink);

    CHECK (dubli::test::allocationCount() == 0);
    CHECK (sink.count > 0);
}

TEST_CASE ("a block larger than the prepared size is handled")
{
    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);   // prepared for 64
    engine.setParams (chromaticParams());

    const auto audio = makeToneThenSilence (220.0, 24000, 48000);

    CollectingSink sink;
    runAudio (engine, audio, sink, 4096);   // but fed 4096 at a time

    CHECK (countOns (sink.events) == 1);
    CHECK (countOffs (sink.events) == 1);
}

TEST_CASE ("broken samples from the host do not stop detection for good")
{
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    const auto inf = std::numeric_limits<float>::infinity();

    for (const auto bad : { nan, inf, -inf, 1.0e30f })
    {
        AdaptiveYinEstimator estimator;
        Engine engine (estimator);
        engine.prepare (sampleRate, blockSize);
        engine.setParams (chromaticParams());

        // One block of garbage in the middle of a note, then a second note.
        auto audio = makeToneThenSilence (220.0, 24000, 96000);
        std::fill (audio.begin() + 12000, audio.begin() + 12064, bad);
        dubli::test::addVoiceLike (audio, 60000, 24000, sampleRate, 330.0, 0.3f);

        CollectingSink sink;
        runAudio (engine, audio, sink);

        CAPTURE (bad);
        CHECK (countOns (sink.events) == countOffs (sink.events));

        const auto notes = noteNumbers (sink.events);
        REQUIRE (! notes.empty());
        CHECK (notes.back() == 64);   // E4

        Telemetry telemetry;
        REQUIRE (engine.readTelemetry (telemetry));
        CHECK (std::isfinite (telemetry.rmsDb));
        CHECK_FALSE (telemetry.gateOpen);
    }
}
