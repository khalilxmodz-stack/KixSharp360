#include "kixsharp/m68k.hpp"

#include "m68k.h"
#include "kixsharp/ppc_jit.hpp"

#include <algorithm>
#include <climits>

namespace {
kixsharp::Bus* g_active_bus = nullptr;
bool g_musashi_initialized = false;
bool g_cpu_stopped = false;
uint16_t g_last_opcode = 0;
uint32_t g_last_pc = 0;

uint8_t read_bus8(uint32_t address) {
    return g_active_bus ? g_active_bus->read8(address) : 0xFF;
}
uint16_t read_bus16(uint32_t address) {
    return g_active_bus ? g_active_bus->read16(address) : 0xFFFF;
}
uint32_t read_bus32(uint32_t address) {
    return g_active_bus ? g_active_bus->read32(address) : 0xFFFFFFFFu;
}
void instruction_hook(unsigned int pc) {
    g_last_pc = pc & kixsharp::Bus::kAddressMask;
    g_last_opcode = read_bus16(pc);
    if (g_last_opcode == 0x4E72) { // STOP is privileged on an MC68000.
        const uint16_t sr = static_cast<uint16_t>(m68k_get_reg(nullptr, M68K_REG_SR));
        if (sr & 0x2000u)
            g_cpu_stopped = true;
    }
}
}

extern "C" unsigned int m68k_read_memory_8(unsigned int address) { return read_bus8(address); }
extern "C" unsigned int m68k_read_memory_16(unsigned int address) { return read_bus16(address); }
extern "C" unsigned int m68k_read_memory_32(unsigned int address) { return read_bus32(address); }
extern "C" unsigned int m68k_read_immediate_16(unsigned int address) { return read_bus16(address); }
extern "C" unsigned int m68k_read_immediate_32(unsigned int address) { return read_bus32(address); }
extern "C" unsigned int m68k_read_pcrelative_8(unsigned int address) { return read_bus8(address); }
extern "C" unsigned int m68k_read_pcrelative_16(unsigned int address) { return read_bus16(address); }
extern "C" unsigned int m68k_read_pcrelative_32(unsigned int address) { return read_bus32(address); }
extern "C" unsigned int m68k_read_disassembler_8(unsigned int address) { return read_bus8(address); }
extern "C" unsigned int m68k_read_disassembler_16(unsigned int address) { return read_bus16(address); }
extern "C" unsigned int m68k_read_disassembler_32(unsigned int address) { return read_bus32(address); }
extern "C" void m68k_write_memory_8(unsigned int address, unsigned int value) {
    if (g_active_bus) g_active_bus->write8(address, static_cast<uint8_t>(value));
}
extern "C" void m68k_write_memory_16(unsigned int address, unsigned int value) {
    if (g_active_bus) g_active_bus->write16(address, static_cast<uint16_t>(value));
}
extern "C" void m68k_write_memory_32(unsigned int address, unsigned int value) {
    if (g_active_bus) g_active_bus->write32(address, value);
}
extern "C" void m68k_write_memory_32_pd(unsigned int address, unsigned int value) {
    if (!g_active_bus) return;
    // MC68000 predecrement longword stores place the high word at EA+2 first,
    // then the low word at EA.
    g_active_bus->write16(address + 2, static_cast<uint16_t>(value >> 16));
    g_active_bus->write16(address, static_cast<uint16_t>(value));
}

namespace kixsharp {

void M68K::reset(Bus& bus) {
    bus_ = &bus;
    g_active_bus = &bus;
    g_cpu_stopped = false;
    irq_level_ = 0;
    reset_powerpc_jit();
    g_last_opcode = 0;
    g_last_pc = 0;

    if (!g_musashi_initialized) {
        m68k_init();
        g_musashi_initialized = true;
    }

    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
    m68k_set_instr_hook_callback(instruction_hook);

    // Fetch both reset vectors through the hardware overlay. Then turn the
    // overlay off and re-prime prefetch from actual RAM at the reset PC.
    m68k_pulse_reset();
    const uint32_t reset_pc = m68k_get_reg(nullptr, M68K_REG_PC) & Bus::kAddressMask;
    bus.disable_boot_overlay();
    m68k_set_reg(M68K_REG_PC, reset_pc);

    // Consume reset-cycle debt without executing the first guest instruction.
    (void)m68k_execute(40);
}

uint32_t M68K::step(Bus& bus) {
    if (bus_ != &bus) {
        bus_ = &bus;
        g_active_bus = &bus;
    }
    if (g_cpu_stopped) return 0;
    const int cycles = m68k_execute(1);
    return cycles > 0 ? static_cast<uint32_t>(cycles) : 0;
}

uint64_t M68K::run_cycles(Bus& bus, uint64_t cycle_budget) {
    if (bus_ != &bus) {
        bus_ = &bus;
        g_active_bus = &bus;
    }
    if (g_cpu_stopped || cycle_budget == 0) return 0;
    const uint64_t translated = run_powerpc_jit(bus, cycle_budget, irq_level_);
    if (translated >= cycle_budget)
        return translated;
    const uint64_t remaining = cycle_budget - translated;
    const int budget = static_cast<int>(std::min<uint64_t>(remaining, INT_MAX));
    const int cycles = m68k_execute(budget);
    return translated + (cycles > 0 ? static_cast<uint64_t>(cycles) : 0u);
}

void M68K::set_irq_level(uint8_t level) {
    level = std::min<uint8_t>(level, 7);
    irq_level_ = level;
    const uint16_t sr = static_cast<uint16_t>(m68k_get_reg(nullptr, M68K_REG_SR));
    if (level == 7 || level > ((sr >> 8) & 7))
        g_cpu_stopped = false;
    m68k_set_irq(level);
}

void M68K::set_status_register(uint16_t value) {
    m68k_set_reg(M68K_REG_SR, value);
    if ((value & 0x2000u) == 0)
        g_cpu_stopped = false;
}

M68K::Registers M68K::registers() const noexcept {
    Registers result{};
    for (unsigned int i = 0; i < 8; ++i) {
        result.d[i] = m68k_get_reg(nullptr, static_cast<m68k_register_t>(M68K_REG_D0 + i));
        result.a[i] = m68k_get_reg(nullptr, static_cast<m68k_register_t>(M68K_REG_A0 + i));
    }
    result.pc = m68k_get_reg(nullptr, M68K_REG_PC) & Bus::kAddressMask;
    result.sr = static_cast<uint16_t>(m68k_get_reg(nullptr, M68K_REG_SR));
    return result;
}

bool M68K::halted() const noexcept { return g_cpu_stopped; }
uint16_t M68K::last_opcode() const noexcept { return g_last_opcode; }
uint32_t M68K::fault_pc() const noexcept { return g_last_pc; }

} // namespace kixsharp
