#ifdef NDEBUG
#undef NDEBUG
#endif
#include "kixsharp/bus.hpp"
#include "kixsharp/m68k.hpp"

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

static Bus make_boot_bus() {
    Bus bus;
    std::vector<uint8_t> ipl(0x20000, 0xFF);
    put32(ipl, 0x10000, 0x00080000); // Initial supervisor stack pointer
    put32(ipl, 0x10004, 0x00000100); // Initial program counter
    assert(bus.load_ipl(ipl));
    return bus;
}

static void test_big_endian_bus() {
    Bus bus;
    const uint32_t generation = bus.page_generation(0x100);
    bus.write32(0x100, 0x12345678);
    assert(bus.page_generation(0x100) != generation);
    assert(bus.read8(0x100) == 0x12);
    assert(bus.read16(0x100) == 0x1234);
    assert(bus.read32(0x100) == 0x12345678);
}

static void test_musashi_core_and_cycles() {
    Bus bus = make_boot_bus();
    bus.write16(0x100, 0x7005); // MOVEQ #5,D0
    bus.write16(0x102, 0x5680); // ADDQ.L #3,D0
    bus.write16(0x104, 0x5380); // SUBQ.L #1,D0
    bus.write16(0x106, 0x60FE); // BRA.S to itself

    M68K cpu;
    cpu.reset(bus);
    assert(cpu.registers().a[7] == 0x00080000);
    assert(cpu.registers().pc == 0x00000100);
    assert(cpu.step(bus) >= 4);
    assert(cpu.registers().d[0] == 5);
    assert(cpu.step(bus) >= 8);
    assert(cpu.registers().d[0] == 8);
    assert(cpu.step(bus) >= 8);
    assert(cpu.registers().d[0] == 7);
    const uint32_t branch_pc = cpu.registers().pc;
    assert(cpu.step(bus) >= 10);
    assert(cpu.registers().pc == branch_pc);
}

static void test_address_error_exception() {
    Bus bus = make_boot_bus();
    // Vector 3 is the address-error vector on a 68000.
    bus.write32(0x00000C, 0x00000220);
    bus.write16(0x100, 0x41F9); // LEA $00000301,A0
    bus.write32(0x102, 0x00000301);
    bus.write16(0x106, 0x3010); // MOVE.W (A0),D0: odd word access
    bus.write16(0x220, 0x722A); // MOVEQ #$2A,D1 (exception handler)

    M68K cpu;
    cpu.reset(bus);
    (void)cpu.step(bus);
    (void)cpu.step(bus);

    assert(cpu.registers().pc == 0x00000220);
    assert(cpu.registers().a[7] < 0x00080000); // Exception frame pushed to supervisor stack.
    (void)cpu.step(bus);
    assert(cpu.registers().d[1] == 0x2A);
}

static void test_user_mode_stop_takes_privilege_exception() {
    Bus bus = make_boot_bus();
    // Vector 8 is the privilege-violation exception on an MC68000.
    bus.write32(0x000020, 0x00000240);
    bus.write16(0x100, 0x4E72); // STOP #$2000 is privileged.
    bus.write16(0x102, 0x2000);
    bus.write16(0x240, 0x7433); // MOVEQ #$33,D2

    M68K cpu;
    cpu.reset(bus);
    cpu.set_status_register(0x0000); // User mode.
    (void)cpu.step(bus);
    assert(!cpu.halted());
    assert(cpu.registers().pc == 0x00000240);
    assert((cpu.registers().sr & 0x2000u) != 0);
    (void)cpu.step(bus);
    assert(cpu.registers().d[2] == 0x33);
}

static void test_ipl_overlay_and_sram_regions() {
    Bus bus = make_boot_bus();
    const uint8_t first = bus.read8(Bus::kIplAddress);
    const uint8_t vectors = bus.read8(0x00FF0000);
    bus.write8(Bus::kIplAddress, 0x99);
    bus.write8(0x00FF0000, 0x99);
    assert(bus.read8(Bus::kIplAddress) == first);
    assert(bus.read8(0x00FF0000) == vectors);

    bus.write8(Bus::kSramStart, 0x5A);
    bus.write8(Bus::kSpriteVramStart, 0xA5);
    assert(bus.read8(Bus::kSramStart) == 0x5A);
    assert(bus.read8(Bus::kSpriteVramStart) == 0xA5);
}

int main() {
    test_big_endian_bus();
    test_musashi_core_and_cycles();
    test_address_error_exception();
    test_user_mode_stop_takes_privilege_exception();
    test_ipl_overlay_and_sram_regions();
    std::cout << "KixSharp360 core tests passed\n";
    return 0;
}
