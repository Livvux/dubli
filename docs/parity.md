# Workflow parity with Dubler 2

This file tracks Dubli against the workflows Vochlea documents for Dubler 2.
Dubli implements each workflow independently. It copies no code, models,
assets, branding or interface from Dubler 2, and it stays AGPL-3.0, offline and
account-free.

- **Baseline:** `main` at `1a0a795`, checked on 2026-12-06.
- **Rows change** when a PR lands. Each PR updates its own rows.

## How to read the evidence column

A row counts as passing only with tier V or D evidence.

| Tier | Meaning | Counts as a pass |
|---|---|---|
| S | Synthetic: unit tests, generated signals, validators (`pluginval`, `auval`), CI | No |
| V | Real voice: a consented recording through a real microphone | Yes, for detection |
| D | Real DAW: a person ran it in the named host, OS and version | Yes, for routing and capture |

Status values: **Missing**, **Partial** (some of the behaviour exists),
**Built** (the behaviour exists, with S evidence only), **Verified** (V or D
evidence).

## References

Vochlea's public pages, read on 2026-12-06:

| Key | Page |
|---|---|
| R-prod | <https://vochlea.com/products/dubler2> |
| R-pitch | <https://vochlea.com/learn/using-pitch> |
| R-key | <https://vochlea.com/learn/restricting-the-key> |
| R-chords | <https://vochlea.com/learn/chords> |
| R-trig | <https://vochlea.com/learn/how-to-add-triggers-dubler-2> |
| R-dials | <https://vochlea.com/learn/control-dials> |
| R-cap | <https://vochlea.com/learn/midi-capture> |
| R-cal | <https://vochlea.com/learn/calibrating-your-mic-on-mac>, <https://vochlea.com/learn/calibrating-your-mic-on-windows> |
| R-lat | <https://vochlea.com/tutorials/latency> |
| R-daw | <https://vochlea.com/learn/categories/setting-up-with-your-daw>, with the FL Studio, Ableton Live and Logic Pro X guides and <https://vochlea.com/learn/setting-up-an-iac-driver-on-mac> |
| R-task | The release brief for this work. Used where Vochlea's pages are silent, such as raw takes, saving trigger profiles and envelope smoothing. |

## Melody and harmony

