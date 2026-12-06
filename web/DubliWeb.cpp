// SPDX-License-Identifier: AGPL-3.0-only
//
// The browser shell's view of the engine: a flat C API over the same classes
// the plugin and the standalone app use, compiled to WebAssembly. One instance
// runs in the AudioWorklet (process, telemetry, recording); another runs on the
// page for the parameter table, the built-in presets and the scale tables, so
// none of them is copied into TypeScript.
//
// dubli_process() mirrors DubliProcessor::processBlock line for line: read the
// parameters, mono-sum, run the engine, apply the dry pass-through gain, feed
// the monitor synth from this block's MIDI and render it on top.

#include "dubli/AdaptiveYinEstimator.h"
#include "dubli/Engine.h"
#include "dubli/MonitorSynth.h"
#include "dubli/ParameterDescriptors.h"
#include "dubli/PresetStore.h"
#include "dubli/Recorder.h"
#include "dubli/ScaleTables.h"
#include "dubli/Telemetry.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#define DUBLI_EXPORT extern "C" __attribute__ ((used, visibility ("default")))

using namespace dubli;

namespace
{
constexpr int maxChannels = 2;
constexpr int maxEvents   = 256;   ///< per block; a block of 128 samples holds a handful

/** Collects the block's MIDI with offsets clamped into the block, exactly as
    the plugin's HostSink does, so the page can timestamp each event. */
class BlockSink : public MidiEventSink
{
public:
    void begin (int64_t startSample, int numSamples) noexcept
    {
        blockStart  = startSample;
        blockLength = numSamples;
        count       = 0;
    }

    void handle (const MidiEvent& event) override
    {
        if (count >= maxEvents || blockLength <= 0)
            return;

        const auto offset = std::clamp<int64_t> (event.sampleIndex - blockStart, 0, blockLength - 1);

        auto* slot = events + count * 4;
        slot[0] = static_cast<int32_t> (offset);
        slot[1] = event.status;
        slot[2] = event.data1;
        slot[3] = event.data2;
        ++count;

        // The standalone records the event at the position it was sent at.
        if (recorder != nullptr)
            recorder->record ({ blockStart + offset, event.status, event.data1, event.data2 });
    }

    int32_t   events[maxEvents * 4] {};
    int       count = 0;
    Recorder* recorder = nullptr;

private:
    int64_t blockStart  = 0;
    int     blockLength = 0;
};

struct Shell
{
    AdaptiveYinEstimator estimator;
    Engine       engine { estimator };
    MonitorSynth monitorSynth;
    Recorder     recorder;
    BlockSink    sink;

    float params[numParameters] {};

    std::vector<float> channels[maxChannels];
    std::vector<float> mono;

    double  sampleRate = 48000.0;
    int     maxBlock   = 128;
    int64_t samplesProcessed = 0;

    float telemetry[13] {};
    std::vector<std::uint8_t> take;
    std::string text;
};

Shell* shell = nullptr;

float value (int index) noexcept { return shell->params[index]; }
int whole (int index) noexcept   { return static_cast<int> (std::lround (value (index))); }

/** DubliProcessor::readParams, reading the page's values instead of the APVTS. */
EngineParams readParams() noexcept
{
    EngineParams p;

    p.bypass             = value (paramBypass) > 0.5f;
    p.inputGainDb        = value (paramInputGainDb);
    p.hpfHz              = value (paramHpfHz);
    p.gateThresholdDb    = value (paramGateThresholdDb);
    p.sensitivity        = value (paramSensitivity);
    p.stabilization      = value (paramStabilization);
    p.latencyMode        = static_cast<LatencyMode> (whole (paramLatencyMode));
    p.pitchRangeLowHz    = value (paramPitchRangeLowHz);
    p.pitchRangeHighHz   = value (paramPitchRangeHighHz);
    p.noteMode           = static_cast<NoteMode> (whole (paramNoteMode));
    p.chordType          = static_cast<ChordType> (whole (paramChordType));
    p.legatoMode         = static_cast<LegatoMode> (whole (paramLegatoMode));
    p.bendRangeSemitones = whole (paramBendRangeSemitones);
    p.bendDeadZoneCents  = value (paramBendDeadZoneCents);
    p.bendAnchor         = value (paramBendAnchor) > 0.5f;
    p.velocityMode       = static_cast<VelocityMode> (whole (paramVelocityMode));
    p.fixedVelocity      = whole (paramFixedVelocity);
    p.scaleRoot          = whole (paramScaleRoot);
    p.scaleType          = static_cast<ScaleType> (whole (paramScaleType));
    p.octaveShift        = whole (paramOctaveShift);
    p.transpose          = whole (paramTranspose);
    p.midiChannel        = whole (paramMidiChannel);

    return p;
}

void appendJsonString (std::string& out, const char* text)
{
    out += '"';

    for (const auto* c = text; *c != 0; ++c)
    {
        if (*c == '"' || *c == '\\')
            out += '\\';

        out += *c;
    }

    out += '"';
}

void appendNumber (std::string& out, float number)
{
    char buffer[32];
    std::snprintf (buffer, sizeof (buffer), "%.9g", static_cast<double> (number));
    out += buffer;
}
} // namespace

