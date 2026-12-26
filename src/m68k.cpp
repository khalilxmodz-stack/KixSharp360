#include "kixsharp/m68k.hpp"

#include <cstdint>

namespace kixsharp {
namespace {
constexpr uint16_t FLAG_X = 0x10;
constexpr uint16_t FLAG_N = 0x08;
constexpr uint16_t FLAG_Z = 0x04;
constexpr uint16_t FLAG_V = 0x02;
constexpr uint16_t FLAG_C = 0x01;

uint32_t mask_for(uint8_t size) {
    return size == 1 ? 0xFFu : (size == 2 ? 0xFFFFu : 0xFFFFFFFFu);
}

uint32_t sign_bit_for(uint8_t size) {
    return size == 1 ? 0x80u : (size == 2 ? 0x8000u : 0x80000000u);
}

int32_t sign_extend_16(uint16_t value) {
    return static_cast<int16_t>(value);
}
} // namespace

void M68K::reset(Bus& bus) {
    regs_ = Registers{};
    regs_.sr = 0x2700;
    regs_.a[7] = bus.read32(0);
    regs_.pc = bus.read32(4) & Bus::kAddressMask;
    bus.disable_boot_overlay();
    halted_ = false;
    last_opcode_ = 0;
    fault_pc_ = 0;
}

void M68K::push32(Bus& bus, uint32_t value) {
    regs_.a[7] -= 4;
    bus.write32(regs_.a[7], value);
}

uint32_t M68K::pop32(Bus& bus) {
    const uint32_t value = bus.read32(regs_.a[7]);
    regs_.a[7] += 4;
    return value;
}

uint32_t M68K::read_ea(Bus& bus, uint8_t mode, uint8_t reg, uint8_t size) {
    const uint32_t mask = mask_for(size);
    switch (mode) {
    case 0: return regs_.d[reg] & mask;
    case 1: return regs_.a[reg] & mask;
    case 2:
        return size == 1 ? bus.read8(regs_.a[reg]) :
               (size == 2 ? bus.read16(regs_.a[reg]) : bus.read32(regs_.a[reg]));
    case 3: {
        const uint32_t address = regs_.a[reg];
        regs_.a[reg] += (size == 1 && reg == 7) ? 2u : size;
        return size == 1 ? bus.read8(address) :
               (size == 2 ? bus.read16(address) : bus.read32(address));
    }
    case 4: {
        regs_.a[reg] -= (size == 1 && reg == 7) ? 2u : size;
        const uint32_t address = regs_.a[reg];
        return size == 1 ? bus.read8(address) :
               (size == 2 ? bus.read16(address) : bus.read32(address));
    }
    case 5: {
        const int32_t displacement = sign_extend_16(bus.read16(regs_.pc));
        regs_.pc += 2;
        const uint32_t address = regs_.a[reg] + displacement;
        return size == 1 ? bus.read8(address) :
               (size == 2 ? bus.read16(address) : bus.read32(address));
    }
    case 7:
        switch (reg) {
        case 0: {
            const uint32_t address = static_cast<uint32_t>(
                static_cast<int32_t>(sign_extend_16(bus.read16(regs_.pc))));
            regs_.pc += 2;
            return size == 1 ? bus.read8(address) :
                   (size == 2 ? bus.read16(address) : bus.read32(address));
        }
        case 1: {
            const uint32_t address = bus.read32(regs_.pc);
            regs_.pc += 4;
            return size == 1 ? bus.read8(address) :
                   (size == 2 ? bus.read16(address) : bus.read32(address));
        }
        case 2: {
            const uint32_t base = regs_.pc;
            const int32_t displacement = sign_extend_16(bus.read16(regs_.pc));
            regs_.pc += 2;
            const uint32_t address = base + displacement;
            return size == 1 ? bus.read8(address) :
                   (size == 2 ? bus.read16(address) : bus.read32(address));
        }
        case 4:
            if (size == 4) {
                const uint32_t value = bus.read32(regs_.pc);
                regs_.pc += 4;
                return value;
            } else {
                const uint16_t value = bus.read16(regs_.pc);
                regs_.pc += 2;
                return size == 1 ? value & 0xFFu : value;
            }
        default: break;
        }
        break;
    default: break;
    }
    halted_ = true;
    return 0;
}

void M68K::write_ea(Bus& bus, uint8_t mode, uint8_t reg, uint8_t size, uint32_t value) {
    const uint32_t mask = mask_for(size);
    value &= mask;
    switch (mode) {
    case 0:
        regs_.d[reg] = (regs_.d[reg] & ~mask) | value;
        return;
    case 1:
        if (size == 2) regs_.a[reg] = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(value)));
        else if (size == 4) regs_.a[reg] = value;
        else halted_ = true;
        return;
    case 2:
    case 3: {
        const uint32_t address = regs_.a[reg];
        if (size == 1) bus.write8(address, static_cast<uint8_t>(value));
        else if (size == 2) bus.write16(address, static_cast<uint16_t>(value));
        else bus.write32(address, value);
        if (mode == 3) regs_.a[reg] += (size == 1 && reg == 7) ? 2u : size;
        return;
    }
    case 4: {
        regs_.a[reg] -= (size == 1 && reg == 7) ? 2u : size;
        const uint32_t address = regs_.a[reg];
        if (size == 1) bus.write8(address, static_cast<uint8_t>(value));
        else if (size == 2) bus.write16(address, static_cast<uint16_t>(value));
        else bus.write32(address, value);
        return;
    }
    case 5: {
        const int32_t displacement = sign_extend_16(bus.read16(regs_.pc));
        regs_.pc += 2;
        const uint32_t address = regs_.a[reg] + displacement;
        if (size == 1) bus.write8(address, static_cast<uint8_t>(value));
        else if (size == 2) bus.write16(address, static_cast<uint16_t>(value));
        else bus.write32(address, value);
        return;
    }
    case 7:
        if (reg == 0) {
            const uint32_t address = static_cast<uint32_t>(
                static_cast<int32_t>(sign_extend_16(bus.read16(regs_.pc))));
            regs_.pc += 2;
            if (size == 1) bus.write8(address, static_cast<uint8_t>(value));
            else if (size == 2) bus.write16(address, static_cast<uint16_t>(value));
            else bus.write32(address, value);
            return;
        }
        if (reg == 1) {
            const uint32_t address = bus.read32(regs_.pc);
            regs_.pc += 4;
            if (size == 1) bus.write8(address, static_cast<uint8_t>(value));
            else if (size == 2) bus.write16(address, static_cast<uint16_t>(value));
            else bus.write32(address, value);
            return;
        }
        break;
    default: break;
    }
    halted_ = true;
}

