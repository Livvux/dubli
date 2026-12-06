// SPDX-License-Identifier: AGPL-3.0-only
//
// Measures the engine at 44.1 and 48 kHz with 64, 128 and 256-sample blocks:
//
// - CPU: real-time cost of a continuous, vibrato-laden phrase.
// - Latency: from each note's true start in the signal to the end of the block
//   whose processing emitted its note-on. That is when a host could first
//   deliver the MIDI, so block quantisation is included; the device's own
//   input and output latency is not.
//
// Fails if any configuration is over the CPU budget. Run it on a quiet machine;
// shared CI runners are noisy.
//
//   dubli_bench [--budget <percent-of-one-core>] [--seconds <n>]

#include "dubli/Engine.h"
#include "dubli/AdaptiveYinEstimator.h"
#include "signals.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace dubli;

namespace
{
struct CountingSink : MidiEventSink
{
    int count = 0;

    void handle (const MidiEvent&) override { ++count; }
};

/** Records the sample position of every note-on. */
struct NoteOnSink : MidiEventSink
{
    std::vector<int64_t> noteOns;

    void handle (const MidiEvent& event) override
    {
        if ((event.status & 0xF0) == 0x90 && event.data2 > 0)
            noteOns.push_back (event.sampleIndex);
    }
};

double cpuPercent (double sampleRate, int blockSize, int seconds, int& events)
{
    const auto totalSamples = static_cast<int> (sampleRate * seconds);
    const auto noteLength   = static_cast<int> (sampleRate / 2);

    // The pitch changes every half second, with vibrato and a little noise, so
    // no stage gets to sit idle.
    std::vector<float> audio (static_cast<std::size_t> (totalSamples));

    const double notes[] = { 146.83, 196.0, 220.0, 261.63, 329.63, 392.0, 440.0, 523.25, 659.25 };
    const auto noteCount = static_cast<int> (sizeof (notes) / sizeof (notes[0]));

    auto index = 0;

    for (int offset = 0; offset < totalSamples; offset += noteLength, ++index)
        test::addVoiceLike (audio, offset, std::min (noteLength, totalSamples - offset), sampleRate,
                            notes[index % noteCount], 0.3f, 12, 15.0, 5.5, 0.005f, 4321u);

    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (EngineParams{});

    CountingSink sink;
    engine.process (audio.data(), blockSize, 0, sink);   // warm-up

    const auto start = std::chrono::steady_clock::now();

    for (int offset = 0; offset < totalSamples; offset += blockSize)
        engine.process (audio.data() + offset, std::min (blockSize, totalSamples - offset), offset, sink);

    const auto elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();

    events = sink.count;
    return 100.0 * elapsed / static_cast<double> (seconds);
}

struct LatencyResult
{
    std::vector<double> all, low, mid, high;   ///< ms; low < 117 Hz <= mid < 234 Hz <= high
    int missed = 0;
    int extra  = 0;
};

double percentile (std::vector<double> values, double p)
{
    if (values.empty())
        return 0.0;

    std::sort (values.begin(), values.end());
    const auto index = static_cast<std::size_t> (p * static_cast<double> (values.size() - 1) + 0.5);
    return values[std::min (index, values.size() - 1)];
}

LatencyResult measureLatency (double sampleRate, int blockSize)
{
    // Separate notes with silence between them, so each one has a clear true
    // start. The pitches cover bass to soprano and shift a little each round so
    // the onsets do not all land at the same phase of a block.
    const double pitches[] = { 82.41, 98.0, 110.0, 130.81, 164.81, 196.0, 246.94, 329.63, 440.0, 587.33 };
    const auto pitchCount = static_cast<int> (sizeof (pitches) / sizeof (pitches[0]));
    const auto rounds     = 12;

    const auto noteLength = static_cast<int> (sampleRate * 0.30);
    const auto gapLength  = static_cast<int> (sampleRate * 0.25);
    const auto period     = noteLength + gapLength;
    const auto total      = period * pitchCount * rounds + gapLength;

    std::vector<float>   audio (static_cast<std::size_t> (total));
    std::vector<int64_t> starts;
    std::vector<double>  startPitches;

    for (int round = 0; round < rounds; ++round)
    {
        for (int p = 0; p < pitchCount; ++p)
        {
            const auto start = gapLength + period * (round * pitchCount + p) + (round * 37) % blockSize;
            const auto f0    = pitches[p] * (1.0 + 0.002 * round);

            test::addVoiceLike (audio, start, noteLength, sampleRate, f0, 0.3f, 12, 10.0, 5.5, 0.003f,
                                static_cast<std::uint32_t> (1000 + round * pitchCount + p));
            starts.push_back (start);
            startPitches.push_back (f0);
        }
    }

    AdaptiveYinEstimator estimator;
    Engine engine (estimator);
    engine.prepare (sampleRate, blockSize);
    engine.setParams (EngineParams{});

    NoteOnSink sink;
    std::vector<int64_t> emittedAtBlockEnd;

    for (int offset = 0; offset < total; offset += blockSize)
    {
        const auto count  = std::min (blockSize, total - offset);
        const auto before = sink.noteOns.size();

        engine.process (audio.data() + offset, count, offset, sink);

        for (auto i = before; i < sink.noteOns.size(); ++i)
            emittedAtBlockEnd.push_back (offset + count);
    }

    LatencyResult result;
    std::vector<bool> matched (sink.noteOns.size(), false);

    for (std::size_t n = 0; n < starts.size(); ++n)
    {
        const auto windowEnd = starts[n] + noteLength;
        auto found = false;

        for (std::size_t e = 0; e < sink.noteOns.size(); ++e)
        {
            if (matched[e] || sink.noteOns[e] < starts[n] || sink.noteOns[e] >= windowEnd)
                continue;

            matched[e] = true;
            found = true;

            const auto ms = 1000.0 * static_cast<double> (emittedAtBlockEnd[e] - starts[n]) / sampleRate;
            result.all.push_back (ms);
            (startPitches[n] < 117.0 ? result.low : startPitches[n] < 234.0 ? result.mid : result.high).push_back (ms);
            break;
        }

        if (! found)
            ++result.missed;
    }

    result.extra = static_cast<int> (std::count (matched.begin(), matched.end(), false));
    return result;
}
} // namespace

