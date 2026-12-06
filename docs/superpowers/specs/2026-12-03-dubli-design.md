# Dubli — design spec (v1)

- **Date:** 2026-12-03
- **Status:** draft for review
- **Scope:** sub-projects A + B — detection engine, plugin, standalone app, UI.
- **Out of scope here:** AI/ML work (sub-project C) and commerce/distribution (sub-project D). Both get their own specs.
- **Working title:** Dubli (the mockup says "WarpNote" — see open questions).

---

## 1. Goal

Turn a monophonic audio signal — voice, guitar, bass, wind instrument — into MIDI notes in real time, through an audio interface such as a Focusrite Scarlett 2i2, at a quality that makes it a credible open-source alternative to Vochlea Dubler 2.

The long-term differentiator, from the brief: **local processing, personalisable AI, low latency, modern UI.** v1 delivers local processing, low latency and the modern UI. Personalisable AI is sub-project C and plugs into a slot this spec defines.

### Success criteria for v1

1. A user with a Scarlett 2i2 can install the standalone app, pick the device and input channel, sing, and hear/see notes with no configuration beyond gain.
2. The same engine runs as a VST3/AU plugin on an audio track and feeds a synth through the host's MIDI routing.
3. Note-on latency is measured, displayed, and meets the targets in §7.
4. The engine is covered by tests that run without a DAW, and CI is green on macOS and Windows.
5. The UI matches the supplied mockup closely enough that the mockup can serve as the design reference.

---

## 2. Scope

### In v1

| Area | Content |
|---|---|
| Input | Device + input channel selection, gain, high-pass, noise gate, level meter, latency readout (standalone) |
| Pitch | Adaptive multi-window YIN/MPM estimator, continuous f0 + confidence |
| Notes | Onset detection, note on/off, velocity from level, pitch bend from deviation, legato/retrigger modes |
| Mapping | Scale lock (root + scale), octave, transpose, chord generation from a single pitch |
| Output | VST3 + AU MIDI bus (plugin); direct MIDI port (standalone); MIDI channel |
| Monitoring | Dry pass-through, built-in audition synth, levels |
| Presets | A few built-ins plus user save/load |
| Recording | Session capture to a Standard MIDI File (standalone only — see §4) |
| UI | The supplied mockup: pitch wheel, keyboard, panels, transport, status |
| Build | macOS (arm64 + x64) and Windows x64; VST3, AU, standalone; CI |

### Deliberately out of v1

| Item | Why | Where |
|---|---|---|
| Beatbox / drum detection, personal training | Needs data collection and an ML pipeline; the headline "personalised" feature | C |
| Neural pitch (PESTO, SwiftF0, RMVPE) via ONNX | Research + licence audit before shipping weights | C |
| Polyphonic detection from audio | Not planned; chords are *generated* from one detected pitch, not detected | — |
| CLAP | JUCE 9.0.6 ships no CLAP export (see §3) | later, or with the community wrapper |
| Website, Stripe checkout, licence keys, auto-update | Separate product surface | D |
| Code signing / notarization | Needs paid accounts; blocks nothing functionally | D |
| Pitch-history / spectrogram view, breath-to-CC, MPE, AAX, LV2, iOS | Not required for the core loop | later |

---

## 3. Decisions and rationale

| Decision | Choice | Why |
|---|---|---|
| Framework | **JUCE 9.0.6** | Best control of the standalone's device/channel/buffer/MIDI-port surface, which is this product's front door; largest ecosystem; Warf-shaped recipe to borrow patterns from |
| Licence | **AGPL-3.0** | Forced by JUCE: its modules are dual-licensed AGPLv3 / commercial. Not a free choice once JUCE is picked |
| UI | **Web UI in a JUCE WebView** (TypeScript + Vite + React, Canvas for wheel/keyboard) | The mockup is HTML/CSS-shaped; far less code than hand-drawn glows; same UI can later run in a browser |
| Engine | **Framework-free C++20 library** | Testable without a DAW; reusable by a future WASM/web build; no licence entanglement beyond the project licence |
| Pitch (v1) | **Adaptive multi-window YIN (CMNDF, FFT-accelerated)** | Proven, cheap, good for real-time voice; neural models deferred to C |
| Model slot | `PitchEstimator` interface + scripted test double | Makes the "drop in a model later" promise real and tested, not a comment |
| Windows audio | **WASAPI by default, ASIO behind a build flag** | ASIO SDK is not committed to the repo; lowest legal friction for v1 |
| Windows MIDI (standalone) | Direct port; virtual ports need a third-party driver (loopMIDI) | Windows ships no built-in virtual MIDI port; the plugin is the primary DAW path there |
| macOS MIDI (standalone) | Own virtual port (verified) plus existing ports | `MidiOutput::createNewDevice()` works, so users never have to enable the IAC Driver |
| Recording | Standalone only | A plugin should not write files; the DAW records the plugin's MIDI |
| Repo | JUCE fetched by CMake `FetchContent`, pinned to 9.0.6; not vendored | Keeps the repo to our own code |

