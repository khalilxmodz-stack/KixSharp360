#include "kixsharp/bus.hpp"
#include "kixsharp/m68k.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

using namespace kixsharp;

static void put32(std::vector<uint8_t>& data, std::size_t at, uint32_t value) {
    data[at] = static_cast<uint8_t>(value >> 24);
    data[at + 1] = static_cast<uint8_t>(value >> 16);
    data[at + 2] = static_cast<uint8_t>(value >> 8);
    data[at + 3] = static_cast<uint8_t>(value);
}

static void test_big_endian_bus() {
    Bus bus;
    bus.write32(0x100, 0x12345678);
    assert(bus.read8(0x100) == 0x12);
    assert(bus.read16(0x100) == 0x1234);
    assert(bus.read32(0x100) == 0x12345678);
}

static void test_ipl_reset_overlay_and_moveq() {
    Bus bus;
    std::vector<uint8_t> ipl(0x20000, 0xFF);
    put32(ipl, 0x10000, 0x00080000); // Initial supervisor stack pointer
    put32(ipl, 0x10004, 0x00000100); // Initial program counter
    assert(bus.load_ipl(ipl));

    bus.write16(0x100, 0x7005); // MOVEQ #5,D0
    bus.write16(0x102, 0x5680); // ADDQ.L #3,D0
    bus.write16(0x104, 0x5380); // SUBQ.L #1,D0
    bus.write16(0x106, 0x60FE); // BRA.S to itself

    M68K cpu;
    cpu.reset(bus);
    assert(cpu.registers().a[7] == 0x00080000);
    assert(cpu.registers().pc == 0x00000100);
    assert(cpu.step(bus) == 4);
    assert(cpu.registers().d[0] == 5);
    assert(cpu.step(bus) == 8);
    assert(cpu.registers().d[0] == 8);
    assert(cpu.step(bus) == 8);
    assert(cpu.registers().d[0] == 7);
    const uint32_t branch_pc = cpu.registers().pc;
    assert(cpu.step(bus) == 10);
    assert(cpu.registers().pc == branch_pc);
}

static void test_rom_is_not_writable() {
    Bus bus;
    std::vector<uint8_t> ipl(0x20000, 0x12);
    assert(bus.load_ipl(ipl));
    const uint8_t first = bus.read8(Bus::kIplAddress);
    const uint8_t vectors = bus.read8(0x00FF0000);
    bus.write8(Bus::kIplAddress, 0x99);
    bus.write8(0x00FF0000, 0x99);
    assert(bus.read8(Bus::kIplAddress) == first);
    assert(bus.read8(0x00FF0000) == vectors);
}

static void test_sram_and_sprite_vram() {
    Bus bus;
    bus.write8(Bus::kSramStart, 0x5A);
    bus.write8(Bus::kSpriteVramStart, 0xA5);
    assert(bus.read8(Bus::kSramStart) == 0x5A);
    assert(bus.read8(Bus::kSpriteVramStart) == 0xA5);
}

int main() {
    test_big_endian_bus();
    test_ipl_reset_overlay_and_moveq();
    test_rom_is_not_writable();
    test_sram_and_sprite_vram();
    std::cout << "KixSharp360 core tests passed\n";
    return 0;
}