uint32_t M68K::ea_address(Bus& bus, uint8_t mode, uint8_t reg) {
    switch (mode) {
    case 2: return regs_.a[reg];
    case 5: {
        const int32_t displacement = sign_extend_16(bus.read16(regs_.pc));
        regs_.pc += 2;
        return regs_.a[reg] + displacement;
    }
    case 7:
        if (reg == 0) {
            const uint32_t address = static_cast<uint32_t>(
                static_cast<int32_t>(sign_extend_16(bus.read16(regs_.pc))));
            regs_.pc += 2;
            return address;
        }
        if (reg == 1) {
            const uint32_t address = bus.read32(regs_.pc);
            regs_.pc += 4;
            return address;
        }
        break;
    default: break;
    }
    halted_ = true;
    return 0;
}

void M68K::set_logic_flags(uint32_t value, uint8_t size) {
    const uint32_t result = value & mask_for(size);
    regs_.sr &= static_cast<uint16_t>(~(FLAG_N | FLAG_Z | FLAG_V | FLAG_C));
    if (result == 0) regs_.sr |= FLAG_Z;
    if ((result & sign_bit_for(size)) != 0) regs_.sr |= FLAG_N;
}

void M68K::set_add_flags(uint32_t lhs, uint32_t rhs, uint32_t result, uint8_t size) {
    const uint32_t mask = mask_for(size);
    const uint32_t sign = sign_bit_for(size);
    lhs &= mask; rhs &= mask; result &= mask;
    regs_.sr &= static_cast<uint16_t>(~(FLAG_N | FLAG_Z | FLAG_V | FLAG_C | FLAG_X));
    if (result == 0) regs_.sr |= FLAG_Z;
    if (result & sign) regs_.sr |= FLAG_N;
    if (((~(lhs ^ rhs) & (lhs ^ result)) & sign) != 0) regs_.sr |= FLAG_V;
    if (static_cast<uint64_t>(lhs) + rhs > mask) regs_.sr |= FLAG_C | FLAG_X;
}

