// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <atomic>
#include <vector>

namespace dubli
{

/** Fixed-capacity lock-free single-producer single-consumer queue.

    The audio thread pushes and another thread pops. Neither allocates, neither
    blocks; when the queue is full the producer is told so and can decide what
    to do (the recorder counts a dropped event). */
template <typename T>
class SpscQueue
{
public:
    /** @param minCapacity the smallest number of items the queue must hold */
    explicit SpscQueue (int minCapacity)
    {
        capacity = 2;

        while (capacity < minCapacity + 1)
            capacity <<= 1;

        mask = capacity - 1;
        storage.assign (static_cast<std::size_t> (capacity), T{});
    }

    bool push (const T& value) noexcept
    {
        const auto w = writeIndex.load (std::memory_order_relaxed);
        const auto next = (w + 1) & mask;

        if (next == readIndex.load (std::memory_order_acquire))
            return false;   // full

        storage[static_cast<std::size_t> (w)] = value;
        writeIndex.store (next, std::memory_order_release);

        return true;
    }

    bool pop (T& out) noexcept
    {
        const auto r = readIndex.load (std::memory_order_relaxed);

        if (r == writeIndex.load (std::memory_order_acquire))
            return false;   // empty

        out = storage[static_cast<std::size_t> (r)];
        readIndex.store ((r + 1) & mask, std::memory_order_release);

        return true;
    }

    int getCapacity() const noexcept { return capacity - 1; }

private:
    std::vector<T> storage;
    int capacity = 2;
    int mask = 1;

    std::atomic<int> writeIndex { 0 };
    std::atomic<int> readIndex  { 0 };
};

} // namespace dubli