| # | Workflow | Reference | Current status | Missing behaviour | Passing evidence |
|---|---|---|---|---|---|
| M1 | Guided mic calibration: pick device and channel, set gain into a target zone while singing, hold notes until a bar fills, recalibrate on demand | R-cal | **Built.** A Calibrate dialog: pick device and channel (standalone), stay quiet for 2 s, sing and hold a note until the bar fills while a target zone shows on the meter, then apply the proposed gain (sung peaks at −12 dBFS) and gate. It names clipping, a silent input, too little level and too much room noise. It opens by itself on the standalone's first launch. The standalone now keeps every parameter, the input and output devices and the input channel across restarts; before, it reopened the system defaults every time and showed the output's name as the input. | Real-voice check that the proposed gate holds through a phrase | S: `ui/tests/calibration.spec.ts`, `ui/tests/calibration-flow.spec.ts`; real app on macOS: the dialog opens on first launch, names a silent input, and with a tone played into the Scarlett 2i2's mic it proposed gain −0.4 dB and gate −42.9 dB, applied both through the JUCE bridge, and they survived a restart. A tone is not a voice, so this is still tier S. |
| M2 | Stable monophonic note tracking, with an input-level and a stickiness control and an octave setting | R-pitch | **Built.** Adaptive multi-window YIN, onset detector, note tracker. Sensitivity, stabilisation and octave shift parameters. Notes change only once the voice settles on a new one, so glides, vibrato and off-grid intonation fragment them less; the same note sung again re-attacks; Stable mode trades 21 ms for fewer wrong starts. | Real-voice figures on the maintainer's own takes (Q1) | S: 154 doctest cases; ≤ 10 cents on generated tones from 60 to 1500 Hz. Public real-voice dataset, not tier V: on vocadito at the default bend, note F1 29.5 and right note 68.5 % (was 22.5 and 39.7 %), with false notes up from 115 to 216 per minute, [measurements.md](measurements.md) |
| M3 | Velocity that follows how hard you sing, or a fixed velocity | R-prod | **Built.** `fromLevel` and `fixed` velocity modes. | The level-to-velocity curve tuned on a real voice | S: note tracker tests |
| M4 | Continuous pitch bend with a semitone range that matches the synth, on or off | R-pitch | **Built.** Bend range 0 to 12 semitones (0 is off), dead zone, 10 ms smoothing, bend under scale lock. The bend range no longer holds back note changes in Retrigger and Off mode. | Real-voice check | S: scale mapper and engine tests |
| M5 | Note-anchored pitch bend: the bend stays at zero while a note is settled and only follows the voice once you bend away | R-pitch | **Built.** *Anchor bend to the sung note* (Pitch tab, parameter `bendAnchor`, off by default): the bend stays at centre for the first 200 ms of each note, then is measured from where the voice settled (the mean pitch of the second half of that time) instead of from the semitone grid, so a singer a little off the grid sends no bend until they move. The bend dead zone is the stickiness. | A check on the maintainer's own voice of how much stickiness a held note needs | S: scale mapper tests. Public real-voice dataset, not tier V: on vocadito, from 300 ms into notes held at least 500 ms, the median bend left on a held note with a 30-cent dead zone is 21 cents anchored against 48 unanchored |
| M6 | Manual key lock: root and scale from a list; out-of-key input snaps to the nearest in-key note | R-pitch, R-key | **Built.** 13 scales, snap with 15-cent hysteresis, the wheel and keyboard show the scale. | Clicking single notes on and off to make a custom note set | S: scale mapper tests |
| M7 | Automatic key lock: a new setup detects the key from what you sing | R-key | **Missing.** | Key detection from sung notes and a mode that applies it | None |
| M8 | Sing-to-learn note restriction: sing a phrase, see ranked key suggestions, apply a full scale or only the notes you sang, erase and retry | R-key, R-prod | **Partial.** Key finder ranks up to two major or natural minor keys from the input before scale lock. The user can apply a full scale or listen again. | Restrict output to the sung subset | S: synthetic melodies in the interface and WebAssembly tests |
| M9 | Chord presets: one chord per sung note from the key, triads by default | R-chords | **Partial.** Chord mode builds a triad, seventh, power chord or octave on every scale degree. | Preset sets that give each degree its own chord | S: scale mapper tests |
| M10 | Chord voicings, a root bass note on or off, chords that follow the sung octave or sit at a fixed shift | R-chords | **Missing.** Chords are always voiced close around C4. | Voicing presets, bass toggle, follow or fixed octave | None |
| M11 | Custom chords: pick a different chord for each in-key note | R-chords | **Missing.** | Per-degree chord choice, saved with the setup | None |
| M12 | Chords on their own MIDI channel, apart from the melody | R-chords | **Missing.** Everything goes out on one channel. | A chord channel | None |

## Beatbox and expression

The design spec for v1 left beatbox and training out of scope. The release
brief puts them back in.

| # | Workflow | Reference | Current status | Missing behaviour | Passing evidence |
|---|---|---|---|---|---|
| B1 | Train percussion triggers: add a trigger, record up to 12 short takes, clear and retrain, rename | R-trig | **Missing.** | Feature extraction, a local classifier, the training flow | None |
| B2 | Save, edit and load local percussion profiles | R-task | **Missing.** | A profile file format and the load and save flow | None |
| B3 | Map each trigger to a MIDI note and channel, with dynamic or fixed velocity; the first trigger defaults to note 36 | R-trig, R-daw | **Missing.** | Per-trigger note, channel and velocity mode | None |
| B4 | Pitch and triggers in the same take, each side switchable | R-cap, R-daw | **Missing.** | Running pitch and trigger detection side by side, two toggles | None |
| B5 | Three trained vowel controls and an envelope, sent as four configurable MIDI CCs with an input range and an output range | R-dials, R-prod | **Missing.** | Vowel features, training, envelope follower, four CC mappings, smoothing | None |

## Capture and routing

