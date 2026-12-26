#pragma once

#include "kixsharp/bus.hpp"

#include <cstdint>

namespace kixsharp {

// Returns guest cycles executed by a native PowerPC block. Non-Xbox builds
// return zero and use the Musashi interpreter.
uint64_t run_powerpc_jit(Bus& bus, uint64_t cycle_budget, uint8_t irq_level);
void reset_powerpc_jit() noexcept;

} // namespace kixsharp
