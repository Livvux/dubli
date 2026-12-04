# Dubli v1 — implementation plan

- **Date:** 2026-12-03
- **Status:** draft for review
- **Spec:** `docs/superpowers/specs/2026-12-03-dubli-design.md` (approved)
- **Scope:** milestones M0–M4 from spec §14. Sub-projects C (AI) and D (commerce) are not planned here.

---

## How to read this

Each task has an ID, the work, the files it touches, and how it gets verified.

**Verification types**

- **auto** — I can run it on this machine and show you the output.
- **manual** — needs a human at the hardware or inside a DAW. I prepare the build and a checklist.
- **CI** — runs on GitHub Actions, so it needs the repository pushed.

**Rules I will follow**

- In the engine, tests come before implementation.
- `Engine::process()` never allocates, locks, or touches the UI or a device.
- No commits and no pushes unless you ask.
- Every milestone ends with a review before the next one starts.

Sizes below are rough guesses, not commitments.

---

## Environment (verified today)

| Item | State |
|---|---|
| OS / arch | macOS 27.3, arm64 |
| Compiler | Xcode 27.2 (full install), Apple clang 21 |
| CMake | 4.5.1; no ninja, so use the Xcode or Makefiles generator |
| Node | 24.15, npm 12.2 |
| Audio device | Scarlett 2i2 4th Gen connected, default in and out, **4 input channels**, 2 output |
| DAW installed | FL Studio 2026 only |
| Validation tools | `auval` present; `pluginval` not installed (CI fetches it) |
| Git | remote `github.com/Livvux/dubli`; nothing committed or pushed |

If JUCE's CMake files trip CMake 4's removed-policy error, configure with `-DCMAKE_POLICY_VERSION_MINIMUM=3.5`.

---

## M0 — Spike (throwaway)

Purpose: settle the two unknowns before investing in the UI or the shells. Nothing from M0 is merged.

| ID | Task | Verify |
|---|---|---|
| S1 | Throwaway CMake project that fetches JUCE 9.0.6 and builds a trivial `AudioProcessor` | auto — configures and builds here |
| S2 | Plugin whose editor hosts a `WebBrowserComponent`: resource provider, one relay with attachment, one custom event | auto build; manual — opens in FL Studio, renders, parameter round-trips, survives close and reopen |
| S3 | The same project built for Windows by CI | CI artefact; manual — run on Windows: WebView2 present, first paint, sizing, missing-runtime panel |
| S4 | Standalone device surface against the real Scarlett: enumerate devices, list all four input channels, set buffer size and sample rate, read back the actual values and latency; enumerate MIDI ports and send a note (enable the IAC Driver if you have no hardware port) | auto — on this machine with the Scarlett attached |
| S5 | Record the findings in the spec (§4.2, §9.2) and decide go or no-go on the webview | auto — verdict written into the spec |

**Exit:** verdict recorded. If S3 fails, switch to approach C (native UI) and re-plan M3 before starting it.

**Size:** small. S3 is the long pole because it needs a Windows run.

### M0 results — 2026-12-03

| Task | Result |
|---|---|
| S1 | **Pass.** JUCE 9.0.6 configures and builds VST3, AU and standalone on CMake 4.5.1 with Xcode 27.2. Two traps found: a plugin without `createPluginFilter()` fails to link, and JUCE 9 renamed several device APIs. |
| S2 | **Pass on macOS.** The page loads from the resource provider, JUCE's interop module initialises, the gain parameter travels C++ → JS (0.5) and JS → C++ (0.25), and custom events travel both ways. Two traps found: requesting the `webview2` backend on macOS makes `areOptionsSupported()` return false, and the relay's initial update races page load. Still to do by hand: the plugin inside FL Studio. |
| S3 | **Blocked.** Needs the spike on a branch GitHub can see — a push, which is your call — and a Windows machine to run the artefact. |
| S4 | **Pass.** Scarlett 2i2 4th Gen at 48 kHz / 64 samples: input latency 212 samples, output latency 92 samples, round trip 7.67 ms, buffer sizes offered down to 16. Inputs are named *Input 1, Input 2, Loopback 1, Loopback 2*. No hardware MIDI ports exist on this machine; `MidiOutput::createNewDevice()` creates a working virtual port. |
| S5 | **Done.** Findings written into the spec (§3, §4.2, §7, §9.2, §10, §15). |