### Findings that shaped these decisions

1. **JUCE is AGPLv3, not GPLv3.** Its modules are dual-licensed AGPLv3 / commercial, and JUCE 9.0.6 (19 Nov 2026) is current while JUCE 8 now receives security patches only. Choosing JUCE therefore means the project is AGPL-3.0. iPlug2 (zlib) would keep GPLv3 exactly, at the cost of a weaker standalone device surface and no native WebView parameter attachments. Decision made with the user: JUCE, accepting AGPLv3.
2. **JUCE 9.0.6 has no CLAP export.** `juce_audio_plugin_client` contains AAX, AU, LV2, Standalone, Unity and VST3; CLAP is tied to the AudioProcessor v2 work JUCE describes as in progress. CLAP on JUCE today means the community `clap-juce-extensions` wrapper (verify JUCE 9 compatibility before relying on it).
3. **The ASIO SDK is dual-licensed: proprietary or GPLv3.** Low-latency ASIO is therefore reachable for a copyleft project, subject to the SDK's terms and usage guidelines, which must be read before shipping. v1 defaults to WASAPI.
4. **Warf's lessons carry over as requirements:** stay an Fx-category effect with a declared VST3 MIDI output bus (recategorising as an Instrument broke routing); never let a MIDI output device be silently reopened (that caused a phantom piano from the Microsoft GS Wavetable Synth); release every sounding note on stop/bypass/device change.

### Sources

- Warf repo and README (MIT, JUCE 8.0.15, YIN + NoteTracker, ~46 ms window / 23 ms hop, Windows only): <https://github.com/dferreiramarques/warf>
- JUCE licence (AGPLv3 / commercial): <https://github.com/juce-framework/JUCE/blob/master/LICENSE.md>
- JUCE releases (9.0.6 current; 8.0.17-security): <https://github.com/juce-framework/JUCE/releases>
- JUCE breaking changes for 9.x: <https://github.com/juce-framework/JUCE/blob/9.0.6/BREAKING_CHANGES.md>
- JUCE roadmap (CLAP in JUCE 9 / AudioProcessor v2): <https://juce.com/blog/juce-roadmap-update-q3-2025/>
- JUCE 8 WebView UI overview: <https://juce.com/blog/juce-8-feature-overview-webview-uis/>
- clap-juce-extensions: <https://github.com/free-audio/clap-juce-extensions>
- Steinberg ASIO SDK, GPLv3 variant: <https://www.steinberg.net/developers/asiosdk-open/>
- iPlug2 formats and WebView (comparison only): <https://github.com/iPlug2/iPlug2/blob/master/Documentation/cmake.md>

---

## 4. Product surfaces

### 4.1 Plugin (VST3 + AU)

- Category: **audio effect** (Fx), with a **MIDI output bus** and `producesMidi() == true`.
- Buses: audio in (mono or stereo, both accepted), audio out (stereo, dry pass-through), MIDI out.
- The input is mono-summed for analysis (channel selection is a standalone concept; the plugin analyses the track input).
- Audio passes through unmodified, so the host records and monitors the performance.
- Parameters are host-automatable and use stable IDs (§8).
- Verified in at least Ableton Live, Logic Pro and Studio One before v0.1.0. If a host cannot route MIDI from an AU effect, the documented fallback is the standalone app plus a virtual MIDI port.

### 4.2 Standalone app

- Own shell, not JUCE's stock standalone wrapper, so device pickers live in the main UI as in the mockup.
- Audio: input device, input channel chosen from the device's **real** input channels with their real names, output device, sample rate, buffer size; reports the real buffer size and device latency. Verified on a 4th-gen Scarlett 2i2: it exposes four inputs named *Input 1, Input 2, Loopback 1, Loopback 2*. The picker shows those names, and the loopback inputs are visibly labelled so nobody records their own output. Default to the first non-loopback input.
- MIDI: enumerated output ports, explicit "None", persisted by device **identifier**, plus a connection-status indicator and a device-disconnection listener. On macOS the app also creates **its own virtual MIDI port** with `juce::MidiOutput::createNewDevice()` (verified working in the M0 spike), so users never have to enable the IAC Driver — a DAW simply sees it as an input source. Windows has no equivalent: there the plugin is the DAW path, and direct output targets hardware or a third-party virtual port such as loopMIDI.
- Extras the plugin does not have: recording to `.mid`, device pickers.
- UI sections that do not apply in the plugin are hidden or shown as "set by the DAW" rather than silently absent.

