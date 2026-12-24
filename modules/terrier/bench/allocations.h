#pragma once

#include <cstdint>

// Counts heap allocations of C++ code, SDL, and Box2D. Lua has its own memory and is left out. See
// docs/specs/greyhound.md §5.2.

namespace mutt::bench {

// Before anything uses SDL or Box2D. Returns whether it worked.
bool watchAllocations();
// Since the program began, on all threads.
std::uint64_t allocationCount();

}  // namespace mutt::bench
