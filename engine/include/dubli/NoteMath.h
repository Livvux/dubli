// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

namespace dubli
{

inline constexpr float referenceA4Hz   = 440.0f;
inline constexpr int   referenceA4Midi = 69;

/** Fractional MIDI note number to frequency in Hz. */
float midiToHz (float midi) noexcept;

/** Frequency in Hz to a fractional MIDI note number. Returns -1 for hz <= 0. */
float hzToMidi (float hz) noexcept;

/** Pitch difference in cents, 1200 * log2 (hzA / hzB). Returns 0 if either is <= 0. */
float centsBetween (float hzA, float hzB) noexcept;

/** Pitch difference in cents between two fractional MIDI note numbers. */
float centsBetweenMidi (float midiA, float midiB) noexcept;

/** Nearest MIDI note number, clamped to 0..127. */
int roundMidi (float midi) noexcept;

/** Writes a note name such as "C#4" into out. Needs at least 5 bytes. */
void noteName (int midi, char* out, int outSize) noexcept;

} // namespace dubli