**Verdict: go on the WebView UI.** The approach is proven on macOS. Windows stays unproven until S3, which does not block M1.

---

## M1 — Engine

Pure C++20, no JUCE. Every stage is test-first. This milestone needs nothing from you to start.

| ID | Task | Files | Verify |
|---|---|---|---|
| E1 | Repo skeleton: top-level CMake, `engine/`, `tests/`, doctest via FetchContent, AGPL-3.0 `LICENSE`, SPDX headers, `.gitignore`, README stub | `CMakeLists.txt`, `engine/CMakeLists.txt`, `tests/CMakeLists.txt` | auto — `ctest` runs an empty suite |
| E2 | Core types and math: `PitchEstimate`, `MidiEvent`, `MidiEventSink`, `EngineParams`, Hz ↔ MIDI ↔ cents, note names | `engine/include/dubli/` | auto — unit tests |
| E3 | `InputConditioner`: gain, Butterworth high-pass, gate with hysteresis, meter | `engine/src/InputConditioner.cpp` | auto — DC rejection, gain accuracy, gate hysteresis, meter ballistics |
| E4 | `YinWindow`: single-window CMNDF with FFT correlation, restricted lag range, parabolic interpolation | `engine/src/YinWindow.cpp` | auto — ≤ 10 cents across 60–1500 Hz on sines and voice-like harmonic signals; cost per frame printed |
| E5 | `AdaptiveYinEstimator` implementing `PitchEstimator`: window selection and octave guard | `engine/src/AdaptiveYinEstimator.cpp` | auto — correct window per pitch band; octave errors ≤ 1% of frames |
| E6 | `ScriptedEstimator` plus the engine-swap test | `engine/src/ScriptedEstimator.cpp` | auto — expected note sequence from a canned estimate stream |
| E7 | `OnsetDetector`: energy rise, minimum inter-onset interval, pitch step | `engine/src/OnsetDetector.cpp` | auto — no double trigger inside 40 ms; pitch step detected |
| E8 | `NoteTracker`: state machine, velocity, pitch bend, legato modes | `engine/src/NoteTracker.cpp` | auto — debounce, dropout survival, legato, release, velocity curve, bend emission, **no stuck notes** |
| E9 | `ScaleMapper`: transpose, octave, scale snap with hysteresis, chord types, voice-leading | `engine/src/ScaleMapper.cpp` | auto — snap at degree boundaries, chord construction, bend under scale lock |
| E10 | `Engine` facade, telemetry snapshot, end-to-end phrase tests | `engine/src/Engine.cpp` | auto — expected note lists for scripted phrases; per-band latency against spec §7; **zero allocations** during a 10 s run |
| E11 | `SmfWriter` | `engine/src/SmfWriter.cpp` | auto — the written file parses back identically |
| E12 | `dubli_bench` with a CPU threshold | `tests/bench/` | auto — inside the spec §11 budget, with headroom printed |

**Exit:** every engine criterion in spec §11 passes, `dubli_tests` is green, and the benchmark is inside budget.

**Size:** the largest milestone, and the one with the least uncertainty.

### M1 results — 2026-12-03

**102 test cases, 567 assertions, all passing.** Benchmark: 2.99% of one core against a 10% budget, over 20 s of audio at 48 kHz in 64-sample blocks.