DUBLI_EXPORT void dubli_create()
{
    if (shell != nullptr)
        return;

    shell = new Shell();

    const auto* descriptors = getParameterDescriptors();

    for (int i = 0; i < numParameters; ++i)
        shell->params[i] = descriptors[i].defaultValue;
}

DUBLI_EXPORT float* dubli_params() { return shell->params; }

DUBLI_EXPORT float* dubli_channel (int channel) { return shell->channels[channel].data(); }

DUBLI_EXPORT int32_t* dubli_events() { return shell->sink.events; }

DUBLI_EXPORT float* dubli_telemetry_buffer() { return shell->telemetry; }

/** DubliProcessor::prepareToPlay. */
DUBLI_EXPORT void dubli_prepare (double sampleRate, int maxBlock)
{
    shell->sampleRate = sampleRate;
    shell->maxBlock   = maxBlock;

    shell->engine.prepare (sampleRate, maxBlock);
    shell->monitorSynth.prepare (sampleRate, maxBlock);

    for (auto& channel : shell->channels)
        channel.assign (static_cast<std::size_t> (maxBlock), 0.0f);

    shell->mono.assign (static_cast<std::size_t> (maxBlock), 0.0f);
    shell->samplesProcessed = 0;
}

/** DubliProcessor::processBlock over the samples already written into the
    channel buffers. Returns the number of MIDI events in dubli_events(). */
DUBLI_EXPORT int dubli_process (int numChannels, int numSamples)
{
    auto& s = *shell;
    numChannels = std::clamp (numChannels, 1, maxChannels);
    numSamples  = std::clamp (numSamples, 0, s.maxBlock);

    s.engine.setParams (readParams());

    std::fill (s.mono.begin(), s.mono.begin() + numSamples, 0.0f);

    for (int ch = 0; ch < numChannels; ++ch)
        for (int i = 0; i < numSamples; ++i)
            s.mono[static_cast<std::size_t> (i)] += s.channels[ch][static_cast<std::size_t> (i)] / static_cast<float> (numChannels);

    s.sink.recorder = s.recorder.isRecording() ? &s.recorder : nullptr;
    s.sink.begin (s.samplesProcessed, numSamples);
    s.engine.process (s.mono.data(), numSamples, s.samplesProcessed, s.sink);
    s.samplesProcessed += numSamples;

    const auto passThroughGain = value (paramInputPassThrough) > 0.5f
                               ? std::pow (10.0f, value (paramInputPassThroughLevelDb) / 20.0f)
                               : 0.0f;

    for (int ch = 0; ch < numChannels; ++ch)
        for (int i = 0; i < numSamples; ++i)
            s.channels[ch][static_cast<std::size_t> (i)] *= passThroughGain;

    const auto synthEnabled = value (paramMonitorSynth) > 0.5f;
    s.monitorSynth.setEnabled (synthEnabled);
    s.monitorSynth.setLevelDb (value (paramMonitorSynthLevelDb));

    if (synthEnabled)
    {
        for (int e = 0; e < s.sink.count; ++e)
        {
            const auto* event = s.sink.events + e * 4;
            const auto type = event[1] & 0xf0;

            if (type == 0x90 && event[3] > 0)
                s.monitorSynth.noteOn (event[2], event[3]);
            else if (type == 0x80 || type == 0x90)
                s.monitorSynth.noteOff (event[2]);
        }

        s.monitorSynth.render (s.channels[0].data(),
                               numChannels > 1 ? s.channels[1].data() : nullptr,
                               numSamples);
    }
    else
    {
        // Switched off, it hears no note-offs, so nothing may sound when it returns.
        s.monitorSynth.reset();
    }

    if (s.recorder.isRecording())
        s.recorder.drain();

    return s.sink.count;
}

/** Ends every sounding note now, stamped at the current position. For when the
    audio stops and no further block will run. Returns the event count. */
