// SPDX-License-Identifier: AGPL-3.0-only
//
// Scores the engine against real solo singing with human note annotations:
// the vocadito dataset (Bittner et al. 2021, CC BY 4.0,
// https://zenodo.org/records/5578807). The dataset is not part of this repo;
// download and unzip it, then pass its folder.
//
// Each track is peak-normalised to -6 dBFS and fed to the real Engine in
// fixed blocks at its own 44.1 kHz, chromatic, monophonic, everything else at
// the shipped defaults. Scored against annotator 1:
//
// - Note F1: an estimated note matches a reference note when its onset is
//   within 50 ms and its MIDI number is within half a semitone of the sung
//   pitch. Reported raw and with the median detection delay removed, so the
//   pitch decisions are visible apart from latency.
// - Onset F1: the same without the pitch condition. False/min: note-ons no
//   reference onset accounts for. Repeats: notes sung again on the same pitch.
// - Right note: share of annotated note time the engine holds that note.
// - Median note-on delay, split into starts after silence and legato changes,
//   and median note-off delay.
// - Frame scores against the F0 annotation, at the centre of the window that
//   produced each estimate: raw pitch (50 cents), chroma, octave errors.
// - Ceilings: annotator 2 against annotator 1, and the annotated F0 rounded.
//
// --key locks each take to its best-fitting major or minor key, --stable uses
// the Stable latency mode, --oracle-f0 replaces the estimated pitch with the
// annotated one to score the note tracker alone. Singers with odd numbers form
// the dev set used while tuning; even numbers are held out.
//
//   dubli_accuracy <vocadito folder> [--block <n>] [--bend <semitones>] [--tolerance <ms>] [--key] [--oracle-f0] [--stable] [--verbose]
//
// Given a 16-bit WAV file instead of the folder, it prints the notes the engine
// forms from that take (chromatic; --block, --bend and --stable apply), to check
// takes whose notes are known by design.
//
//   dubli_accuracy <take.wav> [--block <n>] [--bend <semitones>] [--stable]

#include "dubli/AdaptiveYinEstimator.h"
#include "dubli/Engine.h"
#include "dubli/NoteMath.h"
#include "dubli/ScaleTables.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

using namespace dubli;

namespace
{
double onsetToleranceSeconds = 0.05;

struct Note
{
    double onset = 0.0;
    double offset = 0.0;
    float  midi = 0.0f;   ///< fractional for references, integer for estimates
};

struct F0Point
{
    double time = 0.0;
    float  hz = 0.0f;
};

bool readWav (const std::string& path, std::vector<float>& samples, double& sampleRate)
{
    std::ifstream file (path, std::ios::binary);

    if (! file)
        return false;

    std::vector<char> bytes ((std::istreambuf_iterator<char> (file)), std::istreambuf_iterator<char>());

    const auto u16 = [&bytes] (std::size_t at) { return static_cast<unsigned> (static_cast<unsigned char> (bytes[at]))
                                                      | static_cast<unsigned> (static_cast<unsigned char> (bytes[at + 1])) << 8; };
    const auto u32 = [&] (std::size_t at) { return u16 (at) | u16 (at + 2) << 16; };

    if (bytes.size() < 12 || std::memcmp (bytes.data(), "RIFF", 4) != 0 || std::memcmp (bytes.data() + 8, "WAVE", 4) != 0)
        return false;

    int channels = 0, bits = 0;
    std::size_t at = 12;

    while (at + 8 <= bytes.size())
    {
        const auto size = static_cast<std::size_t> (u32 (at + 4));
        const auto body = at + 8;

        if (std::memcmp (bytes.data() + at, "fmt ", 4) == 0)
        {
            channels   = static_cast<int> (u16 (body + 2));
            sampleRate = static_cast<double> (u32 (body + 4));
            bits       = static_cast<int> (u16 (body + 14));

            if (u16 (body) != 1)
                return false;   // PCM only
        }
        else if (std::memcmp (bytes.data() + at, "data", 4) == 0)
        {
            if (bits != 16 || channels < 1)
                return false;

            const auto frames = std::min (size, bytes.size() - body) / static_cast<std::size_t> (2 * channels);
            samples.resize (frames);

            for (std::size_t i = 0; i < frames; ++i)
                samples[i] = static_cast<float> (static_cast<int16_t> (u16 (body + i * 2 * static_cast<std::size_t> (channels)))) / 32768.0f;

            return true;
        }

        at = body + size + (size & 1);
    }

    return false;
}

std::vector<std::vector<double>> readCsv (const std::string& path)
{
    std::vector<std::vector<double>> rows;
    std::ifstream file (path);
    std::string line;

    while (std::getline (file, line))
    {
        std::vector<double> row;
        std::stringstream stream (line);
        std::string cell;

        while (std::getline (stream, cell, ','))
            row.push_back (std::atof (cell.c_str()));

        if (! row.empty())
            rows.push_back (row);
    }

    return rows;
}

std::vector<Note> readNotes (const std::string& path)
{
    std::vector<Note> notes;

    for (const auto& row : readCsv (path))
        if (row.size() >= 3 && row[1] > 0.0)
            notes.push_back ({ row[0], row[0] + row[2], hzToMidi (static_cast<float> (row[1])) });

    std::sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.onset < b.onset; });
    return notes;
}

