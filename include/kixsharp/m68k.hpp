#pragma once

#include "kixsharp/bus.hpp"

#include <array>
#include <cstdint>

namespace kixsharp {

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

    const Registers& registers() const noexcept { return regs_; }
    bool halted() const noexcept { return halted_; }
    uint16_t last_opcode() const noexcept { return last_opcode_; }
    uint32_t fault_pc() const noexcept { return fault_pc_; }

private:
    uint32_t read_ea(Bus& bus, uint8_t mode, uint8_t reg, uint8_t size);
    void write_ea(Bus& bus, uint8_t mode, uint8_t reg, uint8_t size, uint32_t value);
    uint32_t ea_address(Bus& bus, uint8_t mode, uint8_t reg);
    void set_logic_flags(uint32_t value, uint8_t size);
    void set_add_flags(uint32_t lhs, uint32_t rhs, uint32_t result, uint8_t size);
    void set_sub_flags(uint32_t lhs, uint32_t rhs, uint32_t result, uint8_t size);
    bool condition(uint8_t code) const noexcept;
    void push32(Bus& bus, uint32_t value);
    uint32_t pop32(Bus& bus);

    Registers regs_{};
    bool halted_ = false;
    uint16_t last_opcode_ = 0;
    uint32_t fault_pc_ = 0;
};

} // namespace kixsharp