---

## 5. Architecture

```
┌──────────────┐   audio block   ┌──────────────────────────────────────────┐
│ audio input  │ ──────────────► │                Engine                    │
│ (host or     │                 │  conditioner → pitch → onset → tracker  │
│  device)     │                 │  → mapper → events                      │
└──────────────┘                 └───────┬──────────────────────┬─────────┘
                                         │ events               │ telemetry
                        ┌────────────────┴───────┐       ┌──────▼─────────┐
                        │ MidiEventSink          │       │ lock-free      │
                        │  • host MIDI bus       │       │ snapshot       │
                        │  • device port (queue) │       └──────┬─────────┘
                        │  • recorder (.mid)     │              │ 30–60 Hz
                        │  • test sink           │       ┌──────▼─────────┐
                        └────────────────────────┘       │ WebView UI     │
                                                         │ (view only)    │
                                                         └────────────────┘
```

### 5.1 Components

| Component | Responsibility | Depends on |
|---|---|---|
| `engine/` | All DSP and musical logic; no JUCE, no UI, no I/O | C++20 stdlib only |
| `plugin/` | JUCE `AudioProcessor` + editor host; maps parameters to the engine; writes MIDI to the host bus | `engine/`, JUCE |
| `app/` | Standalone shell: device management, MIDI port, recorder, audition synth, window | `engine/`, JUCE |
| `ui/` | Web UI; renders telemetry, sends parameter changes and commands | nothing (bridge contract) |
| `tests/` | Console test runner, fixtures, benchmark | `engine/` |

### 5.2 Threading and memory rules

- **Audio thread:** `Engine::process()` only. No allocation, no locks, no syscalls, no UI calls, no device I/O. All buffers are sized in `prepare()`.
- **Message thread:** UI, parameter changes, device management, preset I/O, file dialogs.
- **Telemetry:** the engine writes a snapshot into a lock-free triple buffer; a 30–60 Hz timer on the message thread pushes the latest snapshot to the webview. The audio thread never waits for the UI.
- **Standalone MIDI out:** events go into a preallocated lock-free SPSC queue; a dedicated thread drains it and calls the platform MIDI send. Device I/O never happens on the audio thread.
- **Recorder:** same pattern — a fixed-capacity lock-free event queue drained by the message thread into the MIDI file writer. On overflow, events are dropped and the UI shows a warning.
- **Lifecycle:** `prepare()` may only be called while processing is stopped. Stopping, bypassing, changing device, or loading a preset flushes every sounding note first.

---

## 6. Engine design

`Engine::process(mono, numSamples, startSample)` runs the stages below. Each stage is a separate class with a narrow interface so it can be tested alone.

### 6.1 Input conditioning

- **Gain:** linear gain from `inputGainDb`.
- **High-pass:** 2nd-order Butterworth, cutoff `hpfHz` (default 70 Hz for voice; lower for bass or guitar). IIR, so no added latency.
- **Gate:** RMS envelope follower, threshold `gateThresholdDb`, 3 dB of hysteresis (it closes 3 dB below the level at which it opens). Attack and release are both 10 ms: an asymmetric fast-attack/slow-release envelope rides about 2 dB above true RMS on tonal signals, which would make the threshold disagree with the meter the user is reading. Produces `gateOpen` and a level in dBFS that matches the meter.
- **Meter:** peak and RMS with ballistics for the UI.
- The gate affects note tracking only; it never mutes the audio pass-through.

### 6.2 Pitch estimation

`PitchEstimator` interface:

```cpp
struct PitchEstimate {
    float    f0Hz;        // 0 when no pitch
    float    confidence;  // 0..1
    float    rmsDb;
    int64_t  sampleIndex; // sample position of the estimate
};

class PitchEstimator {
public:
    virtual ~PitchEstimator() = default;
    virtual void prepare (double sampleRate, int maxBlockSize) = 0;
    // Writes at most maxOut estimates into the caller's preallocated buffer and
    // returns how many were written. Must not allocate.
    virtual int  process (const float* mono, int numSamples, int64_t startSample,
                          PitchEstimate* out, int maxOut) = 0;
    virtual int  latencySamples() const = 0;
    virtual const char* name() const = 0;
};
```

**v1 implementation — adaptive multi-window YIN:**

- Difference function `d(τ) = Σ (x[j] − x[j+τ])²`, normalised to the cumulative mean `d'(τ) = d(τ) / ((1/τ) Σ d(j))`, computed with FFT-based correlation over a frame of twice the window length.
- Lag range restricted to `[τmin, τmax]` from the configured pitch range, so cost does not scale with the full window.
- Pick the first local minimum of `d'(τ)` below an absolute threshold (0.10–0.15), then parabolic interpolation for sub-sample precision; `f0 = sampleRate / τ`.
- Confidence = `1 − d'(τ*)`, clamped to 0..1.
- **Octave guard:** a continuity prior — if the new estimate is within 3% of 2× or 0.5× the previous estimate and confidence is marginal, keep the candidate closer to the previous pitch, with hysteresis.

