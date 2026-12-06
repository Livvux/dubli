// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/SmfWriter.h"

#include <algorithm>
#include <cmath>

namespace dubli
{

namespace
{
void appendUint16 (std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back (static_cast<std::uint8_t> ((value >> 8) & 0xFF));
    out.push_back (static_cast<std::uint8_t> (value & 0xFF));
}

void appendUint32 (std::vector<std::uint8_t>& out, std::uint32_t value)
{
    out.push_back (static_cast<std::uint8_t> ((value >> 24) & 0xFF));
    out.push_back (static_cast<std::uint8_t> ((value >> 16) & 0xFF));
    out.push_back (static_cast<std::uint8_t> ((value >> 8) & 0xFF));
    out.push_back (static_cast<std::uint8_t> (value & 0xFF));
}

void appendAscii (std::vector<std::uint8_t>& out, const char* text)
{
    for (const char* c = text; *c != '\0'; ++c)
        out.push_back (static_cast<std::uint8_t> (*c));
}

/** Standard MIDI variable-length quantity, most significant group first. */
void appendVarLen (std::vector<std::uint8_t>& out, std::uint32_t value)
{
    std::uint8_t bytes[5];
    auto count = 0;

    bytes[count++] = static_cast<std::uint8_t> (value & 0x7F);

    while ((value >>= 7) != 0)
        bytes[count++] = static_cast<std::uint8_t> ((value & 0x7F) | 0x80);

    for (auto i = count - 1; i >= 0; --i)
        out.push_back (bytes[i]);
}
} // namespace

void SmfWriter::clear() noexcept
{
    events.clear();
}

void SmfWriter::addEvent (const MidiEvent& event)
{
    events.push_back (event);
}

std::vector<std::uint8_t> SmfWriter::build (double sampleRate) const
{
    auto sorted = events;

    std::stable_sort (sorted.begin(), sorted.end(),
                      [] (const MidiEvent& a, const MidiEvent& b)
                      {
                          return a.sampleIndex < b.sampleIndex;
                      });

    const auto ticksPerSecond = static_cast<double> (ticksPerQuarter) * tempoBpm / 60.0;

    std::vector<std::uint8_t> track;

    long long previousTicks = 0;
    bool sounding[16][128] = {};

    for (const auto& event : sorted)
    {
        const auto type = event.status & 0xF0;

        if (type == 0x90 || type == 0x80)
            sounding[event.status & 0x0F][event.data1 & 0x7F] = type == 0x90 && event.data2 > 0;

        const auto seconds = static_cast<double> (event.sampleIndex) / sampleRate;
        const auto ticks   = static_cast<long long> (std::llround (seconds * ticksPerSecond));
        const auto delta   = std::max (0LL, ticks - previousTicks);

        previousTicks = ticks;

        appendVarLen (track, static_cast<std::uint32_t> (delta));
        track.push_back (event.status);
        track.push_back (static_cast<std::uint8_t> (event.data1 & 0x7F));
        track.push_back (static_cast<std::uint8_t> (event.data2 & 0x7F));
    }

    // A take stopped in the middle of a note would leave it open in the file.
    // shortcut: it ends at the take's last event, not when recording stopped; pass the stop position in if that gap ever shows.
    for (int channel = 0; channel < 16; ++channel)
    {
        for (int note = 0; note < 128; ++note)
        {
            if (! sounding[channel][note])
                continue;

            appendVarLen (track, 0);
            track.push_back (static_cast<std::uint8_t> (0x80 | channel));
            track.push_back (static_cast<std::uint8_t> (note));
            track.push_back (0);
        }
    }

    // End of track.
    appendVarLen (track, 0);
    track.push_back (0xFF);
    track.push_back (0x2F);
    track.push_back (0x00);

    std::vector<std::uint8_t> file;
    file.reserve (22 + track.size());

    appendAscii (file, "MThd");
    appendUint32 (file, 6);
    appendUint16 (file, 0);   // format 0
    appendUint16 (file, 1);   // one track
    appendUint16 (file, static_cast<std::uint16_t> (ticksPerQuarter));

    appendAscii (file, "MTrk");
    appendUint32 (file, static_cast<std::uint32_t> (track.size()));
    file.insert (file.end(), track.begin(), track.end());

    return file;
}

} // namespace dubli