| Task | Result |
|---|---|
| E1 | **Done.** Skeleton, doctest via FetchContent, AGPL-3.0 licence text, allocation-counting test harness. One trap: CMake 4 rejects doctest's old `cmake_minimum_required`, so the project sets `CMAKE_POLICY_VERSION_MINIMUM` itself. |
| E2 | **Done.** Types, Hz/MIDI/cents maths, note names. |
| E3 | **Done.** Gain, Butterworth high-pass, gate, meters. The gate now uses a symmetric 10 ms follower so its threshold agrees with the meter. |
| E4 | **Done.** FFT-based CMNDF, restricted lag range, parabolic interpolation. ≤ 10 cents across 60–1500 Hz; 44 µs per 2048-sample frame. |
| E5 | **Done.** Five windows, floor check, agreement with the next-longer window, warm-up guard, octave guard. Three real bugs found and fixed (see below). |
| E6 | **Done.** Scripted estimator replays a canned sequence; the engine-swap test lives in E10 where the engine exists. |
| E7 | **Done.** Energy-rise and pitch-step onsets, 40 ms minimum interval. |
| E8 | **Done.** Full state machine, velocity, bend, three legato modes, no stuck notes. |
| E9 | **Done.** Scale snap with hysteresis, four chord types voiced around C4, bend under scale lock. |
| E10 | **Done.** Engine facade, lock-free telemetry, zero allocations over 10 s, per-band latency measured. |
| E11 | **Done.** Format-0 MIDI file writer, verified by parsing the file back. |
| E12 | **Done.** `dubli_bench` with a budget flag; exits non-zero when over. |

**Three bugs the tests caught, all in my own code:**

1. The note tracker compared MIDI note numbers with the frequency-based `centsBetween`, so a 7-semitone jump looked like 168 cents and never crossed the legato threshold.
2. A window too short to hold the fundamental reports a harmonic of it with confidence near 1.0, and the fallback passed that confidence straight through — starting a spurious note at every low onset. The fallback now clamps confidence below the tracker's minimum, and a shorter window must be confirmed by the next-longer one.
3. The onset detector's envelopes both started at zero, so the fast one always led the slow one on the first frame and fired a spurious onset at stream start.

**Measured engine latency:** 6.7 ms at 600 Hz, 9.3 ms at 300 Hz, 14.7 ms at 150 Hz, 20.0 ms at 80 Hz.

---

## M2 — Shells

| ID | Task | Files | Verify |
|---|---|---|---|
| P1 | Plugin target: VST3 and AU, bus layout (audio in, audio out, MIDI out), Fx category, parameter layout from spec §8, state save and restore, plus a golden test that parameter IDs and order match the spec | `plugin/`, `CMakeLists.txt` | auto — builds; golden test passes |
| P2 | `PluginProcessor`: engine wiring, dry pass-through, MIDI to the host bus, bypass, note flush on stop and bypass | `plugin/PluginProcessor.cpp` | auto — unit level; manual — notes reach a synth in FL Studio |
| P3 | Placeholder native editor, so validation can run before the web UI exists | `plugin/PluginEditor.cpp` | auto |
| P4 | Validation tooling: `pluginval` for VST3, `auval` for AU | `scripts/`, CI | auto — both pass locally |
| P5 | Standalone shell: window, device manager, input-channel list taken from the real device, buffer size and sample rate, output device, settings persistence, device-change handling | `app/` | auto build; manual — Scarlett selected, its four channels listed, latency reported |
| P6 | Standalone MIDI out: port enumeration, explicit "None", persistence by identifier, SPSC queue with a sender thread, disconnection listener | `app/MidiOutput.cpp` | auto — queue tests; manual — a note arrives on a real port |
| P7 | `MonitorSynth` audition voice, kept in the engine so it stays framework-free and testable; it is not part of the detection pipeline | `engine/src/MonitorSynth.cpp` | auto — envelope and level tests |
| P8 | Recorder (standalone): event queue to `.mid` | `app/Recorder.cpp` | auto — round-trip; manual — the file opens in FL Studio |
| P9 | WebView editor host: resource provider for `ui/dist`, parameter relays, event bridge, telemetry timer, native failure panel | `plugin/WebViewEditor.cpp` | auto build; manual — opens in FL Studio and parameters round-trip |
| P10 | Host matrix: FL Studio first (installed), then Logic and one of Ableton or Studio One before the tag | — | manual — MIDI reaches a synth, no stuck notes, no phantom MIDI device |

**Exit:** `pluginval` and `auval` pass, notes reach a synth in FL Studio, and the standalone runs against the Scarlett.

**Size:** medium. P10 depends on hosts you may need to install.

### M2 results — 2026-12-03