**Window selection** (windows are defined in milliseconds and converted at `prepare()`):

| Window @48 kHz | Duration | Reliable from (`periodsPerWindow` = 2.5) |
|---|---|---|
| 256 samples | 5.3 ms | ~469 Hz |
| 512 samples | 10.7 ms | ~234 Hz |
| 1024 samples | 21.3 ms | ~117 Hz |
| 2048 samples | 42.7 ms | ~59 Hz |
| 4096 samples | 85.3 ms | ~29 Hz |

- Hop: 128 samples (2.7 ms) for every window, so the latency model in §7 holds. If the CPU benchmark (§11) fails, the two longest windows may run at a coarser hop **in Stable mode only**, where the §7 targets do not apply.
- **Warm-up guard:** a window stays silent until it has received a full frame of real audio. Otherwise it analyses start-up zeros mixed with the signal and reports a confident but wrong pitch.
- **Selection:** per hop, choose the **shortest** window that is above its reliable floor, passes the confidence threshold, *and* is confirmed by the next-longer window within 50 cents. A window too short to hold the fundamental reports a harmonic of it instead — with confidence near 1.0, which is why its own floor check cannot catch it; the longer window is what does. If no pair agrees, use the longest eligible window.
- **Fallback:** if no window qualifies, report the best-confidence estimate with its confidence clamped **below** the tracker's minimum. The pitch may inform the UI, but it must never start a note. This was a real bug found in M1: passing the raw confidence through started a spurious note at every low onset.
- The 256-sample window is used only for high pitches and is gated on high confidence, since two periods is the theoretical minimum and is less robust.
- The 4096-sample window is enabled only when `pitchRangeLowHz` < 59 Hz, so vocal users never pay its latency. Bass tracking is inherently high-latency and the UI says so.
- `latencyMode` (Low / Balanced / Stable) was meant to set `periodsPerWindow` to 2.0 / 2.5 / 3.5, trading latency against robustness; that is not built. Stable instead makes doubtful note starts wait (§6.4). This is the mockup's green "Low Latency" pill; the mockup's state corresponds to `latencyMode = Low`.

**Model slot:** `ScriptedEstimator` returns a canned estimate sequence and is used in tests to prove the engine is estimator-agnostic. The ONNX backend is sub-project C and will implement the same interface.

### 6.3 Onset detection

- **Energy rise:** short-term RMS (5 ms) against a much slower envelope (**200 ms**); an onset fires when the rise exceeds 6 dB and at least a 40 ms minimum inter-onset interval has passed. The slow envelope must be far slower than the fast one: at 50 ms a 10 dB level step peaks at only 5.6 dB of rise, because both envelopes converge at similar rates, so it never reaches the threshold. Measured in the engine tests; 200 ms makes the same step register at 6.3 dB.
- **Pitch step:** an f0 change of more than 80 cents within 20 ms while the gate is open marks a legato transition candidate; the note tracker decides between retrigger and bend.
- Output: `onsetStrength` (0..1) and an `onset` flag per hop.
- These are starting values, tuned against real recordings in M1. The §7 latency targets are the contract; the detection thresholds are not.

### 6.4 Note tracking

State machine:

```
Idle ──gate open + confident pitch──► Pending ──N stable hops──► Sounding
  ▲                                      │                        │
  │                                      └──gate closed──────────►│
  └──────────note-off sent───────────────◄──Releasing◄──gate closed / confidence lost
                                            └─pitch returns within grace─► Sounding
```

