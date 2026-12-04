// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace dubli
{

/** Lock-free triple buffer: one producer writes, one consumer reads.

    The audio thread calls write() and the message thread calls read(). Neither
    blocks, neither allocates, and the consumer never sees a half-written
    value. */
template <typename T>
class TripleBuffer
{
public:
    TripleBuffer() = default;

    /** Producer side. */
    void write (const T& value) noexcept
    {
        buffers[static_cast<std::size_t> (writeIndex)] = value;

        const auto previous = shared.exchange (static_cast<std::uint8_t> (writeIndex | dirtyBit),
                                               std::memory_order_acq_rel);
        writeIndex = static_cast<std::uint8_t> (previous & indexMask);
    }

    /** Consumer side. Returns false when nothing new has been written. */
    bool read (T& out) noexcept
    {
        const auto current = shared.load (std::memory_order_acquire);

        if ((current & dirtyBit) == 0)
            return false;

        const auto previous = shared.exchange (readIndex, std::memory_order_acq_rel);
        readIndex = static_cast<std::uint8_t> (previous & indexMask);

        out = buffers[static_cast<std::size_t> (readIndex)];
        return true;
    }

private:
    static constexpr std::uint8_t indexMask = 0x03;
    static constexpr std::uint8_t dirtyBit  = 0x04;

    std::array<T, 3> buffers {};

    std::uint8_t writeIndex = 0;
    std::uint8_t readIndex  = 2;
    std::atomic<std::uint8_t> shared { 1 };
};

} // namespace dubli
