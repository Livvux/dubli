// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/Recorder.h"
#include "alloc_counter.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace dubli;

namespace
{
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

TEST_CASE ("a recorder captures events and builds a file")
{
    Recorder recorder;
    recorder.start (48000.0);

    CHECK (recorder.isRecording());
    CHECK (recorder.record (makeEvent (0,     0x90, 60, 100)));
    CHECK (recorder.record (makeEvent (24000, 0x80, 60, 0)));

    CHECK (recorder.drain() == 2);
    CHECK (recorder.getEventCount() == 2);

    const auto bytes = recorder.build();

    REQUIRE (bytes.size() > 22);
    CHECK (bytes[0] == 'M');
    CHECK (bytes[1] == 'T');
    CHECK (bytes[2] == 'h');
    CHECK (bytes[3] == 'd');
}

TEST_CASE ("a take starts at its first event, however long the device has run")
{
    Recorder late, early;
    late.start (48000.0);
    early.start (48000.0);

    late.record (makeEvent (48000 * 600,         0x90, 60, 100));
    late.drain();   // drained in parts, as the app does during a take
    late.record (makeEvent (48000 * 600 + 24000, 0x80, 60, 0));
    late.drain();

    early.record (makeEvent (0,     0x90, 60, 100));
    early.record (makeEvent (24000, 0x80, 60, 0));
    early.drain();

    CHECK (late.build() == early.build());
}

TEST_CASE ("record does nothing when stopped")
{
    Recorder recorder;

    CHECK_FALSE (recorder.isRecording());
    CHECK_FALSE (recorder.record (makeEvent (0, 0x90, 60, 100)));
    CHECK (recorder.drain() == 0);
    CHECK (recorder.getEventCount() == 0);
}

TEST_CASE ("a full queue counts dropped events")
{
    Recorder recorder (4);
    recorder.start (48000.0);

    // The lock-free queue rounds its capacity up to a power of two, so fill it
    // until it refuses rather than assuming an exact size. The call that fails
    // is the one drop.
    auto accepted = 0;

    while (recorder.record (makeEvent (accepted, 0x90, 60, 100)))
    {
        ++accepted;

        if (accepted > 64)
            break;
    }

    CHECK (accepted >= 4);
    CHECK (recorder.getDroppedCount() == 1);
}

TEST_CASE ("start discards anything left in the queue")
{
    Recorder recorder;
    recorder.start (48000.0);

    recorder.record (makeEvent (0, 0x90, 60, 100));
    REQUIRE (recorder.drain() == 1);

    recorder.record (makeEvent (100, 0x90, 62, 100));
    recorder.start (48000.0);   // a new take

    CHECK (recorder.drain() == 0);
    CHECK (recorder.getEventCount() == 0);
}

TEST_CASE ("record does not allocate")
{
    Recorder recorder;
    recorder.start (48000.0);

    const auto event = makeEvent (0, 0x90, 60, 100);
    recorder.record (event);

    dubli::test::resetAllocationCount();

    for (int i = 0; i < 100; ++i)
        recorder.record (event);

    CHECK (dubli::test::allocationCount() == 0);
}

TEST_CASE ("writeToFile writes the take")
{
    const std::string path = "dubli_recorder_test.mid";

    Recorder recorder;
    recorder.start (48000.0);
    recorder.record (makeEvent (0,     0x90, 60, 100));
    recorder.record (makeEvent (24000, 0x80, 60, 0));
    recorder.drain();

    REQUIRE (recorder.writeToFile (path));

    std::ifstream file (path, std::ios::binary);
    REQUIRE (file.is_open());

    const std::vector<char> contents ((std::istreambuf_iterator<char> (file)),
                                       std::istreambuf_iterator<char>());

    CHECK (contents.size() > 22);
    CHECK (contents[0] == 'M');
    CHECK (contents[1] == 'T');

    file.close();
    std::remove (path.c_str());
}

TEST_CASE ("writeToFile reports failure for an impossible path")
{
    Recorder recorder;
    recorder.start (48000.0);
    recorder.record (makeEvent (0, 0x90, 60, 100));
    recorder.drain();

    CHECK_FALSE (recorder.writeToFile ("/definitely/not/a/directory/dubli.mid"));
}
