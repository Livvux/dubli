# Measurements

Engine figures from `dubli_bench` (`cmake --build build --target dubli_bench`,
then `build/tests/dubli_bench`). They use generated, voice-like signals, so
they are tier S evidence in [parity.md](parity.md): useful for spotting
regressions, not proof of real-voice behaviour.

- **CPU:** real-time cost of 20 s of a continuous phrase with vibrato, as a
  percentage of one core.
- **Latency:** from each note's true start in the signal to the end of the
  block whose processing emitted its note-on, over 120 isolated notes from 82
  to 600 Hz. That includes waiting for the block to fill. The audio device's
  own input and output latency comes on top: about 4.4 ms of input latency on
  the reference Scarlett 2i2 at 48 kHz and 64 samples.
- **Missed / Extra:** notes with no note-on, and note-ons that match no note.

## Baseline — `main` at `1a0a795`, 2026-12-06

Apple M5 Pro MacBook Pro, macOS 27.3, Release build. Milliseconds, p50 / p95.
Bands: low < 117 Hz ≤ mid < 234 Hz ≤ high.

| Rate | Block | CPU % | All | Low | Mid | High | Missed | Extra |
|---|---|---|---|---|---|---|---|---|
| 44.1 kHz | 64 | 2.99 | 13.3 / 20.4 | 18.7 / 21.2 | 14.2 / 16.7 | 9.0 / 12.4 | 0 | 0 |
| 44.1 kHz | 128 | 2.94 | 14.1 / 21.5 | 19.7 / 22.5 | 14.7 / 18.2 | 9.9 / 13.9 | 0 | 0 |
| 44.1 kHz | 256 | 3.02 | 15.3 / 23.9 | 21.6 / 24.8 | 16.1 / 21.1 | 11.5 / 15.3 | 0 | 0 |
| 48 kHz | 64 | 3.01 | 12.6 / 19.3 | 18.0 / 20.2 | 13.4 / 15.5 | 8.5 / 11.1 | 0 | 1 |
| 48 kHz | 128 | 2.97 | 12.5 / 19.6 | 18.0 / 20.5 | 13.2 / 15.8 | 8.5 / 11.1 | 0 | 0 |
| 48 kHz | 256 | 3.05 | 13.8 / 21.5 | 19.7 / 22.3 | 14.6 / 18.0 | 10.0 / 13.0 | 0 | 0 |

The one extra note-on at 48 kHz / 64 samples is a second note-on that matches
no new note: a false positive on a generated signal.
