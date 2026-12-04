// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <cstddef>

namespace dubli::test
{

/** Number of heap allocations made since the last reset. */
std::size_t allocationCount() noexcept;

void resetAllocationCount() noexcept;

} // namespace dubli::test
