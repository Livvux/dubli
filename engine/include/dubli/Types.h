// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <cstdint>

namespace dubli
{

/** One pitch estimate produced by a PitchEstimator for one analysis hop. */
struct PitchEstimate
{
    float   f0Hz        = 0.0f;     ///< 0 when no pitch was found
    float   confidence  = 0.0f;     ///< 0..1
    float   rmsDb       = -100.0f;  ///< level of the analysed window
    int64_t sampleIndex = 0;        ///< sample position at the END of the window
};

/** Everything the note tracker needs to know about one hop. */
struct HopFrame
{
    int64_t sampleIndex   = 0;
    float   f0Hz          = 0.0f;
    float   confidence    = 0.0f;
    float   rmsDb         = -100.0f;
    float   levelDb       = -100.0f;   ///< 10 ms input level, the same span at every pitch
    bool    gateOpen      = false;
    bool    onset         = false;
    float   onsetStrength = 0.0f;
};

/** A raw MIDI message with the sample position it belongs to. */
struct MidiEvent
{
    int64_t sampleIndex = 0;
    std::uint8_t status = 0;
    std::uint8_t data1  = 0;
    std::uint8_t data2  = 0;
};

class MidiEventSink
{
public:
    virtual ~MidiEventSink() = default;
    virtual void handle (const MidiEvent& event) = 0;
};

enum class LatencyMode  { low, balanced, stable };
enum class NoteMode     { monophonic, chords };
enum class ChordType    { triad, seventh, power, octave };
enum class LegatoMode   { retrigger, bend, off };
enum class VelocityMode { fromLevel, fixed };

enum class ScaleType
{
    chromatic,
    major,
    minor,
    dorian,
    phrygian,
    lydian,
    mixolydian,
    locrian,
    harmonicMinor,
    melodicMinor,
    majorPentatonic,
    minorPentatonic,
    blues
};

enum class TrackerState { idle, pending, sounding, releasing };

} // namespace dubli