| # | Workflow | Reference | Current status | Missing behaviour | Passing evidence |
|---|---|---|---|---|---|
| C1 | Live MIDI into a DAW from the plugin's MIDI output | R-prod | **Built.** VST3 and AU with a MIDI output bus. Every flush now runs on the audio thread. | A person routing it in each host. Risk: Logic may not route MIDI out of an AU effect, which would need the standalone-plus-IAC path instead. | S: `pluginval` and `auval` pass; `dubli_plugin_tests`. D: none. |
| C2 | Standalone app to a DAW or an external MIDI device | R-daw | **Built** on macOS, **Partial** on Windows. The macOS app asks for microphone access. On macOS it creates its own MIDI port, *Dubli*, and sends to it from the first launch, so a DAW on the same Mac lists a Dubli input without the IAC Driver; a saved choice, including None, is kept. It can also send to any existing port and keeps that choice by identifier. Windows has no virtual ports without a driver, so there the user needs a loopback driver such as loopMIDI. Quitting or a device stop queues the note-offs for the port. Until `v0.1.0-alpha.3` the app read each MIDI message through a pointer into a temporary, so the port and the recorder received garbage bytes in the release build; it now reads the buffer itself. | A person routing the Dubli port into a DAW | S: queue tests; the release app on macOS, fed a vocadito take through the Scarlett 2i2's loopback at 48 kHz and 64 samples, sent 84 note-ons, 84 note-offs and 5120 pitch bends to a virtual CoreMIDI port, none malformed and none left open. On a simulated first launch the app's own Dubli port received 32 note-ons and 32 note-offs from a 10 s take (the installed `v0.1.0-alpha.5` app: 35 and 35, with 2301 pitch bends), and quitting the app mid-phrase still delivered every note-off (11 and 11). A played recording is not a microphone, so this is still tier S. D: none. |
| C3 | Capture melodies, chords and triggers inside the DAW, without arming a track, starting and stopping with the transport | R-cap | **Missing** in the plugin. The standalone can record a `.mid` file through a save dialog (C6). | A capture buffer in the plugin tied to transport state and tempo | None |
| C4 | Keep the raw take and offer non-destructive cleanup (ghost notes, latency correction) | R-cap, R-task | **Missing.** | Raw take kept beside a cleaned view | None |
| C5 | Key suggestions after a take: the key that fits what was sung, and the key that was set | R-cap | **Missing.** | Key fitting on the captured notes | None |
| C6 | Drag a valid MIDI clip onto a track, or export it, at the DAW's tempo | R-cap | **Partial.** The standalone records a take and saves a format-0 file. Until `v0.1.0-alpha.3` this did nothing: the save dialog was destroyed before it opened, the events were garbage (see C2), the take began as late as the app had been running, and anything past about 8000 events was dropped. All four are fixed. No drag. | Drag-out from the editor; tempo taken from the host | S: SMF round-trip test, `test_recorder.cpp`; in the release app on macOS a 22 s take saved through the dialog parsed back as 84 notes starting at 0 s, matching the port |
| C7 | Per-host setup guides | R-daw | **Missing.** | FL Studio (macOS, Windows), Ableton Live, Logic Pro, plus IAC and loopback notes | None |

## Quality gates