void M68K::set_sub_flags(uint32_t lhs, uint32_t rhs, uint32_t result, uint8_t size) {
    const uint32_t mask = mask_for(size);
    const uint32_t sign = sign_bit_for(size);
    lhs &= mask; rhs &= mask; result &= mask;
    regs_.sr &= static_cast<uint16_t>(~(FLAG_N | FLAG_Z | FLAG_V | FLAG_C | FLAG_X));
    if (result == 0) regs_.sr |= FLAG_Z;
    if (result & sign) regs_.sr |= FLAG_N;
    if ((((lhs ^ rhs) & (lhs ^ result)) & sign) != 0) regs_.sr |= FLAG_V;
    if (rhs > lhs) regs_.sr |= FLAG_C | FLAG_X;
}

bool M68K::condition(uint8_t code) const noexcept {
    const bool c = (regs_.sr & FLAG_C) != 0;
    const bool v = (regs_.sr & FLAG_V) != 0;
    const bool z = (regs_.sr & FLAG_Z) != 0;
    const bool n = (regs_.sr & FLAG_N) != 0;
    switch (code & 0x0F) {
    case 0: return true;            // T
    case 1: return false;           // F (BSR is handled separately)
    case 2: return !c && !z;        // HI
    case 3: return c || z;          // LS
    case 4: return !c;              // CC
    case 5: return c;               // CS
    case 6: return !z;               // NE
    case 7: return z;                // EQ
    case 8: return !v;               // VC
    case 9: return v;                // VS
    case 10: return !n;              // PL
    case 11: return n;               // MI
    case 12: return n == v;          // GE
    case 13: return n != v;          // LT
    case 14: return !z && n == v;    // GT
    case 15: return z || n != v;     // LE
    }
    return false;
}