| Task | Result |
|---|---|
| P1 | **Done.** VST3 and AU targets, audio in / audio out / MIDI out, Fx category, 25 parameters built from the framework-free descriptor table, state save and restore. Two golden tests pin the table to the spec and to the named index enum. |
| P2 | **Done.** Engine wiring, dry pass-through at its own level, MIDI to the host bus, bypass that flushes notes. Unit-level verified; the FL Studio check is still yours to do. |
| P3 | **Done.** The editor falls back to a native panel when no web view backend exists. |
| P4 | **Done.** `pluginval` reports SUCCESS; `auval` reports AU VALIDATION SUCCEEDED. |
| P5 | **Done.** Verified by launching the app: Scarlett 2i2 4th Gen, 48 kHz, 64 samples, 212 samples of input latency, 4 input channels, and the web view page loads. |
| P6 | **Done.** Port enumeration, explicit "None", persistence by identifier, lock-free queue with a sender thread, and a warning when the chosen port disappears. There is no hardware MIDI port on this machine, so the send path is tested at the queue level only. |
| P7 | **Done.** Polyphonic audition voice with envelope, level and allocation tests. |
| P8 | **Done.** Recorder with a lock-free queue, dropped-event counting and a MIDI file writer verified by parsing the file back. |
| P9 | **Done.** All 25 parameters bound through JUCE relays, telemetry pushed at 30 Hz, native failure panel. The page is a placeholder until M3. |
| P10 | **Outstanding.** Needs you in FL Studio. |

**Notes for CI and for later:**

- `auval` first failed with "didn't find the component" because the AudioComponent registrar had not picked up the freshly copied bundle. Signalling `AudioComponentRegistrar` fixed it, so CI needs that step before validating an AU.
- `auval` warns that the AU implements `MusicDeviceMIDIEvent` while being an `aufx`. That is exactly what an effect with MIDI output is, so it is expected; keep an eye on it if a host misbehaves.
- The standalone currently uses JUCE's `AudioDeviceSelectorComponent` for the device panel. That is a pragmatic stand-in; M3 replaces it with the designed interface.

**M2 is not closed:** P10 is the one remaining item, and it needs a human with FL Studio open.

---

## M3 — UI and features

| ID | Task | Files | Verify |
|---|---|---|---|
| U1 | UI scaffold: Vite + React + TypeScript, bridge client with a mock backend, dev-server workflow | `ui/` | auto — builds; mock telemetry renders |
| U2 | Layout shell per the mockup: header tabs, panels, transport, status | `ui/src/` | auto — screenshot compared against the mockup |
| U3 | Pitch wheel (Canvas): continuous pitch, bend, note label | `ui/src/components/PitchWheel.tsx` | auto — Playwright against mock telemetry |
| U4 | Keyboard (Canvas): active notes, chord notes, scale highlight | `ui/src/components/Keyboard.tsx` | auto — same |
| U5 | Audio input and detection panels, with standalone and plugin variants | `ui/src/components/` | auto — the plugin variant hides device pickers |
| U6 | Right panel: preset, scale and key, MIDI output, mode, octave and transpose | `ui/src/components/` | auto |
| U7 | Transport, monitor, record, status pill, **measured** latency readout | `ui/src/components/` | auto — no hard-coded latency anywhere in the UI |
| U8 | Presets: built-ins plus save and load | `ui/`, `plugin/`, `app/` | auto — round-trip |
| U9 | Playwright smoke test in CI | `ui/tests/` | auto — page loads, wheel renders, a parameter round-trips |
| U10 | HiDPI and editor scaling check | — | auto — screenshots at 1x and 2x |

**Exit:** the smoke test is green and the success criteria in spec §1 hold with you singing into the Scarlett.

**Size:** medium to large, mostly front-end.

### M3 results — 2026-12-04

