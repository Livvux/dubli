// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/Engine.h"

#include <algorithm>
#include <cmath>

namespace dubli
{

Engine::Engine (PitchEstimator& estimatorIn)
    : estimator (estimatorIn)
{
}

void Engine::prepare (double newSampleRate, int newMaxBlockSize)
{
    // The synth downstream still holds whatever was sounding; keep the
    // note-offs for the first block after this, adding to any kept by a
    // prepare that came before it.
    pendingCount += scaleMapper.flush (pendingEvents.data() + pendingCount,
                                       static_cast<int> (pendingEvents.size()) - pendingCount);

    sampleRate   = newSampleRate;
    maxBlockSize = std::max (newMaxBlockSize, 16);

    estimator.prepare (sampleRate, maxBlockSize);

    const auto hop = std::max (estimator.getHopSize(), 1);

    conditioner.prepare (sampleRate, maxBlockSize);
    onsetDetector.prepare (sampleRate, hop);
    scaleMapper.prepare (sampleRate, hop);

    scratch.assign (static_cast<std::size_t> (maxBlockSize), 0.0f);

    const auto hopsPerBlock = maxBlockSize / hop + 4;
    estimates.assign (static_cast<std::size_t> (hopsPerBlock), PitchEstimate{});
    trackerEvents.assign (16, TrackerEvent{});
    midiEvents.assign (32, MidiEvent{});

    previousGateOpen  = false;
    gateOpenedSample  = 0;
    awaitingFirstNote = false;
    lastNoteOnLatency = 0;
    hasNoteOnLatency  = false;
    lastF0            = 0.0f;
    lastConfidence    = 0.0f;

    noteTracker.reset();
    applyParams();
}

void Engine::setParams (const EngineParams& newParams) noexcept
{
    params = newParams;
    applyParams();
}

void Engine::applyParams() noexcept
{
    const auto minConfidence = 0.85f - 0.35f * std::clamp (params.sensitivity, 0.0f, 1.0f);

    PitchEstimatorSettings estimatorSettings;
    estimatorSettings.pitchRangeLowHz  = params.pitchRangeLowHz;
    estimatorSettings.pitchRangeHighHz = params.pitchRangeHighHz;
    estimatorSettings.minConfidence    = minConfidence;
    estimator.setSettings (estimatorSettings);

    // Timings are in seconds and become hops here, so they hold at any rate.
    const auto hopSeconds = static_cast<double> (std::max (estimator.getHopSize(), 1)) / sampleRate;
    const auto hops = [hopSeconds] (double seconds) { return std::max (1, static_cast<int> (std::lround (seconds / hopSeconds))); };

    NoteTracker::Settings trackerSettings;
    trackerSettings.stabilizationHops =
        std::clamp (1 + static_cast<int> (std::lround (params.stabilization * 2.0f)), 1, 4);
    trackerSettings.toleranceCents  = 35.0f;
    trackerSettings.releaseHops     = hops (releaseSeconds);
    trackerSettings.legatoHops      = hops (legatoSeconds);
    trackerSettings.adjacentHops    = hops (adjacentSeconds);
    trackerSettings.adjacentThresholdCents = adjacentThresholdCents;

    // Retrigger and off change notes as soon as the voice settles on another
    // one; only bend mode holds the note for as far as the bend reaches.
    trackerSettings.legatoThresholdCents = params.legatoMode == LegatoMode::bend && params.bendRangeSemitones > 0
                                         ? std::max (legatoThresholdCents, 100.0f * static_cast<float> (params.bendRangeSemitones))
                                         : legatoThresholdCents;
    trackerSettings.minConfidence   = minConfidence;
    trackerSettings.reattackDipDb   = reattackDipDb;
    trackerSettings.reattackRiseDb  = reattackRiseDb;
    trackerSettings.levelDecayDbPerHop = static_cast<float> (levelDecayDbPerSecond * hopSeconds);
    trackerSettings.reattackHops    = hops (reattackSeconds);

    // Stable trades note-on latency for fewer wrong starts; the §7 latency
    // targets do not apply to it.
    if (params.latencyMode == LatencyMode::stable)
    {
        trackerSettings.doubtfulConfidence = stableStartConfidence;
        trackerSettings.doubtfulHops       = hops (stableStartSeconds);
    }
    trackerSettings.gateThresholdDb = params.gateThresholdDb;
    trackerSettings.velocityMode    = params.velocityMode;
    trackerSettings.fixedVelocity   = params.fixedVelocity;
    trackerSettings.legatoMode      = params.legatoMode;
    trackerSettings.fastOnsetPath   = params.sensitivity > 0.75f;
    noteTracker.setSettings (trackerSettings);

    ScaleMapper::Settings mapperSettings;
    mapperSettings.noteMode           = params.noteMode;
    mapperSettings.chordType          = params.chordType;
    mapperSettings.scaleRoot          = params.scaleRoot;
    mapperSettings.scaleType          = params.scaleType;
    mapperSettings.octaveShift        = params.octaveShift;
    mapperSettings.transpose          = params.transpose;
    mapperSettings.midiChannel        = params.midiChannel;
    mapperSettings.bendRangeSemitones = params.bendRangeSemitones;
    mapperSettings.bendDeadZoneCents  = params.bendDeadZoneCents;
    mapperSettings.bendAnchor         = params.bendAnchor;
    scaleMapper.setSettings (mapperSettings);
}

void Engine::process (const float* mono, int numSamples, int64_t startSample, MidiEventSink& sink) noexcept
{
    if (mono == nullptr || numSamples <= 0)
        return;

    flushSample = startSample;

    for (int i = 0; i < pendingCount; ++i)
    {
        auto event = pendingEvents[static_cast<std::size_t> (i)];
        event.sampleIndex = startSample;
        sink.handle (event);
    }

    pendingCount = 0;

    if (flushRequested.exchange (false, std::memory_order_acq_rel))
        flush (sink);

    if (params.bypass)
    {
        flush (sink);
        publish();
        return;
    }

    auto offset = 0;

    while (offset < numSamples)
    {
        const auto count = std::min (numSamples - offset, maxBlockSize);
        processChunk (mono + offset, count, startSample + offset, sink);
        offset += count;
    }

    flushSample = startSample + numSamples;
}

void Engine::processChunk (const float* mono, int numSamples, int64_t startSample, MidiEventSink& sink) noexcept
{
    std::copy (mono, mono + numSamples, scratch.begin());

    conditioner.process (scratch.data(), numSamples, params);

    const auto gateOpen = conditioner.isGateOpen();

    if (gateOpen && ! previousGateOpen)
    {
        gateOpenedSample  = startSample;
        awaitingFirstNote = true;
    }

    previousGateOpen = gateOpen;

    const auto produced = estimator.process (scratch.data(), numSamples, startSample,
                                             estimates.data(), static_cast<int> (estimates.size()));

    for (int i = 0; i < produced; ++i)
    {
        const auto& estimate = estimates[static_cast<std::size_t> (i)];

        HopFrame frame;
        frame.sampleIndex = estimate.sampleIndex;
        frame.f0Hz        = estimate.f0Hz;
        frame.confidence  = estimate.confidence;
        frame.rmsDb       = estimate.rmsDb;
        frame.levelDb     = conditioner.getLevelDb();
        frame.gateOpen    = gateOpen;

        onsetDetector.process (frame);

        lastF0         = frame.f0Hz;
        lastConfidence = frame.confidence;

        const auto trackerCount = noteTracker.process (frame, trackerEvents.data(),
                                                       static_cast<int> (trackerEvents.size()));

        for (int e = 0; e < trackerCount; ++e)
        {
            const auto& trackerEvent = trackerEvents[static_cast<std::size_t> (e)];

            // Only the first note after the gate opens measures latency; a
            // later attack in the same phrase did not start at the gate.
            if (trackerEvent.type == TrackerEvent::Type::noteOn && awaitingFirstNote)
            {
                lastNoteOnLatency = trackerEvent.sampleIndex - gateOpenedSample;
                hasNoteOnLatency  = true;
                awaitingFirstNote = false;
            }

            const auto midiCount = scaleMapper.process (trackerEvent, midiEvents.data(),
                                                        static_cast<int> (midiEvents.size()));

            for (int m = 0; m < midiCount; ++m)
                sink.handle (midiEvents[static_cast<std::size_t> (m)]);
        }
    }

    publish();
}

void Engine::flush (MidiEventSink& sink) noexcept
{
    const auto send = [this, &sink] (int count)
    {
        for (int m = 0; m < count; ++m)
        {
            auto event = midiEvents[static_cast<std::size_t> (m)];
            event.sampleIndex = flushSample;
            sink.handle (event);
        }
    };

    const auto trackerCount = noteTracker.flush (trackerEvents.data(),
                                                 static_cast<int> (trackerEvents.size()));

    for (int e = 0; e < trackerCount; ++e)
        send (scaleMapper.process (trackerEvents[static_cast<std::size_t> (e)],
                                   midiEvents.data(), static_cast<int> (midiEvents.size())));

    send (scaleMapper.flush (midiEvents.data(), static_cast<int> (midiEvents.size())));

    previousGateOpen = false;
    hasNoteOnLatency  = false;
}

bool Engine::readTelemetry (Telemetry& out) noexcept
{
    return telemetry.read (out);
}

void Engine::publish() noexcept
{
    Telemetry snapshot;

    snapshot.f0Hz       = lastF0;
    snapshot.confidence = lastConfidence;
    snapshot.rmsDb      = conditioner.getRmsDb();
    snapshot.peakDb     = conditioner.getPeakDb();
    snapshot.gateOpen   = conditioner.isGateOpen();

    const auto heldCount = scaleMapper.getHeldNoteCount();
    const auto* held     = scaleMapper.getHeldNotes();

    snapshot.heldNoteCount = heldCount;

    for (int i = 0; i < heldCount && i < 4; ++i)
        snapshot.heldNotes[i] = held[i];

    snapshot.bendSemitones = scaleMapper.getCurrentBendSemitones();
    snapshot.latencyMs = hasNoteOnLatency
                       ? 1000.0f * static_cast<float> (lastNoteOnLatency) / static_cast<float> (sampleRate)
                       : 0.0f;
    snapshot.state = noteTracker.getState();

    telemetry.write (snapshot);
}

} // namespace dubli