int main (int argc, char** argv)
{
    auto budgetPercent = 10.0;
    auto seconds       = 20;

    for (int i = 1; i + 1 < argc; ++i)
    {
        if (std::strcmp (argv[i], "--budget") == 0)
            budgetPercent = std::atof (argv[++i]);
        else if (std::strcmp (argv[i], "--seconds") == 0)
            seconds = std::atoi (argv[++i]);
    }

    std::printf ("CPU: %d s of continuous phrase. Latency: true note start to the end of the emitting block,\n"
                 "120 isolated notes, ms as p50/p95; bands low < 117 Hz <= mid < 234 Hz <= high.\n\n", seconds);
    std::printf ("| Rate | Block | CPU %% | All p50/p95 | Low p50/p95 | Mid p50/p95 | High p50/p95 | Missed | Extra |\n");
    std::printf ("|---|---|---|---|---|---|---|---|---|\n");

    auto pass = true;

    for (const auto sampleRate : { 44100.0, 48000.0 })
    {
        for (const auto blockSize : { 64, 128, 256 })
        {
            auto events = 0;
            const auto cpu = cpuPercent (sampleRate, blockSize, seconds, events);
            const auto lat = measureLatency (sampleRate, blockSize);

            const auto pair = [] (const std::vector<double>& v, char* out, std::size_t size)
            {
                std::snprintf (out, size, "%.1f / %.1f", percentile (v, 0.5), percentile (v, 0.95));
            };

            char all[32], low[32], mid[32], high[32];
            pair (lat.all, all, sizeof (all));
            pair (lat.low, low, sizeof (low));
            pair (lat.mid, mid, sizeof (mid));
            pair (lat.high, high, sizeof (high));

            std::printf ("| %.1f kHz | %d | %.2f | %s | %s | %s | %s | %d | %d |\n",
                         sampleRate / 1000.0, blockSize, cpu, all, low, mid, high, lat.missed, lat.extra);

            pass = pass && cpu <= budgetPercent;
        }
    }

    std::printf ("\nCPU budget %.1f%% of one core: %s\n", budgetPercent, pass ? "PASS" : "FAIL");
    return pass ? 0 : 1;
}