uint32_t M68K::step(Bus& bus) {
    if (halted_) return 0;
    fault_pc_ = regs_.pc;
    const uint16_t op = bus.read16(regs_.pc);
    regs_.pc += 2;
    last_opcode_ = op;

    if (op == 0x4E71) return 4; // NOP
    if (op == 0x4E75) { regs_.pc = pop32(bus) & Bus::kAddressMask; return 16; } // RTS
    if (op == 0x4E73) { // RTE
        regs_.sr = bus.read16(regs_.a[7]);
        regs_.pc = bus.read32(regs_.a[7] + 2) & Bus::kAddressMask;
        regs_.a[7] += 6;
        return 20;
    }
    if (op == 0x4E72) { regs_.sr = bus.read16(regs_.pc); regs_.pc += 2; halted_ = true; return 4; }

    if ((op & 0xF100u) == 0x7000u) { // MOVEQ #imm,Dn
        const uint8_t reg = static_cast<uint8_t>((op >> 9) & 7);
        regs_.d[reg] = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(op & 0xFF)));
        set_logic_flags(regs_.d[reg], 4);
        return 4;
    }

    if ((op & 0xF000u) == 0x6000u) { // Bcc / BRA / BSR
        const uint8_t code = static_cast<uint8_t>((op >> 8) & 0x0F);
        int32_t displacement = static_cast<int8_t>(op & 0xFF);
        if ((op & 0xFFu) == 0) {
            displacement = sign_extend_16(bus.read16(regs_.pc));
            regs_.pc += 2;
        }
        if (code == 1) {
            push32(bus, regs_.pc);
            regs_.pc = (regs_.pc + displacement) & Bus::kAddressMask;
            return 18;
        }
        if (condition(code)) {
            regs_.pc = (regs_.pc + displacement) & Bus::kAddressMask;
            return 10;
        }
        return 8;
    }

    if ((op & 0xF000u) == 0x5000u) { // ADDQ / SUBQ
        const uint8_t size_code = static_cast<uint8_t>((op >> 6) & 3);
        if (size_code == 3) { halted_ = true; return 0; }
        const uint8_t size = size_code == 0 ? 1 : (size_code == 1 ? 2 : 4);
        const uint8_t quick = static_cast<uint8_t>((op >> 9) & 7);
        const uint32_t amount = quick == 0 ? 8u : quick;
        const uint8_t mode = static_cast<uint8_t>((op >> 3) & 7);
        const uint8_t reg = static_cast<uint8_t>(op & 7);
        const bool subtract = (op & 0x0100u) != 0;
        const uint32_t old = read_ea(bus, mode, reg, mode == 1 ? 4 : size);
        const uint32_t result = subtract ? old - amount : old + amount;
        write_ea(bus, mode, reg, mode == 1 ? 4 : size, result);
        if (mode != 1) {
            if (subtract) set_sub_flags(old, amount, result, size);
            else set_add_flags(old, amount, result, size);
        }
        return mode == 1 ? 8 : 8;
    }

    if ((op & 0xF000u) == 0x1000u ||
        (op & 0xF000u) == 0x2000u ||
        (op & 0xF000u) == 0x3000u) { // MOVE / MOVEA
        const uint8_t top = static_cast<uint8_t>((op >> 12) & 3);
        const uint8_t size = top == 1 ? 1 : (top == 3 ? 2 : 4);
        const uint8_t src_mode = static_cast<uint8_t>((op >> 3) & 7);
        const uint8_t src_reg = static_cast<uint8_t>(op & 7);
        const uint8_t dst_mode = static_cast<uint8_t>((op >> 6) & 7);
        const uint8_t dst_reg = static_cast<uint8_t>((op >> 9) & 7);
        const uint32_t value = read_ea(bus, src_mode, src_reg, size);
        if (dst_mode == 1 && size != 1) {
            regs_.a[dst_reg] = size == 2
                ? static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(value)))
                : value;
        } else {
            write_ea(bus, dst_mode, dst_reg, size, value);
            set_logic_flags(value, size);
        }
        return 4;
    }

    if ((op & 0xF1C0u) == 0x41C0u) { // LEA
        const uint8_t dst = static_cast<uint8_t>((op >> 9) & 7);
        const uint8_t mode = static_cast<uint8_t>((op >> 3) & 7);
        const uint8_t reg = static_cast<uint8_t>(op & 7);
        regs_.a[dst] = ea_address(bus, mode, reg);
        return 8;
    }

    if ((op & 0xFFC0u) == 0x4E80u || (op & 0xFFC0u) == 0x4EC0u) { // JSR / JMP
        const bool jsr = (op & 0x0040u) == 0;
        const uint32_t target = ea_address(bus, static_cast<uint8_t>((op >> 3) & 7),
                                           static_cast<uint8_t>(op & 7));
        if (jsr) push32(bus, regs_.pc);
        regs_.pc = target & Bus::kAddressMask;
        return jsr ? 18 : 10;
    }

    if ((op & 0xFF00u) == 0x4200u || (op & 0xFF00u) == 0x4A00u) { // CLR / TST
        const uint8_t size_code = static_cast<uint8_t>((op >> 6) & 3);
        if (size_code == 3) { halted_ = true; return 0; }
        const uint8_t size = size_code == 0 ? 1 : (size_code == 1 ? 2 : 4);
        const uint8_t mode = static_cast<uint8_t>((op >> 3) & 7);
        const uint8_t reg = static_cast<uint8_t>(op & 7);
        if ((op & 0xFF00u) == 0x4200u) {
            write_ea(bus, mode, reg, size, 0);
            set_logic_flags(0, size);
        } else {
            const uint32_t value = read_ea(bus, mode, reg, size);
            set_logic_flags(value, size);
        }
        return 4;
    }

    if ((op & 0xF000u) == 0xB000u) { // CMP <ea>,Dn
        const uint8_t size_code = static_cast<uint8_t>((op >> 6) & 3);
        if (size_code == 3) { halted_ = true; return 0; }
        const uint8_t size = size_code == 0 ? 1 : (size_code == 1 ? 2 : 4);
        const uint32_t source = read_ea(bus, static_cast<uint8_t>((op >> 3) & 7),
                                        static_cast<uint8_t>(op & 7), size);
        const uint32_t destination = regs_.d[(op >> 9) & 7] & mask_for(size);
        set_sub_flags(destination, source, destination - source, size);
        return 4;
    }

    halted_ = true;
    return 0; // Unsupported opcode: stop cleanly and expose fault_pc/last_opcode.
}

uint64_t M68K::run_cycles(Bus& bus, uint64_t cycle_budget) {
    uint64_t spent = 0;
    while (!halted_ && spent < cycle_budget) {
        const uint32_t cycles = step(bus);
        if (cycles == 0) break;
        spent += cycles;
    }
    return spent;
}

} // namespace kixsharp
