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

## Note accuracy on real singing — vocadito, 2026-12-06

`dubli_accuracy` (`cmake --build build --target dubli_accuracy`, then
`build/tests/dubli_accuracy <vocadito folder> [--bend n] [--block n] [--key] [--stable] [--oracle-f0]`)
runs the real engine block by block over the
[vocadito](https://zenodo.org/records/5578807) dataset (Bittner et al. 2021,
CC BY 4.0): 40 solo a cappella takes by 29 singers, 44.1 kHz, with human note
annotations. The dataset is not in this repo. Each take is peak-normalised to
−6 dBFS and run chromatic, monophonic, defaults otherwise, scored against
annotator 1.

This is real voice, but not Lucas's consented takes through the Scarlett, so
it is not the Q1 gate in [parity.md](parity.md), and there is no Dubler 2
figure to compare with.

- **Note F1:** onset within 50 ms and the MIDI note within half a semitone of
  the annotated pitch. **False/min:** note-ons no reference onset accounts for.
- **Right note:** share of annotated note time, every 10 ms, during which the
  engine holds the annotated note (median detection delay removed).
- **From silence / legato:** median note-on delay for notes that start after a
  gap, and for note changes inside a phrase.
- Annotator 2 against annotator 1 scores note F1 71.1, right note 87.0: the
  human ceiling. Rounding the annotated F0 frame by frame scores right note
  70.5, because these singers sit up to 50 cents off the semitone grid.
- Odd-numbered singers were the dev set for tuning. A few early sweeps read
  the combined figure, so the holdout is not strictly clean.

All 40 takes, 64-sample blocks:

| Engine | Bend | Notes (ref 2237) | Note F1 | Onset F1 | False/min | Right note | From silence | Legato |
|---|---|---|---|---|---|---|---|---|
| `main` `acf4a54` | 2 (default) | 3168 | 22.5 | 59.1 | 115 | 39.7 % | 6.8 ms | 18.8 ms |
| `main` `acf4a54` | 0 | 7790 | 29.4 | 42.3 | 416 | 69.8 % | 6.8 ms | 6.3 ms |
| This change | 2 (default) or 0 | 5155 | 28.2 | 52.0 | 237 | 68.3 % | 6.2 ms | 17.4 ms |
| This change, Stable mode | 2 | 4355 | 30.3 | 59.5 | 176 | 70.6 % | 27.8 ms | 21.0 ms |
| This change, perfect F0 | 2 | 4040 | 39.9 | 62.5 | 153 | 69.6 % | — | — |

- With the default bend range of 2 the old tracker never changed note for a
  step of two semitones or less, so it held the wrong note 60 % of the time.
- Against the old tracker without bend, this change halves the short
  fragments and cuts false notes by 43 %, for 1.2 points of note F1 and
  1.5 points of right note. Most of that price is the "da-da" re-attack, which
  finds 113 of 261 notes sung again on the same pitch (was 51 with bend 2).
- Holdout singers alone: note F1 20.6 → 26.5, right note 40.8 → 65.0 at the
  default bend; false notes 459 → 251 per minute against the old tracker
  without bend.
- Block 512 gives the same figures within 0.2 points. With the key set to the
  take's best-fitting major or minor key, right note is 64.4 % (was 48.7 %).
- "Perfect F0" feeds the annotated pitch through the same tracker: with a
  flawless estimator note F1 would be about 40, still far from the human 71.
  Note formation, not pitch estimation, is where the remaining error is.
- `dubli_bench` latency is unchanged in every rate and block size above; CPU
  3.6–3.9 % of one core on the same machine.