DUBLI_EXPORT int dubli_flush()
{
    auto& s = *shell;
    s.sink.recorder = s.recorder.isRecording() ? &s.recorder : nullptr;
    s.sink.begin (s.samplesProcessed, 1);
    s.engine.flush (s.sink);
    s.monitorSynth.allNotesOff();

    if (s.recorder.isRecording())
        s.recorder.drain();

    return s.sink.count;
}

/** Ends every sounding note at the start of the next block, as a loaded preset does. */
DUBLI_EXPORT void dubli_request_flush() { shell->engine.requestFlush(); }

/** Fills dubli_telemetry_buffer(); returns 0 when nothing new was published. */
DUBLI_EXPORT int dubli_read_telemetry()
{
    Telemetry t;

    if (! shell->engine.readTelemetry (t))
        return 0;

    auto* out = shell->telemetry;
    out[0] = t.f0Hz;
    out[1] = t.confidence;
    out[2] = t.rmsDb;
    out[3] = t.peakDb;
    out[4] = t.gateOpen ? 1.0f : 0.0f;
    out[5] = t.bendSemitones;
    out[6] = t.latencyMs;
    out[7] = static_cast<float> (t.state);
    out[8] = static_cast<float> (std::min (t.heldNoteCount, 4));

    for (int i = 0; i < 4; ++i)
        out[9 + i] = static_cast<float> (t.heldNotes[i]);

    return 1;
}

DUBLI_EXPORT void dubli_record_start() { shell->recorder.start (shell->sampleRate); }

/** Stops the take and builds the MIDI file. Returns its size in bytes; the
    bytes are at dubli_record_data(). */
DUBLI_EXPORT int dubli_record_stop()
{
    shell->recorder.stop();
    shell->recorder.drain();
    shell->take = shell->recorder.getEventCount() > 0 ? shell->recorder.build() : std::vector<std::uint8_t> {};
    return static_cast<int> (shell->take.size());
}

DUBLI_EXPORT const std::uint8_t* dubli_record_data() { return shell->take.data(); }

DUBLI_EXPORT int dubli_record_dropped() { return shell->recorder.getDroppedCount(); }

/** The parameter table as JSON: [{id, name, kind, min, max, default, step, choices}]. */
DUBLI_EXPORT const char* dubli_parameters_json()
{
    auto& out = shell->text;
    out = "[";

    const auto* descriptors = getParameterDescriptors();

    for (int i = 0; i < getParameterCount(); ++i)
    {
        const auto& d = descriptors[i];

        if (i > 0)
            out += ',';

        out += "{\"id\":";
        appendJsonString (out, d.id);
        out += ",\"name\":";
        appendJsonString (out, d.name);
        out += ",\"kind\":";
        appendJsonString (out, d.kind == ParameterKind::floatRange ? "slider"
                             : d.kind == ParameterKind::boolean   ? "toggle"
                                                                  : "combo");
        out += ",\"min\":";
        appendNumber (out, d.minValue);
        out += ",\"max\":";
        appendNumber (out, d.maxValue);
        out += ",\"default\":";
        appendNumber (out, d.defaultValue);
        out += ",\"step\":";
        appendNumber (out, d.step);
        out += ",\"choices\":[";

        for (int c = 0; c < d.numChoices; ++c)
        {
            if (c > 0)
                out += ',';

            appendJsonString (out, d.choices[c]);
        }

        out += "]}";
    }

    out += ']';
    return out.c_str();
}

/** The built-in presets as JSON: [{name, values: {id: value}}]. */
DUBLI_EXPORT const char* dubli_presets_json()
{
    auto& out = shell->text;
    out = "[";

    bool firstPreset = true;

    for (const auto& preset : builtinPresets())
    {
        if (! firstPreset)
            out += ',';

        firstPreset = false;

        out += "{\"name\":";
        appendJsonString (out, preset.name);
        out += ",\"values\":{";

        bool firstValue = true;

        for (const auto& [id, number] : preset.values)
        {
            if (! firstValue)
                out += ',';

            firstValue = false;
            appendJsonString (out, id.c_str());
            out += ':';
            appendNumber (out, number);
        }

        out += "}}";
    }

    out += ']';
    return out.c_str();
}

/** Writes the scale's pitch classes into dubli_telemetry_buffer() as whole
    numbers and returns how many there are. Page instance only. */
DUBLI_EXPORT int dubli_scale_pitch_classes (int type, int root)
{
    int classes[12] = {};
    const auto count = scalePitchClasses (static_cast<ScaleType> (type), root, classes, 12);

    for (int i = 0; i < count; ++i)
        shell->telemetry[i] = static_cast<float> (classes[i]);

    return count;
}