- The tracker works in **continuous pitch space** (e.g. 60.37 semitones), not in snapped notes, so the mapper can decide the output note and the bend stays correct under scale lock.
- **Pending → Sounding** after `stabilizationHops` consecutive hops within 35 cents either side of the run; the note is named from the run's mean pitch, not its last hop. Default 2 hops, which is what the §7 latency model assumes. A strong onset takes a fast path when `sensitivity` is high.
- **Legato:** the note follows the voice only once it has *settled*: a run of hops whose spread stays within 25 cents, sitting more than 60 cents from the held note (past the boundary to the next semitone), held for 11 ms, or 70 cents and 16 ms for a move of one semitone. A glide faster than about 2 cents per ms passing through, or vibrato around the note, never settles; vibrato whose swing reaches more than 70 cents from the note does change it at the peaks. A note named while the voice was still scooping in is corrected the same way. The threshold no longer depends on the bend range. Then the three modes differ: **Retrigger** sends one `noteChange`, which the scale mapper turns into note-off plus note-on, or into a bend when the scale lock maps both pitches onto the held note; **Bend** keeps the note and lets pitch bend carry the move, up to the bend range; **Off** ends the note and lets the new pitch start a fresh note through the normal debounce.
- **Re-articulation:** the same note sung again ("da-da") re-attacks when the 10 ms input level drops 10 dB below the note's remembered peak (which decays at 6 dB/s) and rises 6 dB from the bottom of that dip within 100 ms. A slower swell is phrasing, not an attack. The new note starts through Pending, so a new syllable on a new pitch is one note.
- **Release:** 16 ms below gate or confidence end the note; a shorter dropout returns to Sounding without a new note-on when the pitch comes back within 60 cents of the held note.
- **Stable latency mode:** a start whose confidence dipped below 0.9 waits 21 ms longer. This is the only effect of `latencyMode` in the engine today; the §7 targets do not apply to it. The factory presets that pick Stable start notes that much later.
- Timings and thresholds were tuned on real solo singing with `tests/bench/dubli_accuracy` (see [measurements](../../measurements.md)).
- **Velocity:** `1 + 126 · clamp((rmsDb − gateThresholdDb) / (−6 − gateThresholdDb), 0, 1)`, rounded, using the RMS at note-on — or `fixedVelocity` when `velocityMode` is Fixed.
- **Pitch bend:** emitted at most once per hop while sounding, and only when the deviation exceeds `bendDeadZoneCents` and the quantised 14-bit value changes. One-pole smoothing with a 10 ms time constant, clamped to `bendRangeSemitones`.
- **Invariant:** every note-on is matched by a note-off — on release, on stop/bypass, on device change, on preset load. Tested explicitly.

### 6.5 Scale and chord mapping

- Transpose and octave shift, then scale snap to the nearest degree of `scaleRoot` + `scaleType`, with a 15-cent hysteresis band so a pitch sitting on a boundary does not flicker between two degrees.
- Chord mode builds a diatonic chord on the snapped degree: triad, seventh, power (root + fifth) or octave. Voice-leading picks the inversion whose notes lie closest to MIDI 60 (C4), so chords stay in one register instead of jumping inversions. The centre is fixed in v1, not a parameter.
- Output: one or more MIDI notes plus a single bend value derived from the continuous pitch minus the emitted root note, clamped to the bend range.

### 6.6 Events and sinks

```cpp
struct MidiEvent { int64_t sampleIndex; uint8_t status, data1, data2; };
class MidiEventSink { virtual void handle (const MidiEvent&) = 0; };
```

Implementations: host MIDI bus (plugin), device queue (standalone), recorder, test sink.

---

## 7. Latency model and acceptance targets

Latency is bounded by pitch, not by a constant: the detector needs about 2.5 periods of the signal.

```
note-on latency ≈ window + (stabilizationHops × hop) + device buffer
```

At 48 kHz with a 64-sample device buffer, 128-sample hop and 2 stable hops:

| Pitch range | Window | Model latency | Acceptance target |
|---|---|---|---|
| f0 ≥ 469 Hz | 256 | ~12 ms | ≤ 15 ms |
| 234 Hz ≤ f0 < 469 Hz | 512 | ~17 ms | ≤ 20 ms |
| 117 Hz ≤ f0 < 234 Hz | 1024 | ~28 ms | ≤ 30 ms |
| 59 Hz ≤ f0 < 117 Hz | 2048 | ~49 ms | ≤ 52 ms |
| 29 Hz ≤ f0 < 59 Hz | 4096 | ~92 ms | ≤ 95 ms (bass only, see §6.2) |

- Targets are for **engine latency** (audio in → MIDI event out), measured in tests. In the plugin, the host's own input and output latency is added and is outside our control. In the standalone, the device's reported latency is added and shown.
- **Measured on the reference machine** (Scarlett 2i2 4th Gen, CoreAudio, 48 kHz, 64 samples — M0 spike): input latency 212 samples, output latency 92 samples, round trip 368 samples = 7.67 ms, with buffer sizes offered down to 16. The standalone therefore adds about 5.8 ms of device input latency and buffering to the engine figure: roughly **23 ms** end to end at f0 ≥ 234 Hz, **34 ms** for 117–234 Hz, **55 ms** for 59–117 Hz. The 25 ms ambition from the brief is met for mid and high voice, not for low voice.
- The UI displays the **measured** latency of the last note-on, never a hard-coded figure. The mockup's "1.3 ms" is the device buffer alone and must not be presented as the audio-to-MIDI latency.
- **Measured engine latency** (48 kHz, 64-sample blocks, M1 tests): 6.7 ms at 600 Hz, 9.3 ms at 300 Hz, 14.7 ms at 150 Hz, 20.0 ms at 80 Hz — comfortably inside the targets above, because YIN locks on before the window is entirely filled with the new note. Add the device input latency (212 samples, about 4.4 ms on the reference Scarlett) for the standalone's real figure.
- The plugin reports `getLatencySamples() == 0` because the audio path is not delayed; the analysis delay of generated MIDI is documented, not compensated.