/** The major or minor key whose scale covers the most sung time, standing in
    for a singer who set the key lock correctly. */
std::pair<int, ScaleType> keyFor (const std::vector<Note>& notes)
{
    auto best = std::make_pair (0, ScaleType::major);
    auto bestCover = -1.0;

    for (const auto type : { ScaleType::major, ScaleType::minor })
    {
        const auto scale = getScale (type);

        for (int root = 0; root < 12; ++root)
        {
            auto cover = 0.0;

            for (const auto& n : notes)
            {
                const auto pc = ((std::lround (n.midi) - root) % 12 + 12) % 12;

                for (int i = 0; i < scale.count; ++i)
                    if (scale.degrees[i] == pc)
                        cover += n.offset - n.onset;
            }

            if (cover > bestCover)
            {
                bestCover = cover;
                best = { root, type };
            }
        }
    }

    return best;
}

/** Forwards to the real estimator and keeps every estimate, with the centre of
    the window that produced it. */
class RecordingEstimator : public PitchEstimator
{
public:
    struct Frame
    {
        double centreSeconds = 0.0;
        float  hz = 0.0f;
        float  confidence = 0.0f;
    };

    AdaptiveYinEstimator inner;
    std::vector<Frame> frames;
    const std::vector<F0Point>* truth = nullptr;   ///< replaces the pitch, for a tracker-only ceiling
    float minConfidence = 0.0f;
    double rate = 44100.0;

    void prepare (double sampleRate, int maxBlockSize) override { rate = sampleRate; inner.prepare (sampleRate, maxBlockSize); }

    int process (const float* mono, int numSamples, int64_t startSample, PitchEstimate* out, int maxOut) override
    {
        const auto produced = inner.process (mono, numSamples, startSample, out, maxOut);

        if (truth != nullptr && truth->size() > 1)
        {
            const auto step = (*truth)[1].time - (*truth)[0].time;

            for (int i = 0; i < produced; ++i)
            {
                const auto index = std::min (static_cast<std::size_t> (std::max (0.0, out[i].sampleIndex / rate / step)),
                                             truth->size() - 1);
                out[i].f0Hz       = (*truth)[index].hz;
                out[i].confidence = out[i].f0Hz > 0.0f ? 1.0f : 0.0f;
            }
        }

        // The window size is only known for the last hop; with blocks no larger
        // than the hop that is every hop.
        for (int i = 0; i < produced; ++i)
            frames.push_back ({ (static_cast<double> (out[i].sampleIndex) - inner.getLastWindowSize() / 2.0) / rate,
                                out[i].f0Hz, out[i].confidence });

        return produced;
    }

