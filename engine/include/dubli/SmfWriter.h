// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "dubli/Types.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace dubli
{

/** Collects MIDI events with their sample positions and writes a format-0
    Standard MIDI File.

    Meant for the standalone recorder; the plugin lets the DAW record. A note
    with no note-off is ended at the last event of the file. */
class SmfWriter
{
public:
    static constexpr int    ticksPerQuarter = 480;
    static constexpr double tempoBpm        = 120.0;

    void clear() noexcept;
    void addEvent (const MidiEvent& event);

    /** Builds the file. Events are sorted by sample position and converted to
        ticks at the given sample rate. */
    std::vector<std::uint8_t> build (double sampleRate) const;

    std::size_t getEventCount() const noexcept { return events.size(); }

private:
    std::vector<MidiEvent> events;
};

} // namespace dubli
