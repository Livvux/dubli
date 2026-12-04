// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/TripleBuffer.h"
#include "dubli/Telemetry.h"

#include <atomic>
#include <thread>

using namespace dubli;

TEST_CASE ("an empty triple buffer reports nothing new")
{
    TripleBuffer<int> buffer;

    int value = 0;
    CHECK_FALSE (buffer.read (value));
}

TEST_CASE ("a triple buffer delivers the value that was written")
{
    TripleBuffer<int> buffer;

    buffer.write (42);

    int value = 0;
    REQUIRE (buffer.read (value));
    CHECK (value == 42);

    // Reading again without a new write must report nothing new.
    CHECK_FALSE (buffer.read (value));
}

TEST_CASE ("a triple buffer keeps the newest value")
{
    TripleBuffer<int> buffer;

    buffer.write (1);
    buffer.write (2);
    buffer.write (3);

    int value = 0;
    REQUIRE (buffer.read (value));
    CHECK (value == 3);
}

TEST_CASE ("a triple buffer carries a telemetry snapshot")
{
    TripleBuffer<Telemetry> buffer;

    Telemetry written;
    written.f0Hz = 220.0f;
    written.heldNoteCount = 2;
    written.heldNotes[0] = 57;
    written.heldNotes[1] = 64;
    written.latencyMs = 17.3f;
    written.state = TrackerState::sounding;

    buffer.write (written);

    Telemetry read;
    REQUIRE (buffer.read (read));

    CHECK (read.f0Hz == 220.0f);
    CHECK (read.heldNoteCount == 2);
    CHECK (read.heldNotes[0] == 57);
    CHECK (read.heldNotes[1] == 64);
    CHECK (read.latencyMs == 17.3f);
    CHECK (read.state == TrackerState::sounding);
}

TEST_CASE ("a triple buffer never hands back an older value")
{
    TripleBuffer<int> buffer;

    std::atomic<bool> done { false };
    std::atomic<int> reads { 0 };
    std::atomic<int> backwards { 0 };

    std::thread writer ([&]
    {
        for (int i = 0; i < 200000; ++i)
            buffer.write (i);

        done = true;
    });

    auto last = -1;

    while (! done.load (std::memory_order_acquire))
    {
        int value = 0;

        if (buffer.read (value))
        {
            if (value < last)
                backwards.fetch_add (1, std::memory_order_relaxed);

            last = value;
            reads.fetch_add (1, std::memory_order_relaxed);
        }
    }

    writer.join();

    CHECK (reads.load() > 0);
    CHECK (backwards.load() == 0);
}