    void setSettings (const PitchEstimatorSettings& settings) noexcept override { minConfidence = settings.minConfidence; inner.setSettings (settings); }
    int  getHopSize() const noexcept override { return inner.getHopSize(); }
    int  latencySamples() const override      { return inner.latencySamples(); }
    const char* name() const override         { return "recording"; }
};

struct NoteSink : MidiEventSink
{
    double rate = 44100.0;
    std::vector<Note> notes;
    int open = -1;

    void handle (const MidiEvent& event) override
    {
        const auto type = event.status & 0xF0;
        const auto time = static_cast<double> (event.sampleIndex) / rate;

        if (type == 0x90 && event.data2 > 0)
        {
            close (time);
            notes.push_back ({ time, time, static_cast<float> (event.data1) });
            open = static_cast<int> (notes.size()) - 1;
        }
        else if ((type == 0x80 || (type == 0x90 && event.data2 == 0)) && open >= 0
                 && static_cast<int> (notes[static_cast<std::size_t> (open)].midi) == event.data1)
        {
            close (time);
        }
    }

    void close (double time)
    {
        if (open >= 0)
            notes[static_cast<std::size_t> (open)].offset = time;

        open = -1;
    }
};

struct Counts
{
    int ref = 0, est = 0, hitNote = 0, hitNoteShifted = 0, hitOnset = 0;
    int pitchOff1 = 0, pitchOffOctave = 0, pitchOffOther = 0;
    int shortNotes = 0, falseNotes = 0, repeats = 0, repeatsHit = 0;
    double seconds = 0.0;
    long voicedFrames = 0, voicedEstimated = 0, rawHits = 0, chromaHits = 0, octaveErrors = 0;
    long unvoicedFrames = 0, falseVoiced = 0;
    long refNoteTicks = 0, estNoteTicks = 0, rightNoteTicks = 0;

    void add (const Counts& o)
    {
        ref += o.ref; est += o.est; hitNote += o.hitNote; hitNoteShifted += o.hitNoteShifted; hitOnset += o.hitOnset;
        pitchOff1 += o.pitchOff1; pitchOffOctave += o.pitchOffOctave; pitchOffOther += o.pitchOffOther;
        shortNotes += o.shortNotes; falseNotes += o.falseNotes; repeats += o.repeats; repeatsHit += o.repeatsHit; seconds += o.seconds;
        voicedFrames += o.voicedFrames; voicedEstimated += o.voicedEstimated; rawHits += o.rawHits;
        chromaHits += o.chromaHits; octaveErrors += o.octaveErrors;
        unvoicedFrames += o.unvoicedFrames; falseVoiced += o.falseVoiced;
        refNoteTicks += o.refNoteTicks; estNoteTicks += o.estNoteTicks; rightNoteTicks += o.rightNoteTicks;
    }
};

double f1 (int hits, int ref, int est)
{
    return ref + est > 0 ? 2.0 * hits / static_cast<double> (ref + est) : 0.0;
}

/** Greedy one-to-one matching in onset order. Returns the matched estimate
    index for every reference note, or -1. */
std::vector<int> match (const std::vector<Note>& ref, const std::vector<Note>& est, double shift, bool needPitch)
{
    std::vector<int> result (ref.size(), -1);
    std::vector<bool> used (est.size(), false);

    for (std::size_t r = 0; r < ref.size(); ++r)
    {
        auto best = -1;
        auto bestDistance = onsetToleranceSeconds;

        for (std::size_t e = 0; e < est.size(); ++e)
        {
            if (used[e])
                continue;

            const auto distance = std::fabs (est[e].onset - shift - ref[r].onset);

            if (distance > bestDistance)
                continue;

            if (needPitch && std::fabs (est[e].midi - ref[r].midi) > 0.5f)
                continue;

            best = static_cast<int> (e);
            bestDistance = distance;
        }

        if (best >= 0)
        {
            used[static_cast<std::size_t> (best)] = true;
            result[r] = best;
        }
    }

    return result;
}