---

## 8. Parameters

Host-automatable parameters use stable string IDs; new parameters are appended, never renamed or reordered (VST3/AU ID stability).

| ID | Range | Default | Notes |
|---|---|---|---|
| `bypass` | bool | off | Plugin standard |
| `inputGainDb` | −24 … +24 | 0 | |
| `hpfHz` | 20 … 400 | 70 | Lower for bass/guitar |
| `gateThresholdDb` | −70 … −10 | −45 | |
| `sensitivity` | 0 … 1 | 0.60 | Maps to confidence threshold, stabilization and onset sensitivity |
| `stabilization` | 0 … 1 | 0.72 | Debounce amount |
| `latencyMode` | Low / Balanced / Stable | Balanced | Stable: doubtful note starts wait 21 ms (§6.4) |
| `pitchRangeLowHz` | 29 … 200 | 65 (C2) | Drives window selection; below 59 Hz enables the 4096-sample window |
| `pitchRangeHighHz` | 500 … 2500 | 1500 | |
| `noteMode` | Monophonic / Chords | Monophonic | |
| `chordType` | Triad / 7th / Power / Octave | Triad | Used when `noteMode` = Chords |
| `legatoMode` | Retrigger / Bend / Off | Retrigger | |
| `bendRangeSemitones` | 0 … 12 | 2 | |
| `bendDeadZoneCents` | 0 … 50 | 8 | |
| `velocityMode` | From level / Fixed | From level | |
| `fixedVelocity` | 1 … 127 | 100 | |
| `scaleRoot` | C … B | C | |
| `scaleType` | Chromatic, major, minor, dorian, phrygian, lydian, mixolydian, locrian, harmonic minor, melodic minor, major pentatonic, minor pentatonic, blues | Minor | Chromatic = scale lock off |
| `octaveShift` | −3 … +3 | 0 | |
| `transpose` | −24 … +24 | 0 | |
| `midiChannel` | 1 … 16 | 1 | |
| `monitorSynth` | bool | off | Built-in audition synth |
| `monitorSynthLevelDb` | −60 … 0 | −12 | |
| `inputPassThrough` | bool | on | Dry monitoring |
| `inputPassThroughLevelDb` | −60 … 0 | −6 | |
| `bendAnchor` | bool | off | Bend from where each note settled instead of from the semitone grid; the dead zone is then the stickiness. Added after v1, so it sits last to keep the other indices |

**Standalone-only state** (persisted in app settings, not host parameters): input device, input channel, output device, sample rate, buffer size, MIDI output device, preset selection, window size.

**Presets** store parameter values plus detection settings. Built-ins: *Vocal — low latency*, *Vocal — stable*, *Guitar*, *Bass*, *Whistle / high voice*.

---

## 9. UI and bridge

### 9.1 Layout

Follow the supplied mockup: header tabs (Play, Pitch, MIDI, Scale, Presets, Settings), left panel (audio input, detection), centre pitch wheel with note readout, right panel (preset, scale/key, MIDI output, mode, octave/transpose), keyboard, bottom transport (monitor, level, record/play/stop, status pill).

- The tabs switch which panels are visible; all of them edit the same parameter set.
- Wheel and keyboard are Canvas-drawn from telemetry (continuous pitch, bend, active notes).
- In plugin mode, device pickers and record are replaced by a short "set by the DAW" note.
- Fixed editor size in v1 at the mockup's proportions; HiDPI-correct. Resizing is a later item.

### 9.2 Bridge contract

- **Automatable parameters** use JUCE's WebView parameter attachments and relays, so host automation and undo work.
- **Commands** (device selection, start/stop, record, preset load/save, request full state) use a small custom event bridge.
- **Telemetry** is pushed from C++ at 30–60 Hz as one compact JSON object:

```json
{ "t": 1733250000, "f0": 261.6, "conf": 0.93, "rmsDb": -18.4, "peakDb": -9.1,
  "gate": true, "note": 60, "noteName": "C3", "bend": -0.12, "chord": [60, 63, 67],
  "latencyMs": 17.3, "cpu": 0.04, "sr": 48000, "buf": 64, "state": "listening" }
```

