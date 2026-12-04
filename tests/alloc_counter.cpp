// SPDX-License-Identifier: AGPL-3.0-only
//
// Replaces the global allocation functions in the test binary so tests can
// assert that the audio path performs no heap allocation at all.
//
// Note: the aligned (std::align_val_t) overloads are not replaced. The engine
// does not use over-aligned types, and leaving them out can only make the test
// weaker, never falsely fail it.

#include "alloc_counter.h"

#include <atomic>
#include <cstdlib>
#include <new>

namespace
{
std::atomic<std::size_t> g_count { 0 };
}

namespace dubli::test
{

std::size_t allocationCount() noexcept
{
    return g_count.load (std::memory_order_relaxed);
}

void resetAllocationCount() noexcept
{
    g_count.store (0, std::memory_order_relaxed);
}

} // namespace dubli::test

void* operator new (std::size_t size)
{
    g_count.fetch_add (1, std::memory_order_relaxed);
    return std::malloc (size != 0 ? size : 1);
}

void* operator new[] (std::size_t size)
{
    g_count.fetch_add (1, std::memory_order_relaxed);
    return std::malloc (size != 0 ? size : 1);
}

void* operator new (std::size_t size, const std::nothrow_t&) noexcept
{
    g_count.fetch_add (1, std::memory_order_relaxed);
    return std::malloc (size != 0 ? size : 1);
}

void* operator new[] (std::size_t size, const std::nothrow_t&) noexcept
{
    g_count.fetch_add (1, std::memory_order_relaxed);
    return std::malloc (size != 0 ? size : 1);
}

void operator delete (void* p) noexcept                              { std::free (p); }
void operator delete[] (void* p) noexcept                            { std::free (p); }
void operator delete (void* p, std::size_t) noexcept                 { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept               { std::free (p); }
void operator delete (void* p, const std::nothrow_t&) noexcept       { std::free (p); }
void operator delete[] (void* p, const std::nothrow_t&) noexcept     { std::free (p); }