void scoreNotes (const std::vector<Note>& ref, const std::vector<Note>& est, double shift, Counts& counts)
{
    counts.ref += static_cast<int> (ref.size());
    counts.est += static_cast<int> (est.size());

    for (const auto& e : est)
        counts.shortNotes += e.offset - e.onset < 0.05;

    const auto byNote  = match (ref, est, 0.0, true);
    const auto shifted = match (ref, est, shift, true);
    const auto byOnset = match (ref, est, shift, false);

    // Notes no reference onset accounts for at all: what a player hears as junk.
    counts.falseNotes += static_cast<int> (est.size())
                       - static_cast<int> (std::count_if (byOnset.begin(), byOnset.end(), [] (int e) { return e >= 0; }));

    for (std::size_t r = 0; r < ref.size(); ++r)
    {
        counts.hitNote        += byNote[r] >= 0;
        counts.hitNoteShifted += shifted[r] >= 0;
        counts.hitOnset       += byOnset[r] >= 0;

        if (byOnset[r] >= 0 && shifted[r] < 0)
        {
            const auto error = est[static_cast<std::size_t> (byOnset[r])].midi - ref[r].midi;
            const auto semitones = std::lround (error);

            if (std::abs (semitones) == 1)            ++counts.pitchOff1;
            else if (std::abs (semitones) % 12 == 0)  ++counts.pitchOffOctave;
            else                                      ++counts.pitchOffOther;
        }

        // The same note sung again with little or no gap ("da-da"). Read it
        // next to precision: fragmenting every note also finds these.
        if (r > 0 && std::lround (ref[r].midi) == std::lround (ref[r - 1].midi)
            && ref[r].onset - ref[r - 1].offset < 0.1)
        {
            ++counts.repeats;
            counts.repeatsHit += shifted[r] >= 0;
        }

    }
}

/** Every 10 ms: which note the reference says is sung and which one the
    engine holds. Scores the right note sounding, independent of onset timing. */
void scoreSounding (const std::vector<Note>& ref, const std::vector<Note>& est, double shift, Counts& counts)
{
    const auto noteAt = [] (const std::vector<Note>& notes, double time)
    {
        for (const auto& n : notes)
            if (time >= n.onset && time < n.offset)
                return static_cast<long> (std::lround (n.midi));

        return -1L;
    };

    const auto end = std::max (ref.empty() ? 0.0 : ref.back().offset, est.empty() ? 0.0 : est.back().offset);

    for (double t = 0.0; t < end; t += 0.01)
    {
        const auto r = noteAt (ref, t);
        const auto e = noteAt (est, t + shift);

        counts.refNoteTicks   += r >= 0;
        counts.estNoteTicks   += e >= 0;
        counts.rightNoteTicks += r >= 0 && r == e;
    }
}

void scoreFrames (const std::vector<F0Point>& f0, const std::vector<RecordingEstimator::Frame>& frames,
                  float minConfidence, Counts& counts)
{
    if (f0.size() < 2)
        return;

    const auto step = f0[1].time - f0[0].time;

    for (const auto& frame : frames)
    {
        const auto index = static_cast<long> (std::lround (frame.centreSeconds / step));

        if (index < 0 || index >= static_cast<long> (f0.size()))
            continue;

        const auto refHz = f0[static_cast<std::size_t> (index)].hz;
        const auto voiced = frame.hz > 0.0f && frame.confidence >= minConfidence;

        if (refHz <= 0.0f)
        {
            ++counts.unvoicedFrames;
            counts.falseVoiced += voiced;
            continue;
        }

        ++counts.voicedFrames;

        if (! voiced)
            continue;

        ++counts.voicedEstimated;

        const auto cents = centsBetween (frame.hz, refHz);
        const auto chroma = cents - 1200.0f * std::round (cents / 1200.0f);

        counts.rawHits      += std::fabs (cents) <= 50.0f;
        counts.chromaHits   += std::fabs (chroma) <= 50.0f;
        counts.octaveErrors += std::fabs (cents) > 50.0f && std::fabs (chroma) <= 50.0f;
    }
}