| # | Gate | Reference | Current status | Missing behaviour | Passing evidence |
|---|---|---|---|---|---|
| Q1 | Pitch and onset error, trigger misses and false positives on consented real voice | R-task | **Partial.** `dubli_accuracy` scores notes, onsets, false notes, right-note time and latency on the public vocadito dataset; it reads WAV plus note annotations, so it can run the maintainer's takes once they are annotated. | Consented recordings through the Scarlett, annotated | Not tier V: vocadito figures in [measurements.md](measurements.md) |
| Q2 | p50 and p95 input-to-MIDI latency and CPU at 44.1 and 48 kHz with 64, 128 and 256-sample buffers | R-task, R-lat | **Built** for the engine. `dubli_bench` measures the full matrix from each note's true start, including block quantisation: p50 12.5–15.3 ms, p95 19.3–23.9 ms, about 3 % of one core. | Device latency on a real interface; the same figures for real voice | S: [measurements.md](measurements.md) |
| Q3 | No allocation, locks or I/O on the audio callback | R-task | **Built.** The engine allocates nothing. The plugin's `processBlock` allocates nothing either, and its MIDI fits in the 2048 bytes JUCE's VST3 and AU wrappers reserve (largest block in the test: 99 bytes); the standalone now reserves the same before its device starts, where before its first blocks could grow the buffer. A host block larger than the one it announced no longer grows the plugin's analysis buffer on the audio thread; it has room for 8192 samples. | The browser build's worklet is not covered | S: zero allocations over 10 s of engine processing; zero over 10 s through `DubliProcessor::processBlock` with chords, bend and the monitor synth on (`tests/plugin/test_processor.cpp`) |
| Q4 | No stuck notes on bypass, transport stop, device change and unload | R-task | **Built.** Bypass, transport stop, state restore, preset load, release and re-prepare all end held notes, and recentre a held bend, inside the next audio block. A standalone device stop queues the note-offs straight for the port; quitting the app mid-phrase left no note open on its Dubli port. Plugin unload cannot send anything after the host's last block, so it relies on the host. | Host checks in Q8 | S: `test_stuck_notes.cpp`, `tests/plugin/test_processor.cpp` |
| Q5 | Packages: VST3, AU and app for macOS on Apple Silicon; VST3 and app for Windows x64 | R-task | **Partial.** `v0.1.0-alpha.7` is the current prerelease: a `.pkg` and a zip for macOS on Apple Silicon (VST3, AU, app), an installer and a zip for Windows x64 (VST3, app), with checksums. The macOS packages are built and checked by hand on the reference Mac; the Windows ones come from CI. Nobody has run the Windows build. There is no macOS CI. | macOS CI, a Windows run by a person, release candidate packages | S: Windows CI engine and processor tests pass; macOS bundles pass `codesign --verify --deep --strict`, `pluginval` at strictness 5 and `auval`; on 2026-12-11 the VST3 and AU from the build tree passed `pluginval` at strictness 10 without its editor tests, and `auval`; with its editor tests the same VST3 and AU, and the installed alpha.6 and alpha.7 VST3 and AU, passed strictness 10 as well |
| Q6 | Clean install, upgrade and uninstall on both OSes | R-task | **Partial.** On the reference Mac the `v0.1.0-alpha.6` package installed over `v0.1.0-alpha.5`: the installed bundles pass `codesign --verify --deep --strict`, `pluginval` at strictness 10 and `auval`, and a copy of the installed app (same executable), hearing the room through the built-in microphone, sent 2 note-ons and 2 note-offs to its own Dubli port in 10 s; on quit it centred the pitch bend and left no note open. No clean install, no uninstall, nothing on Windows. | Clean install and uninstall on macOS; all three on Windows | S: four macOS upgrades from alpha.3 through alpha.7. The alpha.7 installed executables match the package and zip, pass strict code signature verification and both plugins pass pluginval at strictness 10; the last take through the loopback input went to the installed alpha.5 app (35 note-ons, 35 note-offs) |
| Q7 | Code signing and notarisation | R-task | **Blocked.** This Mac has Apple Development and Apple Distribution identities only. Distributing outside the App Store needs Developer ID Application and Developer ID Installer certificates and a notarytool profile. No Windows signing certificate. | Credentials | None |
| Q8 | Manual host passes: FL Studio on macOS and Windows, Ableton Live with VST3, Logic Pro with AU | R-task | **Missing.** Only FL Studio 2026 is installed on the reference Mac. | Host runs recorded with OS, host version and result | None |

## Blocked checks

These need something this machine or this account does not have.

| Check | Needs |
|---|---|
| Q1 real-voice accuracy | Consented takes through the Scarlett 2i2 at 48 kHz: slow scales across the singer's range, repeated notes on one pitch, slides, quiet and loud phrases, a take with room noise, one with breath noise, a beatbox take with kick, snare and hi-hat, and sustained "a", "e" and "o" vowels |
| Q8 FL Studio on Windows, Q5 Windows run, Q6 Windows install | A Windows x64 machine with FL Studio |
| Q8 Ableton Live | An Ableton Live install (any edition that loads VST3) |
| Q8 Logic Pro | A Logic Pro install |
| Q7 macOS signing | Developer ID Application and Developer ID Installer certificates, and notary credentials. A signature also shows the certificate holder's name in a public release, which is the owner's decision. |
| Q7 Windows signing | A code-signing certificate |
