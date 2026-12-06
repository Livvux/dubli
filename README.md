# Dubli

Open-source voice-to-MIDI: sing or play a monophonic line into an audio
interface and get MIDI notes in real time. A local, low-latency alternative to
Vochlea Dubler 2, built as a VST3/AU plugin and a standalone app for macOS and
Windows.

Licensed under the **AGPL-3.0** — see [LICENSE](LICENSE). That licence is a
consequence of building on JUCE, whose modules are AGPLv3 or commercially
licensed.

## Plugin demo

![Dubli's pitch wheel and keyboard highlighting notes from a simulated melody](docs/media/dubli-vst-demo.gif)

[Open the full-resolution MP4](docs/media/dubli-vst-demo.mp4) · 9.6 seconds, no audio. The clip shows the plugin interface with simulated input, not a DAW recording.

## Status

Milestones M0 to M3 are built. The first release, `v0.1.0-alpha.1`, is a
macOS Apple Silicon prerelease.

| Milestone | State |
|---|---|
| M0 — spike | Done. JUCE 9.0.6 builds here, a WebView UI works inside the editor, and the device surface is measured. |
| M1 — engine | Done. 135 tests, 1171 assertions; no allocation in the audio callback; about 3% of one core. |
| M2 — shells | Done. VST3, AU and a standalone app. `pluginval` and `auval` both pass. |
| M3 — interface | Done. Six Playwright tests, and the handshake against the real backend is verified. |
| M4 — release | In progress: `v0.1.0-alpha.1` is published for macOS (Apple Silicon). CI, installers and Windows are still missing. |

Known gaps, in the order they matter:

- **Windows has never been run.** Everything is built and tested on macOS only.
  The CI matrix in M4 is what will verify Windows.
- **The engine has only ever seen synthetic signals.** Detection thresholds are
  tuned against generated tones, not a human voice.
- **The plugin has not been loaded in a DAW by a person.** It passes both
  validators and runs as a standalone app, but nobody has played it yet.
- **No CI, no installers, no signed builds.** The alpha download is ad-hoc
  signed and not notarised, so macOS asks you to allow it on first open.

- Design: [`docs/superpowers/specs/2026-12-03-dubli-design.md`](docs/superpowers/specs/2026-12-03-dubli-design.md)
- Plan and progress: [`docs/superpowers/plans/2026-12-03-dubli-v1-plan.md`](docs/superpowers/plans/2026-12-03-dubli-v1-plan.md)

## Download

The prerelease is on the [releases page](https://github.com/Livvux/dubli/releases).
It contains the VST3 plugin, the AU plugin and the standalone app for macOS on
Apple Silicon. Unzip it and move the bundles into place:

| Bundle | Destination |
|---|---|
| `Dubli.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| `Dubli.component` | `~/Library/Audio/Plug-Ins/Components/` |
| `Dubli.app` | `/Applications` |

Because the build is not signed with a developer certificate, macOS quarantines
it after download. Remove the quarantine before your DAW will load it:

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Dubli.vst3
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Dubli.component
xattr -dr com.apple.quarantine /Applications/Dubli.app
```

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

## Layout

```
engine/include/dubli/   public headers
engine/src/             implementation
plugin/                 VST3 and AU plugin
app/                    standalone app
ui/                     the interface (React + TypeScript)
tests/                  unit tests, fixtures, benchmark
docs/                   design spec and implementation plan
```
