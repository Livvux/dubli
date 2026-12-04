// SPDX-License-Identifier: AGPL-3.0-only
#include <doctest/doctest.h>

#include "dubli/SpscQueue.h"
#include "dubli/Types.h"
#include "alloc_counter.h"

#include <atomic>
#include <thread>

using namespace dubli;

namespace
{
MidiEvent makeEvent (int value)
{
    MidiEvent event;
    event.sampleIndex = value;
    event.status      = 0x90;
    event.data1       = static_cast<std::uint8_t> (value & 0x7F);
    event.data2       = 100;
    return event;
}
} // namespace

TEST_CASE ("a queue preserves order")
{
    SpscQueue<MidiEvent> queue (4);

    CHECK (queue.getCapacity() >= 4);

    for (int i = 0; i < 4; ++i)
        CHECK (queue.push (makeEvent (i)));

    MidiEvent event;

    for (int i = 0; i < 4; ++i)
    {
        REQUIRE (queue.pop (event));
        CHECK (event.sampleIndex == i);
    }

    CHECK_FALSE (queue.pop (event));
}

TEST_CASE ("a full queue refuses more")
{
    SpscQueue<MidiEvent> queue (2);

    const auto capacity = queue.getCapacity();

    for (int i = 0; i < capacity; ++i)
        CHECK (queue.push (makeEvent (i)));

    CHECK_FALSE (queue.push (makeEvent (99)));
}

TEST_CASE ("an empty queue pops nothing")
{
    SpscQueue<MidiEvent> queue (4);

    MidiEvent event;
    CHECK_FALSE (queue.pop (event));
}

TEST_CASE ("a queue wraps around")
{
    SpscQueue<MidiEvent> queue (4);

    const auto capacity = queue.getCapacity();
    MidiEvent event;

    // Fill and drain three times over, so the indices wrap more than once.
    for (int round = 0; round < 3; ++round)
    {
        for (int i = 0; i < capacity; ++i)
            REQUIRE (queue.push (makeEvent (round * 100 + i)));

        for (int i = 0; i < capacity; ++i)
        {
            REQUIRE (queue.pop (event));
            CHECK (event.sampleIndex == round * 100 + i);
        }
    }
}

TEST_CASE ("push and pop do not allocate")
{
    SpscQueue<MidiEvent> queue (64);
    MidiEvent event;

    queue.push (makeEvent (1));
    queue.pop (event);

    dubli::test::resetAllocationCount();

    for (int i = 0; i < 32; ++i)
    {
        queue.push (makeEvent (i));
        queue.pop (event);
    }

    CHECK (dubli::test::allocationCount() == 0);
}

TEST_CASE ("a queue survives concurrent use")
{
    SpscQueue<MidiEvent> queue (1024);

    constexpr int total = 200000;

    std::atomic<bool> done { false };
    std::atomic<int> popped { 0 };
    std::atomic<int> outOfOrder { 0 };

    std::thread producer ([&]
    {
        for (int i = 0; i < total; ++i)
            while (! queue.push (makeEvent (i)))
                std::this_thread::yield();

        done = true;
    });

    auto last = -1;

    while (! done.load (std::memory_order_acquire) || popped.load() < total)
    {
        MidiEvent event;

        if (queue.pop (event))
        {
            if (event.sampleIndex <= last)
                outOfOrder.fetch_add (1, std::memory_order_relaxed);

            last = static_cast<int> (event.sampleIndex);
            popped.fetch_add (1, std::memory_order_relaxed);
        }
        else if (done.load (std::memory_order_acquire))
        {
            break;
        }
    }

    producer.join();

    CHECK (outOfOrder.load() == 0);
}
