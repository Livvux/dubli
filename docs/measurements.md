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

This is real voice, but not the maintainer's consented takes through the Scarlett, so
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

All 40 takes, 64-sample blocks. "Off" is the median note-off delay against
the annotated note end.

| Engine | Bend | Notes (ref 2237) | Note F1 | Onset F1 | False/min | Right note | From silence | Legato | Off |
|---|---|---|---|---|---|---|---|---|---|
| `main` `acf4a54` | 2 (default) | 3168 | 22.5 | 59.1 | 115 | 39.7 % | 6.8 ms | 18.8 ms | 41.9 ms |
| `main` `acf4a54` | 0 | 7790 | 29.4 | 42.3 | 416 | 69.8 % | 6.8 ms | 6.3 ms | −10.3 ms |
| This change | 2 (default) or 0 | 4873 | 29.5 | 54.3 | 216 | 68.5 % | 6.2 ms | 16.6 ms | 30.8 ms |
| This change, Stable mode | 2 | 4190 | 31.1 | 61.0 | 164 | 71.1 % | 27.8 ms | 21.5 ms | 33.5 ms |
| This change, perfect F0 | 2 | 4019 | 40.1 | 63.0 | 151 | 69.5 % | — | — | — |

- **Default bend of 2:** the old tracker never changed the MIDI note for a
  step of two semitones or less and left the pitch to the bend, so the note
  number was wrong 60 % of the time. Now the note changes; the price is more
  note-ons, so false notes rise from 115 to 216 per minute and onset F1 falls
  from 59.1 to 54.3.
- **Against the old tracker without bend:** note F1 and right note are level
  (29.4 → 29.5, 69.8 → 68.5 %), false notes fall by 48 % and fragments under
  50 ms from 4554 to 1641. Notes still fragment, just less.
- **"da-da":** 114 of 261 notes sung again on the same pitch are found (93
  without the level re-attack, 51 with the old tracker at bend 2), for 7 more
  false notes per minute.
- **Release:** a dropout now has to last 16 ms instead of 8 ms before the note
  ends.
- **Holdout singers alone, default bend:** note F1 20.6 → 27.6, right note
  40.8 → 65.3 %.
- **Annotator 2 as the reference:** note F1 20.0 → 25.4, right note
  39.7 → 67.5 % at the default bend.
- **Other settings:** block 512 is within 0.6 points. With the key set to the
  take's best-fitting major or minor key, note F1 is 30.4 and right note
  64.5 % (was 26.5 and 48.7 %).
- **Perfect F0** feeds the annotated pitch through the same tracker: even a
  flawless estimator would score note F1 about 40, against the human 71. Note
  formation, not pitch estimation, is where most of the error is.
- **Known limit:** vibrato whose swing reaches more than 70 cents from the
  note (for example sung 40 cents sharp with 40 cents of vibrato) changes the
  note at the peaks.
- `dubli_bench` latency is unchanged in every rate and block size above; CPU
  3.6–3.9 % of one core on the same machine.

### Where the false notes come from

Every note-on that no annotated onset accounts for (2943, 216 per minute),
sorted by where it falls in the annotated note it lands in:

| Where | Share | What it is |
|---|---|---|
| First 150 ms of a note | 56 % | The engine named a note while the voice was still sliding into pitch or sounding a consonant, then corrected it. 35 % are the correction itself, the right note arriving late. |
| Just before or after a note | 13 % | Early or late starts outside the 50 ms window |
| Middle of a note | 15 % | Fragments: vibrato and wavering intonation |
| Last 100 ms of a note | 12 % | The glide into the next note |
| In silence | 4 % | Breath and noise |

Only 429 of the 2237 annotated notes start on time with the right note and
nothing else; 754 start with one or two wrong notes before the right one.

Waiting longer before a note starts trades this against latency. Dev singers,
start tolerance and settling time varied, everything else as shipped; the
latency is over all takes:

| Start needs | From silence | False/min | Note F1 | Right note |
|---|---|---|---|---|
| 2 hops within 70 cents (shipped) | 6.2 ms | 201 | 31.3 | 71.4 % |
| 2 hops within 16 cents | 8.9 ms | 189 | 32.3 | — |
| 4 hops | 15.1 ms | 172 | 33.2 | 72.9 % |
| 8 hops | 30.7 ms | 146 | 33.3 | 74.0 % |
| 14 hops within 30 cents | 69.8 ms | 117 | 18.7 | 69.7 % |

No setting removes the wrong first notes at the shipped latency, so the
tracker is unchanged in `v0.1.0-alpha.4`.

### One take of your own

`build/tests/dubli_accuracy <take.wav>` prints the notes the engine forms from
a 16-bit WAV file, for takes whose notes are known by design: the same note
sung again ("da-da"), semitone steps sung legato, one slow slide, one long note
with vibrato.

## The app on a real device — 2026-12-06

The release app on the reference Mac, Scarlett 2i2 at 48 kHz and 64 samples,
default settings (C minor, bend 2). vocadito take 3 (21.7 s) was played into
the interface's loopback input, so the audio went through CoreAudio and the
app's real-time path but not through a microphone or a converter.

| | Notes | Pitch bends | Left open | Malformed |
|---|---|---|---|---|
| Virtual CoreMIDI port | 84 | 5120 | 0 | 0 |
| Saved `.mid` take | 84 | 5120 | 0 | 0 |
| `dubli_accuracy` on the file (chromatic, 44.1 kHz) | 86 | — | — | — |

60 of the 84 live note starts fall within 15 ms of a start in the offline run;
the rest differ because the app snapped to C minor and resampled the take.
This says the app does what the engine does. It is not a latency figure and
not tier V.