- **Rule:** the web UI is a view. All state lives in C++. Closing and reopening the editor, or a webview reload, must not lose state or interrupt processing.
- **Backend selection is platform-specific:** request the `webview2` backend only on Windows. `WebBrowserComponent::areOptionsSupported()` returns true only for `defaultBackend` on macOS, so a cross-platform request for `webview2` makes that gate fail on macOS even though the component would fall back to WebKit (found in the M0 spike). On Windows, CMake builds also need `NEEDS_WEBVIEW2 TRUE` on `juce_add_plugin` plus `JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1`; without them the resource provider is unavailable and the loader is not linked.
- **Relay start-up races page load:** the parameter relay's initial update can be evaluated before the page exists, which logs a JavaScript `TypeError` and trips a JUCE assertion in the evaluation handler. Create the attachments after the first `pageFinishedLoading()`, or call `sendInitialUpdate()` there, and treat the early error as harmless only once the frontend has confirmed it received the state.
- **Failure mode:** if the webview cannot initialise (for example a missing WebView2 runtime on Windows), show a native panel explaining the cause and how to fix it — never a blank window.

---

## 10. Repository layout and build

```
dubli/
├─ CMakeLists.txt              # top level; FetchContent JUCE 9.0.6
├─ LICENSE                     # AGPL-3.0
├─ README.md
├─ engine/                     # pure C++20, no JUCE
│  ├─ include/dubli/
│  └─ src/
├─ plugin/                     # JUCE AudioProcessor + editor host
├─ app/                        # standalone shell
├─ ui/                         # TypeScript + Vite + React; dist/ embedded as BinaryData
├─ tests/                      # console runner, fixtures, benchmark
├─ installers/                 # macOS pkg/dmg, Windows Inno Setup
├─ docs/superpowers/specs/     # this file
└─ .github/workflows/          # build.yml, release.yml
```

**Targets:** `dubli_engine` (static lib), `dubli_tests` (console), `dubli_bench`, `Dubli_VST3`, `Dubli_AU` (macOS), `Dubli_Standalone`, and later `Dubli_CLAP`.

**Toolchain:** CMake ≥ 3.22, C++20. macOS: Xcode, deployment target ≥ 12.0 (JUCE 9 default; Xcode 27 requires it). Windows: MSVC with the "Desktop development with C++" workload. Node.js for the UI build.

**Known JUCE 9 API changes to respect:** `AudioProcessor::createEditor()` is private — use `createEditorAndMakeActive()`; `NativeMessageBox::show*` renamed; `Drawable` no longer inherits `Component`; the WebView JavaScript interop package moved to TypeScript and is published as `@juce-framework/webview`. Warf's JUCE 8 code will not compile against JUCE 9 unchanged, so the shells are written fresh.

**Verified in the M0 spike** (JUCE 9.0.6, CMake 4.5.1, Xcode 27.2, Apple clang 21, macOS 27.3 arm64): VST3, AU and standalone all configure and build. Every plugin must define `createPluginFilter()` or the link fails. `juce_add_binary_data` defaults to namespace `BinaryData` and header `BinaryData.h`. The interop module at `modules/juce_gui_extra/native/typescript/webview-interop/dist/index.js` is a self-contained ES module with no imports, so it can be embedded and served as-is.

**Device API details that differ from older JUCE:** `AudioDeviceManager::AudioDeviceSetup` is a nested type; `getAudioDeviceSetup()` replaces `getCurrentAudioDeviceSetup()`; the latency accessors are `getInputLatencyInSamples()` and `getOutputLatencyInSamples()`; `getActiveInputChannels()` returns a `BigInteger`; and `AudioIODeviceType::getDeviceNames (bool wantInputNames)` takes **`true` for inputs**.

---

## 11. Testing and acceptance

Everything below runs without a DAW.

| Test | Criterion |
|---|---|
| Pitch accuracy | ≤ 10 cents error for f0 in 80–1000 Hz on voice-like synthetic signals (harmonic series, vibrato, −20 dBFS, 30 dB SNR) |
| Octave errors | ≤ 1% of frames in the same corpus |
| Latency | Meets the §7 targets at 48 kHz, 64-sample block, default settings |
| Note tracking | State-machine tests: onset debounce, dropout survival, legato retrigger, release; no stuck notes on stop/bypass/preset change |
| Mapping | Scale snap, hysteresis at degree boundaries, chord construction and voice-leading, bend under scale lock |
| MIDI file | Recorded events round-trip to a valid SMF and parse back identically |
| Real-time safety | Zero allocations during a 10-second synthetic run (allocation-counting test or sanitizer) |
| CPU | ≤ 10% of one core at 48 kHz on the benchmark machine; a looser ceiling in CI |
| Plugin validation | `pluginval` passes for VST3; `auval` passes for AU on macOS |
| UI | Browser smoke test against a mock bridge: page loads, wheel renders, a parameter change round-trips |
| Estimator swap | The engine driven by `ScriptedEstimator` emits the expected note sequence, proving it depends only on the interface |

