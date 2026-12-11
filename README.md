# Dubli

Open-source voice-to-MIDI: sing or play a monophonic line into an audio
interface and get MIDI notes in real time. A local, low-latency alternative to
Vochlea Dubler 2, built as a VST3/AU plugin and a standalone app for macOS and
Windows.

Licensed under the **AGPL-3.0** — see [LICENSE](LICENSE). That licence is a
consequence of building on JUCE, whose modules are AGPLv3 or commercially
licensed.

[Try Dubli in your browser](https://dubli.app/live/) · [Download the latest builds](https://github.com/Livvux/dubli/releases)

## In this version

- The dial shows your sung note and its tuning in cents in mint. The large
  label and rose keys show the MIDI output, including every note of a chord.
  The graph compares the last five seconds of input and output.
- To find a key, open **Scale**, click **Listen**, sing a phrase with at
  least four different notes and click **Show matches**. Pick a major or
  minor key to apply it. The suggestions use the input before scale lock.
  Short phrases can fit several keys.
- The standalone app offers audio output, sample rate and buffer size in
  **Settings**. The app and browser show elapsed time while recording.
  Stop the recording to save a MIDI file.

## Plugin demo

![Dubli's pitch wheel and keyboard highlighting notes from a simulated melody](docs/media/dubli-vst-demo.gif)

[Open the full-resolution MP4](docs/media/dubli-vst-demo.mp4) · 9.6 seconds, no audio. The clip shows the plugin interface with simulated input, not a DAW recording.

## Standalone app

![Dubli's standalone app: audio input, pitch wheel, keyboard and transport](docs/dubli-interface.png)

The standalone view above uses simulated input. The app owns the audio device, the input
channel and the MIDI output port. On macOS it creates its own MIDI port named
*Dubli*, so a DAW on the same Mac lists Dubli as a MIDI input; on Windows, send
to a loopback port such as [loopMIDI](https://www.tobias-erichsen.de/software/loopmidi.html).
Inside a DAW the plugin shows the same interface without the device panel.

## Status

Milestones M0 to M3 are built. The current prerelease, `v0.1.0-alpha.7`, ships
installers for macOS on Apple Silicon and for Windows on x64.

| Milestone | State |
|---|---|
| M0 — spike | Done. JUCE 9.0.6 builds here, a WebView UI works inside the editor, and the device surface is measured. |
| M1 — engine | Done. 162 tests, 1276 assertions; no allocation in the audio callback; about 4% of one core. |
| M2 — shells | Done. VST3, AU and a standalone app. `pluginval` and `auval` both pass. |
| M3 — interface | Done. 34 interface tests and five browser audio tests, and the handshake against the real backend is verified. |
| M4 — release | In progress: per-user installers for macOS and Windows, and a Windows CI workflow. Signed builds and an Intel Mac build are still missing. |

Known gaps, in the order they matter:

- **Windows is built but has never been run.** The Windows CI job compiles the
  VST3 plugin and the standalone app and runs the engine's tests, which
  pass. Nobody has launched the plugin or the app on Windows.
- **Note detection is rough on real singing.** On the public vocadito dataset
  the engine holds the right MIDI note 68.5 % of the time (two human
  annotators agree 87 %) and adds 216 note-ons per minute that no sung note
  accounts for, most of them a wrong first note while the voice is still
  sliding into pitch. Nobody has compared it with Dubler 2, and the maintainer's
  own takes through a microphone are still to be measured. Figures:
  [`docs/measurements.md`](docs/measurements.md).
- **The plugin has not been loaded in a DAW by a person.** It passes both
  validators and runs as a standalone app, but nobody has played it yet.
- **No signed builds.** Both installers are unsigned, so macOS shows a
  Gatekeeper warning and Windows a SmartScreen warning on first run.

- Design: [`docs/superpowers/specs/2026-12-03-dubli-design.md`](docs/superpowers/specs/2026-12-03-dubli-design.md)
- Plan and progress: [`docs/superpowers/plans/2026-12-03-dubli-v1-plan.md`](docs/superpowers/plans/2026-12-03-dubli-v1-plan.md)

## Download

Installers and plain archives are on the [releases page](https://github.com/Livvux/dubli/releases).

| File | Platform | Contents |
|---|---|---|
| `Dubli-0.1.0-alpha.7-macos-arm64.pkg` | macOS, Apple Silicon | Installer: VST3, AU and the app |
| `Dubli-0.1.0-alpha.7-windows-x64-setup.exe` | Windows, x64 | Installer: VST3 and the app |
| `Dubli-0.1.0-alpha.7-macos-arm64.zip` | macOS, Apple Silicon | The same bundles, to install by hand |
| `Dubli-0.1.0-alpha.7-windows-x64.zip` | Windows, x64 | The same binaries, to install by hand |

Both installers install for the current user only, so no administrator prompt
appears. They put the bundles here:

| Bundle | macOS | Windows |
|---|---|---|
| VST3 plugin | `~/Library/Audio/Plug-Ins/VST3/Dubli.vst3` | `%LOCALAPPDATA%\Programs\Common\VST3\Dubli.vst3` |
| AU plugin | `~/Library/Audio/Plug-Ins/Components/Dubli.component` | not built on Windows |
| Standalone app | `~/Applications/Dubli.app` | `%LOCALAPPDATA%\Programs\Dubli\Dubli.exe` |

### Unsigned downloads

macOS quarantines what you download. Clear the quarantine on the installer
before you open it, and on the installed bundles if your DAW still refuses
them:

```sh
xattr -dr com.apple.quarantine Dubli-0.1.0-alpha.7-macos-arm64.pkg
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Dubli.vst3
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Dubli.component
xattr -dr com.apple.quarantine ~/Applications/Dubli.app
```

On Windows, SmartScreen asks before running the unsigned installer: choose
**More info**, then **Run anyway**. The Windows build links the Microsoft C
runtime dynamically, so a current Visual C++ Redistributable (x64) has to be
installed; most machines that run a DAW already have it.

## Building

The engine has no JUCE dependency, so it builds in seconds and its tests run
without a DAW or an audio device.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

The real-time budget check:

```sh
./build/tests/dubli_bench --seconds 20
```

### The plugin and the app

These need JUCE 9 (fetched by CMake, pinned to 9.0.6) and Node.js for the
interface. Install the interface's dependencies once:

```sh
cd ui && npm install
```

Then configure and build as above. The interface is rebuilt and embedded
automatically. To build only the engine and its tests, configure with
`-DDUBLI_BUILD_PLUGIN=OFF`.

### The interface on its own

The interface runs in an ordinary browser against a mock backend, which is the
fastest way to work on it:

```sh
cd ui
npm run dev        # development server with hot reload
npm run build      # type-check and produce the single embedded page
npm test           # Playwright smoke tests
```

## In the browser

The same engine also runs in a web page, with nothing to install: the C++
engine is compiled to WebAssembly and runs in an AudioWorklet, with the same
interface on top. It listens to the microphone, sends MIDI through Web MIDI and
records takes to a MIDI file.

- **Browsers:** Chrome, Edge and Firefox send MIDI. Safari has no Web MIDI, so
  there it detects, plays the monitor synth and records, but cannot reach a DAW.
- **Getting MIDI into a DAW:** a web page cannot create a MIDI port of its own,
  so it sends to one the system already has. On macOS, open Audio MIDI Setup,
  show the MIDI Studio, open the IAC Driver and tick *Device is online*. On
  Windows, install [loopMIDI](https://www.tobias-erichsen.de/software/loopmidi.html)
  and add a port. Pick that port as Dubli's MIDI output and as the MIDI input of
  a track in the DAW.
- **Differences from the app:** the browser sets the sample rate and processes
  128-sample blocks; the input pass-through starts off on the first visit,
  because laptop speakers feed back into the microphone; presets and settings
  are kept in the browser.

Build it with [Emscripten](https://emscripten.org) and Node.js:

```sh
emcmake cmake -S . -B build-wasm -DDUBLI_BUILD_PLUGIN=OFF
cmake --build build-wasm --target dubli_web    # writes ui/src/web/generated/dubli.wasm
cd ui
npm run build:web                              # static site in ui/dist-web
npm run test:web                               # Playwright, fake microphone, Web MIDI
```

`web/parity.sh` renders an audio file through the real plugin processor and
through the WebAssembly build with several settings and requires identical
MIDI. It needs `dubli_render` from a native build and ffmpeg:

```sh
cmake --build build --target dubli_render
web/parity.sh build voice.wav
```

## Layout

```
engine/include/dubli/   public headers
engine/src/             implementation
plugin/                 VST3 and AU plugin
app/                    standalone app
ui/                     the interface (React + TypeScript)
web/                    the engine's WebAssembly build and its parity check
tests/                  unit tests, fixtures, benchmark
installer/macos/        script that builds the per-user .pkg
installer/windows/      Inno Setup script for the per-user .exe installer
.github/workflows/      Windows build: engine tests, VST3, app and installer
docs/                   design spec, plan, screenshots and the demo clip
```

The macOS installer is built from the artefacts in `build/`:

```sh
installer/macos/build-pkg.sh 0.1.0-alpha.7
```

The Windows installer is built by the `Windows` workflow, which also runs the
engine tests on Windows. Run it from the Actions tab and give it the version to
put in the file names.