| Task | Result |
|---|---|
| U1 | **Done.** Vite + React + TypeScript, with a bridge that runs against the real JUCE backend or a browser mock. |
| U2 | **Done.** The layout follows the mockup: header tabs, audio and detection panels, pitch wheel, right panel, keyboard, transport. |
| U3 | **Done.** Canvas wheel: twelve rim segments, continuous needle, bend arc, note and scale in the centre. |
| U4 | **Done.** Canvas keyboard: held notes, scale highlight from the shell, and a marker where the voice actually is. |
| U5 | **Done.** Standalone shows the device and its real channel names; the plugin shows "set by the DAW" instead. |
| U6 | **Done.** Preset, scale and key, MIDI output, mode, octave and transpose. |
| U7 | **Done.** Monitor, level, record, enable, stop, and a status pill with the **measured** latency. A test asserts the buffer figure never appears there. |
| U8 | **Done.** A framework-free preset store writes five built-ins on first launch; the interface lists, loads and saves them. |
| U9 | **Done.** Six Playwright tests: load, parameter round trip, measured latency, every tab, plugin variant, preset save, and the 2x backing store. |
| U10 | **Done.** The canvas backing store follows the device pixel ratio; screenshots reviewed at 1x and 2x. |

**Verified end to end:** launching the standalone app logs the page loading, the interface asking for state, the parameter table going out, and `interface ready, every control is bound`. All 25 controls resolve against the real shell.

**Four problems the work surfaced, all worth remembering:**

1. **Playwright was testing somebody else's application.** `reuseExistingServer` silently attached to a music app already listening on the port. Ports moved, and reuse is now off.
2. **The parameter table raced the interface.** The plugin published it once at page load, before the interface had subscribed. The interface now subscribes *before* it asks, and the plugin answers a `requestState` command with the table.
3. **CMake never rebuilt the interface.** The custom command declared no dependencies, so once `dist/index.html` existed the plugin embedded a stale interface and every fix appeared to do nothing. Every interface source is now a dependency.
4. **The web view's console is invisible from the shell.** Interface errors and a `uiReady` handshake are now reported back and logged, which is how the first three were found at all.

**Not verified:** the app's window cannot be captured on this machine (Screen Recording permission is denied), so the visual review used the browser and the mock backend. Device switching, MIDI port selection and recording are implemented but were not exercised end to end — there is no hardware MIDI port, and recording needs a file dialog.

---

## M4 — Release

| ID | Task | Files | Verify |
|---|---|---|---|
| R1 | `build.yml`: macOS arm64 and Windows x64 — engine tests, benchmark, UI build, plugin builds, validation, artefacts | `.github/workflows/build.yml` | CI — green on both |
| R2 | Installers: macOS pkg or dmg (unsigned), Windows Inno Setup | `installers/` | CI — artefacts produced; manual — installs on a clean machine |
| R3 | `release.yml` on a version tag, publishing a GitHub release | `.github/workflows/release.yml` | CI — a tagged build publishes |
| R4 | Docs: README (install, usage, build, licence, source offer), architecture notes, contributing guide | `README.md`, `docs/` | auto — links resolve |
| R5 | `v0.1.0` tag | — | only when you ask |

**Exit:** green CI on both platforms, unsigned installable artefacts, docs complete.

---

## Parallel track — what I need from you

None of this blocks M0 or M1.

1. **Voice fixtures**, about ten minutes through the Scarlett as 48 kHz WAV: slow scales across your range, repeated notes on one pitch, slides between notes, quiet and loud, one take with room noise, one with breath noise. These tune the thresholds in E5, E7 and E8 and become regression fixtures.
2. **Product name** — Dubli or WarpNote.
3. **A Windows run** for S3 and later Windows checks — a machine or VM where you can run the CI artefact.
4. **ASIO in the official Windows build** — after the licence check in spec §13.
5. **A push to GitHub** when you want CI to run. I will not push without asking.

---

## What I cannot verify from here

- How it feels: perceived latency, gate and sensitivity tuning on a real voice, monitor levels.
- Windows runtime behaviour — CI builds it, a human runs it.
- Host routing beyond FL Studio — Logic, Ableton and Studio One need installs or a beta tester.
- Code signing and notarization — out of v1, and it needs your accounts.

---

## Definition of done for v1

The five success criteria in spec §1, plus: `dubli_tests` and the benchmark green in CI on both platforms; `pluginval` and `auval` passing; the UI smoke test green; unsigned installers produced; README complete. Beatbox drums, neural pitch, CLAP and everything commercial stay out, as the spec states.