**Fixtures:** deterministic synthesized signals are committed. Real voice recordings (sub-project input, see §16) are added as regression fixtures once available, with consent about what is committed.

---

## 12. CI and release (v1)

- `build.yml`: on every push and PR — macOS arm64 and Windows x64; engine tests, benchmark, UI build, VST3/AU/standalone builds, plugin validation; artefacts uploaded.
- `release.yml`: on a version tag — same matrix plus installers, published as a GitHub release.
- **v1 artefacts are unsigned.** The README documents the Gatekeeper and SmartScreen workarounds. Signing and notarization belong to sub-project D and need paid accounts.

---

## 13. Licensing and compliance

- Project licence: **AGPL-3.0**. Distributed binaries must offer the corresponding source — a link to the repository plus the exact JUCE version satisfies this in practice; confirm the wording with a lawyer.
- JUCE: AGPLv3 / commercial. AGPLv3 use is free for this project; a commercial JUCE licence would be needed only for a proprietary build.
- ASIO SDK: proprietary **or** GPLv3. Not committed to the repository; enabled by a build flag after reading the SDK terms and usage guidelines. Combining it with an AGPLv3 project is a licence question to confirm before shipping.
- ONNX Runtime (MIT) and PESTO (LGPL-3.0 per the brief) arrive in sub-project C, which starts with a licence and weights audit. Nothing in v1 depends on them.
- This section is a summary of what the licences say, not legal advice.

---

## 14. Milestones and sequencing

| Milestone | Content | Exit condition |
|---|---|---|
| **M0 — spike** | WebView inside the plugin on macOS and Windows; standalone device, input channel and MIDI port enumeration; engine skeleton with the estimator interface | Go/no-go on the webview; anything built is throwaway |
| **M1 — engine** | All engine stages, tests, benchmark, MIDI file writer | §11 engine criteria pass |
| **M2 — shells** | Plugin and standalone with a minimal UI, MIDI out working in a real DAW | Plugin validation passes; notes reach a synth in Ableton, Logic and Studio One |
| **M3 — UI and features** | Full mockup UI, presets, recording, audition synth, measured-latency readout | UI smoke test passes; §1 success criteria met |
| **M4 — release** | CI, unsigned installers, README, architecture notes, `v0.1.0` tag | Green CI on both platforms; installable artefacts |

Then, each with its own spec:

- **Sub-project C — AI:** benchmark PESTO against the DSP estimator on real recordings; beatbox classifier; personal training with a few examples; licence and weights audit; ONNX backend behind the existing interface.
- **Sub-project D — commerce:** website, Stripe checkout for a €9.99 one-time purchase, download delivery, update channel, code signing and notarization. No in-app activation or feature gating — the source is public, and the paid product is the signed, maintained build.

The implementation plan is written per milestone, starting with M0. Each milestone is a review point: nothing moves to the next milestone without passing its exit condition.

---

## 15. Risks

| Risk | Impact | Mitigation |
|---|---|---|
| WebView inside a plugin on Windows (WebView2 presence, first paint, sizing) | UI unusable in a DAW | macOS verified in the M0 spike: page load, parameter relay in both directions, custom events in both directions. Windows stays open until the CI artefact is run on a real machine. Native error panel as the failure mode |
| DSP-only accuracy on real voices (octave jumps, missed onsets, breath noise) | Product feels worse than Dubler 2 | Adaptive windows, octave guard, onset debounce; tune against real recordings; presets per instrument |
| ASIO licence terms | Windows low-latency build blocked | WASAPI default; ASIO opt-in; read the terms before enabling |
| Unsigned builds | Gatekeeper and SmartScreen warnings hurt conversion at €9.99 | Documented workarounds in v1; signing in sub-project D |
| AGPLv3 instead of the GPLv3 originally chosen | Licence expectations | Decided with the user; stated in README and installer |
| Chords and drums are Dubler 2's headline features and are only partly covered in v1 | Competitive gap | Be explicit in marketing: v1 is voice-to-notes done well; drums arrive with sub-project C |

---

## 16. Open questions and inputs needed

1. **Product name** — Dubli (repository) or WarpNote (mockup)?
2. **Real voice fixtures** — about ten minutes through the Scarlett: scales, repeated notes, slides, quiet and loud, plus one noisy room take. Needed to tune thresholds and as regression fixtures.
3. **ASIO in the official Windows build** — yes or no, after the licence check.
4. **Signing accounts** — Apple Developer ID and a Windows code-signing certificate, for sub-project D.
5. **Git** — this spec is written but not committed; say the word and it will be.
