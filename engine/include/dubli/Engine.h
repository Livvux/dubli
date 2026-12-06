// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "dubli/EngineParams.h"
#include "dubli/InputConditioner.h"
#include "dubli/NoteTracker.h"
#include "dubli/OnsetDetector.h"
#include "dubli/PitchEstimator.h"
#include "dubli/ScaleMapper.h"
#include "dubli/Telemetry.h"
#include "dubli/TripleBuffer.h"
#include "dubli/Types.h"

#include <array>
#include <atomic>
#include <vector>

namespace dubli
{

/** The whole audio-to-MIDI pipeline: condition, estimate pitch, detect onsets,
    track notes, map to MIDI.

    The pitch estimator is injected, so a future model backend can replace the
    DSP one without touching anything else. process() never allocates, locks or
    blocks, which is what makes it safe on the audio thread. */
class Engine
{
public:
    /** @param estimator must outlive the engine */
    explicit Engine (PitchEstimator& estimator);

    /** Call while stopped. Allocates the working buffers. A note still
        sounding from before is ended at the start of the next process(). */
    void prepare (double sampleRate, int maxBlockSize);

    void setParams (const EngineParams& newParams) noexcept;
    const EngineParams& getParams() const noexcept { return params; }

    /** Processes one block of mono audio and sends MIDI to the sink. */
    void process (const float* mono, int numSamples, int64_t startSample, MidiEventSink& sink) noexcept;

    /** Ends every sounding note now. Only call it from the thread that calls
        process(), or while process() cannot run. */
    void flush (MidiEventSink& sink) noexcept;

    /** Any thread: ends every sounding note at the start of the next process(). */
    void requestFlush() noexcept { flushRequested.store (true, std::memory_order_release); }

    /** Latest snapshot for the UI. Returns false when nothing new was published. */
    bool readTelemetry (Telemetry& out) noexcept;

    /** Samples between the gate opening and the last note-on. */
    int64_t getLastNoteOnLatencySamples() const noexcept { return lastNoteOnLatency; }

private:
    void applyParams() noexcept;
    void processChunk (const float* mono, int numSamples, int64_t startSample, MidiEventSink& sink) noexcept;
    void publish() noexcept;

    PitchEstimator& estimator;

    EngineParams params;

    InputConditioner conditioner;
    OnsetDetector   onsetDetector;
    NoteTracker     noteTracker;
    ScaleMapper     scaleMapper;

    TripleBuffer<Telemetry> telemetry;

    std::vector<float>         scratch;
    std::vector<PitchEstimate> estimates;
    std::vector<TrackerEvent>  trackerEvents;
    std::vector<MidiEvent>     midiEvents;

    /** Note-offs and a bend reset carried over a prepare(). */
    std::array<MidiEvent, ScaleMapper::maxChordNotes + 1> pendingEvents {};
    int pendingCount = 0;

    std::atomic<bool> flushRequested { false };

    /** Where flush() stamps its events: the current or next block's start. */
    int64_t flushSample = 0;

    double sampleRate   = 48000.0;
    int    maxBlockSize = 512;

    bool    previousGateOpen = false;
    int64_t gateOpenedSample = 0;
    int64_t lastNoteOnLatency = 0;
    bool    hasNoteOnLatency  = false;

    float lastF0         = 0.0f;
    float lastConfidence = 0.0f;
};

} // namespace dubli