struct Track
{
    int id = 0;
    int singer = 0;
    std::vector<Note> refA1, refA2, est;
    std::vector<F0Point> f0;
    std::vector<RecordingEstimator::Frame> frames;
    float minConfidence = 0.0f;
    double seconds = 0.0;
};

void print (const char* label, const Counts& c)
{
    const auto pct = [] (double num, double den) { return den > 0 ? 100.0 * num / den : 0.0; };

    std::printf ("%-10s notes %4d/%4d short %4d | note P %5.1f R %5.1f F1 %5.1f | delay-free P %5.1f R %5.1f F1 %5.1f"
                 " | onset F1 %5.1f false/min %5.1f | repeats %3d/%3d | wrong pitch +-1 %3d oct %3d other %3d"
                 " | right note R %5.1f P %5.1f | RPA %5.1f RCA %5.1f oct %4.1f VR %5.1f VFA %5.1f\n",
                 label, c.est, c.ref, c.shortNotes,
                 pct (c.hitNote, c.est), pct (c.hitNote, c.ref), 100.0 * f1 (c.hitNote, c.ref, c.est),
                 pct (c.hitNoteShifted, c.est), pct (c.hitNoteShifted, c.ref), 100.0 * f1 (c.hitNoteShifted, c.ref, c.est),
                 100.0 * f1 (c.hitOnset, c.ref, c.est), c.seconds > 0 ? 60.0 * c.falseNotes / c.seconds : 0.0,
                 c.repeatsHit, c.repeats,
                 c.pitchOff1, c.pitchOffOctave, c.pitchOffOther,
                 pct (c.rightNoteTicks, c.refNoteTicks), pct (c.rightNoteTicks, c.estNoteTicks),
                 pct (c.rawHits, c.voicedFrames), pct (c.chromaHits, c.voicedFrames),
                 pct (c.octaveErrors, c.voicedFrames), pct (c.voicedEstimated, c.voicedFrames),
                 pct (c.falseVoiced, c.unvoicedFrames));
}
/** Peak-normalises the take to -6 dBFS and runs the engine over it block by block. */
std::vector<Note> runEngine (std::vector<float>& audio, double rate, PitchEstimator& estimator,
                             const EngineParams& params, int blockSize)
{
    auto peak = 0.0f;

    for (auto s : audio)
        peak = std::max (peak, std::fabs (s));

    if (peak > 0.0f)
        for (auto& s : audio)
            s *= 0.5f / peak;

    Engine engine (estimator);
    engine.prepare (rate, blockSize);
    engine.setParams (params);

    NoteSink sink;
    sink.rate = rate;

    const auto total = static_cast<int> (audio.size());

    for (int start = 0; start < total; start += blockSize)
        engine.process (audio.data() + start, std::min (blockSize, total - start), start, sink);

    engine.requestFlush();
    std::vector<float> silence (static_cast<std::size_t> (blockSize), 0.0f);
    engine.process (silence.data(), blockSize, total, sink);
    sink.close (static_cast<double> (total) / rate);

    return sink.notes;
}

} // namespace

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf (stderr, "usage: dubli_accuracy <vocadito folder> [--block <n>] [--bend <semitones>] [--tolerance <ms>] [--key] [--oracle-f0] [--stable] [--verbose]\n       dubli_accuracy <take.wav> [--block <n>] [--bend <semitones>] [--stable]\n");
        return 2;
    }

    const std::string root = argv[1];
    auto blockSize = 64;
    auto bend = 2;
    auto verbose = false;
    auto keyLock = false;
    auto oracleF0 = false;
    auto latencyMode = LatencyMode::balanced;

    for (int i = 2; i < argc; ++i)
    {
        if (std::strcmp (argv[i], "--block") == 0 && i + 1 < argc)      blockSize = std::max (16, std::atoi (argv[++i]));
        else if (std::strcmp (argv[i], "--bend") == 0 && i + 1 < argc)  bend = std::clamp (std::atoi (argv[++i]), 0, 12);
        else if (std::strcmp (argv[i], "--tolerance") == 0 && i + 1 < argc) onsetToleranceSeconds = std::atof (argv[++i]) / 1000.0;
        else if (std::strcmp (argv[i], "--key") == 0)                   keyLock = true;
        else if (std::strcmp (argv[i], "--oracle-f0") == 0)             oracleF0 = true;
        else if (std::strcmp (argv[i], "--stable") == 0)                latencyMode = LatencyMode::stable;
        else if (std::strcmp (argv[i], "--verbose") == 0)               verbose = true;
    }

    // track_id,singer_id,...; the singer column reads "S<n>".
    if (root.size() > 4 && root.compare (root.size() - 4, 4, ".wav") == 0)
    {
        std::vector<float> audio;
        double rate = 0.0;

        if (! readWav (root, audio, rate))
        {
            std::fprintf (stderr, "cannot read %s (16-bit PCM WAV expected)\n", root.c_str());
            return 2;
        }

        RecordingEstimator estimator;
        EngineParams params;
        params.scaleType = ScaleType::chromatic;
        params.bendRangeSemitones = bend;
        params.latencyMode = latencyMode;

        const auto notes = runEngine (audio, rate, estimator, params, blockSize);
        auto shortNotes = 0;

        for (const auto& n : notes)
        {
            std::printf ("%8.3f %8.3f  %d\n", n.onset, n.offset, static_cast<int> (n.midi));
            shortNotes += n.offset - n.onset < 0.05;
        }

        std::printf ("%zu notes, %d shorter than 50 ms, in %.1f s\n", notes.size(), shortNotes,
                     static_cast<double> (audio.size()) / rate);
        return 0;
    }

    std::map<int, int> singerOf;

    {
        std::ifstream file (root + "/vocadito_metadata.csv");
        std::string line;

        while (std::getline (file, line))
        {
            const auto comma = line.find (",S");

            if (comma != std::string::npos)
                singerOf[std::atoi (line.c_str())] = std::atoi (line.c_str() + comma + 2);
        }
    }

    if (singerOf.empty())
    {
        std::fprintf (stderr, "no vocadito_metadata.csv in %s\n", root.c_str());
        return 2;
    }

    std::vector<Track> tracks;

    for (const auto& [id, singer] : singerOf)
    {
        const auto base = std::to_string (id);

        Track track;
        track.id = id;
        track.singer = singer;
        track.refA1 = readNotes (root + "/Annotations/Notes/vocadito_" + base + "_notesA1.csv");
        track.refA2 = readNotes (root + "/Annotations/Notes/vocadito_" + base + "_notesA2.csv");

        for (const auto& row : readCsv (root + "/Annotations/F0/vocadito_" + base + "_f0.csv"))
            if (row.size() >= 2)
                track.f0.push_back ({ row[0], static_cast<float> (row[1]) });

        std::vector<float> audio;
        double rate = 0.0;

        if (! readWav (root + "/Audio/vocadito_" + base + ".wav", audio, rate) || track.refA1.empty())
        {
            std::fprintf (stderr, "skipping track %d: audio or notes missing\n", id);
            continue;
        }

        RecordingEstimator estimator;
        estimator.truth = oracleF0 ? &track.f0 : nullptr;

        EngineParams params;
        params.scaleType = ScaleType::chromatic;

        if (keyLock)
            std::tie (params.scaleRoot, params.scaleType) = keyFor (track.refA1);

        params.bendRangeSemitones = bend;
        params.latencyMode = latencyMode;

        const auto total = static_cast<int> (audio.size());
        track.est = runEngine (audio, rate, estimator, params, blockSize);
        track.seconds = static_cast<double> (total) / rate;
        track.frames = estimator.frames;
        track.minConfidence = estimator.minConfidence;
        tracks.push_back (std::move (track));
    }

    // Median detection delay over onset-only matches with a generous window,
    // split into notes that start from silence and legato note changes.
    std::vector<double> delays, fromSilence, legato;

    for (const auto& track : tracks)
        for (std::size_t r = 0; r < track.refA1.size(); ++r)
        {
            const auto& ref = track.refA1[r];
            auto best = 1.0e9;

            for (const auto& e : track.est)
                if (e.onset - ref.onset > -0.05 && e.onset - ref.onset < 0.15 && std::fabs (e.onset - ref.onset) < std::fabs (best))
                    best = e.onset - ref.onset;

            if (best > 1.0e8)
                continue;

            delays.push_back (best);
            (r == 0 || ref.onset - track.refA1[r - 1].offset > 0.05 ? fromSilence : legato).push_back (best);
        }

    const auto median = [] (std::vector<double>& values)
    {
        std::sort (values.begin(), values.end());
        return values.empty() ? 0.0 : values[values.size() / 2];
    };

    const auto delay = median (delays);

    // Median note-off delay over notes matched on onset and pitch.
    std::vector<double> offDelays;

    for (const auto& track : tracks)
    {
        const auto matched = match (track.refA1, track.est, delay, true);

        for (std::size_t r = 0; r < matched.size(); ++r)
            if (matched[r] >= 0)
                offDelays.push_back (track.est[static_cast<std::size_t> (matched[r])].offset - track.refA1[r].offset);
    }
    Counts dev, holdout, human, oracle, againstA2;

    for (const auto& track : tracks)
    {
        Counts c;
        c.seconds = track.seconds;
        scoreNotes (track.refA1, track.est, delay, c);
        scoreSounding (track.refA1, track.est, delay, c);
        scoreFrames (track.f0, track.frames, track.minConfidence, c);

        if (verbose)
        {
            char label[32];
            std::snprintf (label, sizeof label, "track %d", track.id);
            print (label, c);
        }

        (track.singer % 2 == 1 ? dev : holdout).add (c);

        {
            // Ceiling for any frame-by-frame quantiser: the annotated F0, rounded.
            std::vector<Note> quantised;

            for (std::size_t i = 0; i + 1 < track.f0.size(); ++i)
            {
                const auto midi = track.f0[i].hz > 0.0f ? static_cast<float> (std::lround (hzToMidi (track.f0[i].hz))) : -1.0f;

                if (midi >= 0.0f && ! quantised.empty() && quantised.back().midi == midi
                    && std::fabs (quantised.back().offset - track.f0[i].time) < 1.0e-6)
                    quantised.back().offset = track.f0[i + 1].time;
                else if (midi >= 0.0f)
                    quantised.push_back ({ track.f0[i].time, track.f0[i + 1].time, midi });
            }

            scoreNotes (track.refA1, quantised, 0.0, oracle);
            scoreSounding (track.refA1, quantised, 0.0, oracle);
        }

        if (! track.refA2.empty())
        {
            againstA2.seconds += track.seconds;
            scoreNotes (track.refA2, track.est, delay, againstA2);
            scoreSounding (track.refA2, track.est, delay, againstA2);

            auto rounded = track.refA2;

            for (auto& n : rounded)
                n.midi = static_cast<float> (std::lround (n.midi));

            scoreNotes (track.refA1, rounded, 0.0, human);
            scoreSounding (track.refA1, rounded, 0.0, human);
        }
    }

    Counts all = dev;
    all.add (holdout);

    std::printf ("block %d, bend %d, onset tolerance %.0f ms, %zu tracks; median note-on delay %.1f ms"
                 " (from silence %.1f ms, legato %.1f ms), note-off delay %.1f ms\n",
                 blockSize, bend, 1000.0 * onsetToleranceSeconds, tracks.size(),
                 1000.0 * delay, 1000.0 * median (fromSilence), 1000.0 * median (legato), 1000.0 * median (offDelays));
    print ("dev", dev);
    print ("holdout", holdout);
    print ("all", all);
    print ("all vs A2", againstA2);
    print ("human A2", human);
    print ("F0 rounded", oracle);

    return 0;
}
