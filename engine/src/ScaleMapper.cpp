// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/ScaleMapper.h"

#include "dubli/ScaleTables.h"

#include <algorithm>
#include <cmath>

namespace dubli
{

namespace
{
// How long an anchored bend listens before it anchors. On the vocadito takes
// 100, 200 and 300 ms left a median 31, 21 and 17 cents of bend on held notes
// with a 30-cent dead zone, against 48 unanchored; 200 ms is the trade against
// a bend sung right after the note starts, which this window ignores.
constexpr double anchorSettleSeconds = 0.2;
/** The note reached by moving `offset` scale steps from `index`, carrying
    octaves as needed. */
int scaleStep (const ScaleDefinition& scale, int root, int index, int offset) noexcept
{
    const auto absolute = index + offset;
    const auto wrapped  = ((absolute % scale.count) + scale.count) % scale.count;
    const auto octaves  = absolute >= 0 ? absolute / scale.count
                                        : -((-absolute + scale.count - 1) / scale.count);

    return root + scale.degrees[wrapped] + 12 * octaves;
}

int positiveMod (int value, int modulus) noexcept
{
    return ((value % modulus) + modulus) % modulus;
}
} // namespace

void ScaleMapper::prepare (double sampleRate, int hopSize)
{
    const auto hopSeconds = static_cast<double> (hopSize > 0 ? hopSize : 128) / sampleRate;
    bendSmoothingCoeff = static_cast<float> (1.0 - std::exp (-hopSeconds / 0.010));
    anchorSettleHops   = std::max (2, static_cast<int> (std::lround (anchorSettleSeconds / hopSeconds)));

    reset();
}

void ScaleMapper::reset() noexcept
{
    heldCount        = 0;
    lastSnappedNote  = -1;
    bendReference    = centreNote;
    smoothedBend     = 0.0f;
    anchorSemitones  = 0.0f;
    anchorSum        = 0.0f;
    anchorHops       = 0;
    lastEmittedBend  = centreBend;
}

int ScaleMapper::snap (float pitch, int previous) const noexcept
{
    const auto scale = getScale (settings.scaleType);
    const auto root  = settings.scaleRoot;

    auto best = 0;
    auto bestDistance = 1.0e9f;

    for (int i = 0; i < scale.count; ++i)
    {
        const auto base = static_cast<float> (root + scale.degrees[i]);
        const auto octave = std::round ((pitch - base) / 12.0f);
        const auto candidate = static_cast<int> (base + 12.0f * octave);
        const auto distance = std::fabs (pitch - static_cast<float> (candidate));

        if (distance < bestDistance)
        {
            bestDistance = distance;
            best = candidate;
        }
    }

    // Hysteresis: keep the previous note unless the new one is clearly closer.
    // The previous note only counts if it is still part of this scale.
    if (previous >= 0 && previous != best)
    {
        const auto previousPitchClass = positiveMod (previous - root, 12);

        auto inScale = false;

        for (int i = 0; i < scale.count; ++i)
            if (scale.degrees[i] == previousPitchClass)
                inScale = true;

        if (inScale)
        {
            const auto previousDistance = std::fabs (pitch - static_cast<float> (previous));

            if (previousDistance <= bestDistance + hysteresisCents / 100.0f)
                return previous;
        }
    }

    return std::clamp (best, 0, 127);
}

int ScaleMapper::buildNotes (int snapped, int* notes) const noexcept
{
    if (settings.noteMode == NoteMode::monophonic)
    {
        notes[0] = std::clamp (snapped, 0, 127);
        return 1;
    }

    const auto scale = getScale (settings.scaleType);
    const auto root  = settings.scaleRoot;
    const auto snappedPitchClass = positiveMod (snapped - root, 12);

    auto index = 0;

    for (int i = 0; i < scale.count; ++i)
        if (scale.degrees[i] == snappedPitchClass)
            index = i;

    int pitchClasses[maxChordNotes] = {};
    auto count = 0;

    if (settings.chordType == ChordType::octave)
    {
        // Root plus the octave above it. Voicing both independently would
        // collapse them onto the same note.
        auto rootNote = scaleStep (scale, root, index, 0);

        while (rootNote < centreNote - 6)
            rootNote += 12;

        while (rootNote > centreNote + 5)
            rootNote -= 12;

        notes[0] = std::clamp (rootNote, 0, 127);
        notes[1] = std::clamp (rootNote + 12, 0, 127);

        return 2;
    }

    switch (settings.chordType)
    {
        case ChordType::triad:
            for (int k = 0; k < 3; ++k)
                pitchClasses[count++] = scaleStep (scale, root, index, k * 2);
            break;

        case ChordType::seventh:
            for (int k = 0; k < 4; ++k)
                pitchClasses[count++] = scaleStep (scale, root, index, k * 2);
            break;

        case ChordType::power:
        default:
            pitchClasses[count++] = scaleStep (scale, root, index, 0);
            pitchClasses[count++] = scaleStep (scale, root, index, 4);
            break;
    }

    // Voice every chord tone in the octave nearest C4, so the inversion stays
    // put instead of jumping around as the voice moves.
    for (int i = 0; i < count; ++i)
    {
        auto note = pitchClasses[i];

        while (note < centreNote - 6)
            note += 12;

        while (note > centreNote + 5)
            note -= 12;

        notes[i] = std::clamp (note, 0, 127);
    }

    std::sort (notes, notes + count);

    return count;
}

int ScaleMapper::appendNoteOn (MidiEvent* out, int maxOut, int count, int note,
                               int velocity, int64_t sampleIndex) const noexcept
{
    if (out == nullptr || count >= maxOut)
        return count;

    out[count].sampleIndex = sampleIndex;
    out[count].status      = static_cast<std::uint8_t> (0x90 | (outChannel - 1));
    out[count].data1       = static_cast<std::uint8_t> (std::clamp (note, 0, 127));
    out[count].data2       = static_cast<std::uint8_t> (std::clamp (velocity, 1, 127));

    return count + 1;
}

int ScaleMapper::appendNoteOff (MidiEvent* out, int maxOut, int count, int note,
                                int64_t sampleIndex) const noexcept
{
    if (out == nullptr || count >= maxOut)
        return count;

    out[count].sampleIndex = sampleIndex;
    out[count].status      = static_cast<std::uint8_t> (0x80 | (outChannel - 1));
    out[count].data1       = static_cast<std::uint8_t> (std::clamp (note, 0, 127));
    out[count].data2       = 0;

    return count + 1;
}

int ScaleMapper::appendBend (MidiEvent* out, int maxOut, int count, int bendValue,
                             int64_t sampleIndex) const noexcept
{
    if (out == nullptr || count >= maxOut)
        return count;

    const auto clamped = std::clamp (bendValue, 0, 16383);

    out[count].sampleIndex = sampleIndex;
    out[count].status      = static_cast<std::uint8_t> (0xE0 | (outChannel - 1));
    out[count].data1       = static_cast<std::uint8_t> (clamped & 0x7F);
    out[count].data2       = static_cast<std::uint8_t> ((clamped >> 7) & 0x7F);

    return count + 1;
}

int ScaleMapper::releaseHeld (MidiEvent* out, int maxOut, int count, int64_t sampleIndex) noexcept
{
    for (int i = 0; i < heldCount; ++i)
        count = appendNoteOff (out, maxOut, count, heldNotes[i], sampleIndex);

    heldCount = 0;

    return count;
}

int ScaleMapper::process (const TrackerEvent& event, MidiEvent* out, int maxOut) noexcept
{
    auto produced = 0;

    switch (event.type)
    {
        case TrackerEvent::Type::noteChange:
        case TrackerEvent::Type::noteOn:
        {
            const auto transposed = event.continuousMidi
                                  + static_cast<float> (settings.transpose)
                                  + 12.0f * static_cast<float> (settings.octaveShift);

            const auto snapped = snap (transposed, lastSnappedNote);

            // A legato move that lands on the note already held (the scale lock
            // maps both pitches to it) is no new note: let the bend follow it.
            if (event.type == TrackerEvent::Type::noteChange && heldCount > 0 && snapped == lastSnappedNote)
                return process ({ TrackerEvent::Type::pitchUpdate, event.sampleIndex, event.continuousMidi,
                                  event.rmsDb, 0 }, out, maxOut);

            // Anything still held from a previous note must go first.
            produced = releaseHeld (out, maxOut, produced, event.sampleIndex);

            lastSnappedNote = snapped;

            int notes[maxChordNotes] = {};
            const auto noteCount = buildNotes (snapped, notes);

            // The bend is measured against the emitted note carrying the root's
            // pitch class, so it stays meaningful in chord mode too.
            bendReference = notes[0];

            for (int i = 0; i < noteCount; ++i)
                if (positiveMod (notes[i], 12) == positiveMod (snapped, 12))
                    bendReference = notes[i];

            // Start every note from a centred bend. An anchored bend treats
            // where the voice settled as the note's centre, so a singer who
            // sits a little off the grid sends no bend until they move.
            smoothedBend    = 0.0f;
            anchorSemitones = 0.0f;
            anchorSum       = 0.0f;
            anchorHops      = 0;

            if (lastEmittedBend != centreBend)
            {
                produced = appendBend (out, maxOut, produced, centreBend, event.sampleIndex);
                lastEmittedBend = centreBend;
            }

            // Only now, with the old notes ended and their bend recentred on
            // their own channel, may a new MIDI channel take effect.
            outChannel   = std::clamp (settings.midiChannel, 1, 16);
            heldShift    = settings.transpose + 12 * settings.octaveShift;
            heldVelocity = event.velocity;

            for (int i = 0; i < noteCount; ++i)
            {
                produced = appendNoteOn (out, maxOut, produced, notes[i], event.velocity, event.sampleIndex);
                heldNotes[heldCount++] = notes[i];
            }
            break;
        }

        case TrackerEvent::Type::noteOff:
            produced = releaseHeld (out, maxOut, produced, event.sampleIndex);
            lastSnappedNote = -1;
            break;

        case TrackerEvent::Type::pitchUpdate:
        {
            // A new octave or transpose while a note is held moves the note,
            // rather than bending the old one towards the new pitch.
            if (heldCount > 0 && settings.transpose + 12 * settings.octaveShift != heldShift)
            {
                heldShift = settings.transpose + 12 * settings.octaveShift;
                return process ({ TrackerEvent::Type::noteChange, event.sampleIndex, event.continuousMidi,
                                  event.rmsDb, heldVelocity }, out, maxOut);
            }

            if (settings.bendRangeSemitones <= 0 || heldCount == 0)
                break;

            const auto transposed = event.continuousMidi
                                  + static_cast<float> (settings.transpose)
                                  + 12.0f * static_cast<float> (settings.octaveShift);

            const auto deviation = transposed - static_cast<float> (bendReference);

            // An anchored bend first learns where the voice settles, at centre,
            // so the scoop into the note is not mistaken for its pitch.
            if (settings.bendAnchor && anchorHops < anchorSettleHops)
            {
                // Only the second half counts: the first is usually the scoop.
                if (++anchorHops > anchorSettleHops / 2)
                {
                    anchorSum += deviation;
                    anchorSemitones = anchorSum / static_cast<float> (anchorHops - anchorSettleHops / 2);
                }
            }

            auto target = settings.bendAnchor && anchorHops < anchorSettleHops ? 0.0f : deviation - anchorSemitones;

            if (std::fabs (target) * 100.0f < settings.bendDeadZoneCents)
                target = 0.0f;

            target = std::clamp (target,
                                 -static_cast<float> (settings.bendRangeSemitones),
                                  static_cast<float> (settings.bendRangeSemitones));

            smoothedBend += (target - smoothedBend) * bendSmoothingCoeff;

            const auto normalised = smoothedBend / static_cast<float> (settings.bendRangeSemitones);
            const auto bendValue = std::clamp (centreBend + static_cast<int> (std::lround (normalised * 8191.0f)),
                                               0, 16383);

            if (bendValue != lastEmittedBend)
            {
                produced = appendBend (out, maxOut, produced, bendValue, event.sampleIndex);
                lastEmittedBend = bendValue;
            }
            break;
        }
    }

    return produced;
}

int ScaleMapper::flush (MidiEvent* out, int maxOut) noexcept
{
    auto produced = releaseHeld (out, maxOut, 0, 0);

    // reset() forgets the bend, so the synth must hear it go back to centre.
    if (lastEmittedBend != centreBend)
        produced = appendBend (out, maxOut, produced, centreBend, 0);

    reset();
    return produced;
}

} // namespace dubli
