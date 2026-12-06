// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/SmfWriter.h"

#include <cmath>
#include <cstdint>
#include <vector>

using namespace dubli;

namespace
{
constexpr double sampleRate = 48000.0;

struct ParsedFile
{
    int division = 0;
    std::vector<MidiEvent> events;   // sampleIndex holds absolute ticks
};

std::uint32_t readUint32 (const std::vector<std::uint8_t>& bytes, std::size_t offset)
{
    return (static_cast<std::uint32_t> (bytes[offset]) << 24)
         | (static_cast<std::uint32_t> (bytes[offset + 1]) << 16)
         | (static_cast<std::uint32_t> (bytes[offset + 2]) << 8)
         | static_cast<std::uint32_t> (bytes[offset + 3]);
}

std::uint16_t readUint16 (const std::vector<std::uint8_t>& bytes, std::size_t offset)
{
    return static_cast<std::uint16_t> ((bytes[offset] << 8) | bytes[offset + 1]);
}

ParsedFile parse (const std::vector<std::uint8_t>& bytes)
{
    ParsedFile parsed;

    parsed.division = readUint16 (bytes, 12);

    const auto trackLength = readUint32 (bytes, 18);
    const auto end = 22 + trackLength;

    auto pos = static_cast<std::size_t> (22);
    long long absoluteTicks = 0;

    while (pos < end)
    {
        std::uint32_t delta = 0;

        while (pos < end)
        {
            const auto b = bytes[pos++];
            delta = (delta << 7) | (b & 0x7F);

            if ((b & 0x80) == 0)
                break;
        }

        absoluteTicks += delta;

        const auto status = bytes[pos++];

        if (status == 0xFF)
        {
            const auto type = bytes[pos++];
            const auto length = bytes[pos++];
            pos += length;

            if (type == 0x2F)
                break;

            continue;
        }

        MidiEvent event;
        event.sampleIndex = absoluteTicks;
        event.status      = status;
        event.data1       = bytes[pos++];
        event.data2       = bytes[pos++];

        parsed.events.push_back (event);
    }

    return parsed;
}

MidiEvent makeEvent (int64_t sampleIndex, std::uint8_t status, std::uint8_t data1, std::uint8_t data2)
{
    MidiEvent event;
    event.sampleIndex = sampleIndex;
    event.status      = status;
    event.data1       = data1;
    event.data2       = data2;
    return event;
}
} // namespace

TEST_CASE ("the file has a valid header")
{
    SmfWriter writer;
    writer.addEvent (makeEvent (0, 0x90, 60, 100));
    writer.addEvent (makeEvent (24000, 0x80, 60, 0));

    const auto bytes = writer.build (sampleRate);

    REQUIRE (bytes.size() > 22);
    CHECK (bytes[0] == 'M');
    CHECK (bytes[1] == 'T');
    CHECK (bytes[2] == 'h');
    CHECK (bytes[3] == 'd');
    CHECK (readUint32 (bytes, 4) == 6);
    CHECK (readUint16 (bytes, 8) == 0);    // format 0
    CHECK (readUint16 (bytes, 10) == 1);   // one track
    CHECK (readUint16 (bytes, 12) == 480);
    CHECK (bytes[14] == 'M');
    CHECK (bytes[15] == 'T');
    CHECK (bytes[16] == 'r');
    CHECK (bytes[17] == 'k');
}

TEST_CASE ("events survive the round trip")
{
    SmfWriter writer;
    writer.addEvent (makeEvent (0,     0x90, 60, 100));
    writer.addEvent (makeEvent (12000, 0x90, 64, 90));
    writer.addEvent (makeEvent (24000, 0x80, 60, 0));
    writer.addEvent (makeEvent (24000, 0x80, 64, 0));

    const auto parsed = parse (writer.build (sampleRate));

    REQUIRE (parsed.events.size() == 4);

    CHECK (parsed.events[0].status == 0x90);
    CHECK (parsed.events[0].data1 == 60);
    CHECK (parsed.events[0].data2 == 100);

    CHECK (parsed.events[3].status == 0x80);
    CHECK (parsed.events[3].data1 == 64);
}

TEST_CASE ("tick positions follow the sample positions")
{
    SmfWriter writer;
    writer.addEvent (makeEvent (0,     0x90, 60, 100));
    writer.addEvent (makeEvent (24000, 0x80, 60, 0));   // half a second

    const auto parsed = parse (writer.build (sampleRate));

    REQUIRE (parsed.events.size() == 2);

    // 120 BPM at 480 ticks per quarter is 960 ticks per second.
    CHECK (parsed.events[0].sampleIndex == 0);
    CHECK (parsed.events[1].sampleIndex == 480);
}

TEST_CASE ("events are sorted by position")
{
    SmfWriter writer;
    writer.addEvent (makeEvent (24000, 0x80, 60, 0));
    writer.addEvent (makeEvent (0,     0x90, 60, 100));

    const auto parsed = parse (writer.build (sampleRate));

    REQUIRE (parsed.events.size() == 2);
    CHECK (parsed.events[0].status == 0x90);
    CHECK (parsed.events[1].status == 0x80);
}

TEST_CASE ("pitch bend is written as two data bytes")
{
    SmfWriter writer;
    writer.addEvent (makeEvent (0, 0xE0, 0x00, 0x50));

    const auto parsed = parse (writer.build (sampleRate));

    REQUIRE (parsed.events.size() == 1);
    CHECK (parsed.events[0].status == 0xE0);
    CHECK (parsed.events[0].data1 == 0x00);
    CHECK (parsed.events[0].data2 == 0x50);
}

TEST_CASE ("an empty writer still produces a valid file")
{
    SmfWriter writer;

    const auto bytes = writer.build (sampleRate);
    const auto parsed = parse (bytes);

    CHECK (parsed.division == 480);
    CHECK (parsed.events.empty());
}

TEST_CASE ("clear empties the writer")
{
    SmfWriter writer;
    writer.addEvent (makeEvent (0, 0x90, 60, 100));
    REQUIRE (writer.getEventCount() == 1);

    writer.clear();
    CHECK (writer.getEventCount() == 0);
}

TEST_CASE ("long gaps need multi-byte delta times")
{
    SmfWriter writer;
    writer.addEvent (makeEvent (0, 0x90, 60, 100));

    // 30 seconds later: 28800 ticks, which needs three bytes of variable length.
    writer.addEvent (makeEvent (30 * 48000, 0x80, 60, 0));

    const auto parsed = parse (writer.build (sampleRate));

    REQUIRE (parsed.events.size() == 2);
    CHECK (parsed.events[1].sampleIndex == 28800);
}

TEST_CASE ("a note still sounding when the take stops is ended in the file")
{
    SmfWriter writer;
    writer.addEvent (makeEvent (0,     0x90, 60, 100));
    writer.addEvent (makeEvent (12000, 0x93, 64, 90));
    writer.addEvent (makeEvent (24000, 0x80, 60, 0));

    const auto parsed = parse (writer.build (sampleRate));

    REQUIRE (parsed.events.size() == 4);
    CHECK (parsed.events[3].status == 0x83);
    CHECK (parsed.events[3].data1 == 64);
    CHECK (parsed.events[3].sampleIndex == parsed.events[2].sampleIndex);
}
