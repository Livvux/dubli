// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "dubli/EngineParams.h"
#include "dubli/NoteTracker.h"
#include "dubli/Types.h"

namespace dubli
{

/** Turns tracker events into MIDI messages.

    Applies transpose and octave shift, snaps to the chosen scale with a
    hysteresis band, optionally builds a chord on the snapped degree, and turns
    the remaining pitch deviation into pitch bend. */
class ScaleMapper
{
public:
    static constexpr int   maxChordNotes   = 4;
    static constexpr int   centreNote      = 60;    ///< chords are voiced around C4
    static constexpr int   centreBend      = 8192;  ///< 14-bit pitch bend centre
    static constexpr float hysteresisCents = 15.0f;

    struct Settings
    {
        NoteMode  noteMode           = NoteMode::monophonic;
        ChordType chordType          = ChordType::triad;
        int       scaleRoot          = 0;
        ScaleType scaleType          = ScaleType::minor;
        int       octaveShift        = 0;
        int       transpose          = 0;
        int       midiChannel        = 1;
        int       bendRangeSemitones = 2;
        float     bendDeadZoneCents  = 8.0f;
        bool      bendAnchor         = false;
    };

    void prepare (double sampleRate, int hopSize);
    void setSettings (const Settings& newSettings) noexcept { settings = newSettings; }
    void reset() noexcept;

    /** Maps one tracker event to MIDI messages. Returns how many were written. */
    int process (const TrackerEvent& event, MidiEvent* out, int maxOut) noexcept;

    /** Releases any held notes and recentres a held bend. Returns how many
        messages were written. */
    int flush (MidiEvent* out, int maxOut) noexcept;

    int getHeldNoteCount() const noexcept { return heldCount; }

    /** The notes currently sounding, most recently emitted first. */
    const int* getHeldNotes() const noexcept { return heldNotes; }

    /** Current smoothed pitch bend in semitones. */
    float getCurrentBendSemitones() const noexcept { return smoothedBend; }

private:
    int  snap (float pitch, int previous) const noexcept;
    int  buildNotes (int snapped, int* notes) const noexcept;
    int  appendNoteOn (MidiEvent* out, int maxOut, int count, int note, int velocity,
                       int64_t sampleIndex) const noexcept;
    int  appendNoteOff (MidiEvent* out, int maxOut, int count, int note,
                        int64_t sampleIndex) const noexcept;
    int  appendBend (MidiEvent* out, int maxOut, int count, int bendValue,
                     int64_t sampleIndex) const noexcept;
    int  releaseHeld (MidiEvent* out, int maxOut, int count, int64_t sampleIndex) noexcept;

    Settings settings;

    float bendSmoothingCoeff = 0.0f;

    int heldNotes[maxChordNotes] = {};
    int heldCount = 0;

    int   lastSnappedNote = -1;
    int   bendReference   = 60;
    float smoothedBend    = 0.0f;
    float anchorSemitones = 0.0f;   ///< where the voice settled against the held note
    float anchorSum       = 0.0f;
    int   anchorHops      = 0;
    int   anchorSettleHops = 1;
    int   lastEmittedBend = centreBend;
    int   outChannel      = 1;   ///< the channel the held notes and their bend live on
    int   heldShift       = 0;   ///< transpose plus octave shift when the held notes began
    int   heldVelocity    = 100;
};

} // namespace dubli
