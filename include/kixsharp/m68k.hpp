#pragma once

#include "kixsharp/bus.hpp"

#include <array>
#include <cstdint>

namespace kixsharp {

/*
 * Thin X68000 adapter around Musashi's mature 68000 engine.
 * The external interface intentionally exposes snapshots, not the internal
 * core state, so video/audio/DMA devices can be added without coupling to it.
 */
class M68K {
public:
    struct Registers {
        std::array<uint32_t, 8> d{};
        std::array<uint32_t, 8> a{};
        uint32_t pc = 0;
        uint16_t sr = 0x2700;
    };

    void reset(Bus& bus);
    uint32_t step(Bus& bus);
    uint64_t run_cycles(Bus& bus, uint64_t cycle_budget);
    void set_irq_level(uint8_t level);
    void set_status_register(uint16_t value);

    Registers registers() const noexcept;
    bool halted() const noexcept;
    uint16_t last_opcode() const noexcept;
    uint32_t fault_pc() const noexcept;

private:
    Bus* bus_ = nullptr;
    uint8_t irq_level_ = 0;
};

} // namespace kixsharp
