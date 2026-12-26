#include "kixsharp/ppc_jit.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#if defined(__XSDK__)
#include "m68k.h"
#include "xsdk/jit.h"
#endif

namespace kixsharp {

#if defined(__XSDK__)
namespace {
struct JitState {
    uint32_t d[8];
    uint32_t a[8];
    uint32_t pc;
    uint32_t sr;
};

using JitEntry = uint32_t (*)(JitState*);

struct JitBlock {
    uint32_t pc = 0;
    uint32_t page0 = 0;
    uint32_t page1 = 0;
    uint32_t generation0 = 0;
    uint32_t generation1 = 0;
    uint32_t cycles = 0;
    JitEntry entry = nullptr;
};

constexpr std::size_t kMaxBlocks = 256;
constexpr std::size_t kMaxBlockWords = 256;
std::array<JitBlock, kMaxBlocks> g_blocks{};
std::size_t g_block_count = 0;
uint8_t* g_pool = nullptr;
std::size_t g_pool_size = 0;
std::size_t g_pool_used = 0;
bool g_pool_initialized = false;

uint32_t dform(uint32_t opcode, uint32_t rt, uint32_t ra, int32_t immediate) {
    return (opcode << 26) | (rt << 21) | (ra << 16) |
           static_cast<uint16_t>(immediate);
}

uint32_t ppc_ori(uint32_t rs, uint32_t ra, uint16_t immediate) {
    return (24u << 26) | (rs << 21) | (ra << 16) | immediate;
}

uint32_t ppc_rlwinm_clear_ccr(uint32_t reg) {
    return (21u << 26) | (reg << 21) | (reg << 16) | (27u << 1);
}

bool init_pool() {
    if (g_pool_initialized) return g_pool != nullptr;
    g_pool_initialized = true;
    void* base = nullptr;
    std::size_t bytes = 0;
    xsdk_jit_pool(&base, &bytes);
    if (base == nullptr || bytes < 4096u)
        return false;
    g_pool = static_cast<uint8_t*>(base);
    g_pool_size = bytes;
    g_pool_used = 0;
    return true;
}

bool valid(const Bus& bus, const JitBlock& block) {
    if (bus.page_generation(block.page0 << Bus::kCodePageShift) != block.generation0)
        return false;
    return block.page0 == block.page1 ||
           bus.page_generation(block.page1 << Bus::kCodePageShift) == block.generation1;
}

JitBlock* find_block(const Bus& bus, uint32_t pc) {
    for (std::size_t i = 0; i < g_block_count; ++i) {
        JitBlock& block = g_blocks[i];
        if (block.pc == pc && valid(bus, block))
            return &block;
    }
    return nullptr;
}

void emit_prologue(uint32_t* words, std::size_t& count) {
    words[count++] = 0x9421FFE0u; // stwu r1,-32(r1)
    words[count++] = 0x93C10018u; // stw r30,24(r1)
    words[count++] = 0x93A10014u; // stw r29,20(r1)
    words[count++] = 0x7C7E1B78u; // mr r30,r3 (JitState*)
    words[count++] = 0x3BA00000u; // li r29,0 (cycle accumulator)
}

void emit_cycles(uint32_t* words, std::size_t& count, uint32_t cycles) {
    words[count++] = dform(14u, 29u, 29u, static_cast<int32_t>(cycles));
}

void emit_moveq(uint32_t* words, std::size_t& count, uint16_t opcode) {
    const uint32_t reg = (opcode >> 9) & 7u;
    const int32_t immediate = static_cast<int8_t>(opcode & 0xFFu);
    words[count++] = dform(14u, 4u, 0u, immediate);            // li r4, sign-extended imm8
    words[count++] = dform(36u, 4u, 30u, static_cast<int32_t>(reg * 4u)); // stw r4,d[n](r30)
    words[count++] = dform(32u, 5u, 30u, 68);                 // lwz r5,sr(r30)
    words[count++] = ppc_rlwinm_clear_ccr(5u);                // clear C,V,Z,N but keep X
    if (immediate == 0)
        words[count++] = ppc_ori(5u, 5u, 0x0004u);             // Z
    else if (immediate < 0)
        words[count++] = ppc_ori(5u, 5u, 0x0008u);             // N
    words[count++] = dform(36u, 5u, 30u, 68);                 // stw r5,sr(r30)
    emit_cycles(words, count, 4u);
}

JitBlock* compile_block(const Bus& bus, uint32_t pc) {
    if (!init_pool())
        return nullptr;
    // Bound both metadata and executable code. Reclaim the whole cache at
    // once rather than eventually disabling JIT after many self-modifying
    // code pages have been translated.
    if (g_block_count >= g_blocks.size() || g_pool_used + 1024u > g_pool_size) {
        g_block_count = 0;
        g_pool_used = 0;
    }

    std::array<uint32_t, kMaxBlockWords> words{};
    std::size_t count = 0;
    emit_prologue(words.data(), count);

    uint32_t guest_pc = pc & Bus::kAddressMask;
    uint32_t code_end = guest_pc;
    uint32_t cycles = 0;
    unsigned int instructions = 0;

    while (instructions < 16u && count + 32u < words.size()) {
        const uint16_t opcode = bus.read16(guest_pc);
        code_end = (guest_pc + 2u) & Bus::kAddressMask;

        if (opcode == 0x4E71u) { // NOP
            emit_cycles(words.data(), count, 4u);
            guest_pc = code_end;
            cycles += 4u;
        } else if ((opcode & 0xF100u) == 0x7000u) { // MOVEQ #imm,Dn
            emit_moveq(words.data(), count, opcode);
            guest_pc = code_end;
            cycles += 4u;
        } else if ((opcode & 0xFF00u) == 0x6000u) { // BRA only; terminate the block.
            int32_t displacement = static_cast<int8_t>(opcode & 0xFFu);
            if ((opcode & 0xFFu) == 0) {
                displacement = static_cast<int16_t>(bus.read16(guest_pc + 2u));
                code_end = (guest_pc + 4u) & Bus::kAddressMask;
            }
            guest_pc = static_cast<uint32_t>(
                (static_cast<int64_t>(code_end) + displacement) & Bus::kAddressMask);
            emit_cycles(words.data(), count, 10u);
            cycles += 10u;
            ++instructions;
            break;
        } else {
            break; // Unsupported instructions remain with the Musashi interpreter.
        }

        ++instructions;
    }

    if (instructions == 0u || cycles == 0u)
        return nullptr;

    // Store the translated guest PC in JitState, preserving all other registers.
    words[count++] = dform(15u, 4u, 0u, static_cast<int32_t>(guest_pc >> 16)); // lis r4,hi
    words[count++] = ppc_ori(4u, 4u, static_cast<uint16_t>(guest_pc));         // ori r4,r4,lo
    words[count++] = dform(36u, 4u, 30u, 64);                                  // stw r4,pc(r30)
    words[count++] = 0x7FA3EB78u; // mr r3,r29 (return cycles)
    words[count++] = 0x83C10018u; // lwz r30,24(r1)
    words[count++] = 0x83A10014u; // lwz r29,20(r1)
    words[count++] = 0x38210020u; // addi r1,r1,32
    words[count++] = 0x4E800020u; // blr

    const std::size_t bytes = count * sizeof(uint32_t);
    const std::size_t aligned = (g_pool_used + 31u) & ~std::size_t(31u);
    if (aligned + bytes > g_pool_size)
        return nullptr;

    uint8_t* code = g_pool + aligned;
    std::memcpy(code, words.data(), bytes);
    xsdk_code_flush(code, bytes);
    g_pool_used = aligned + bytes;

    JitBlock block{};
    block.pc = pc & Bus::kAddressMask;
    block.page0 = block.pc >> Bus::kCodePageShift;
    block.page1 = (code_end == 0 ? block.pc : (code_end - 1u)) >> Bus::kCodePageShift;
    block.generation0 = bus.page_generation(block.page0 << Bus::kCodePageShift);
    block.generation1 = block.page1 == block.page0
        ? block.generation0
        : bus.page_generation(block.page1 << Bus::kCodePageShift);
    block.cycles = cycles;
    block.entry = reinterpret_cast<JitEntry>(code);

    g_blocks[g_block_count] = block;
    return &g_blocks[g_block_count++];
}

void read_state(JitState& state) {
    for (unsigned int i = 0; i < 8; ++i) {
        state.d[i] = m68k_get_reg(nullptr, static_cast<m68k_register_t>(M68K_REG_D0 + i));
        state.a[i] = m68k_get_reg(nullptr, static_cast<m68k_register_t>(M68K_REG_A0 + i));
    }
    state.pc = m68k_get_reg(nullptr, M68K_REG_PC) & Bus::kAddressMask;
    state.sr = m68k_get_reg(nullptr, M68K_REG_SR) & 0xFFFFu;
}

void write_state(const JitState& state) {
    m68k_set_reg(M68K_REG_SR, state.sr);
    for (unsigned int i = 0; i < 8; ++i) {
        m68k_set_reg(static_cast<m68k_register_t>(M68K_REG_D0 + i), state.d[i]);
        m68k_set_reg(static_cast<m68k_register_t>(M68K_REG_A0 + i), state.a[i]);
    }
    m68k_set_reg(M68K_REG_PC, state.pc & Bus::kAddressMask);
}
} // namespace
#endif

uint64_t run_powerpc_jit(Bus& bus, uint64_t cycle_budget, uint8_t irq_level) {
#if defined(__XSDK__)
    if (cycle_budget == 0 || irq_level == 7u || !init_pool())
        return 0;
    const uint16_t current_sr = static_cast<uint16_t>(m68k_get_reg(nullptr, M68K_REG_SR));
    if (irq_level > ((current_sr >> 8) & 7u))
        return 0;

    uint64_t executed = 0;
    while (executed < cycle_budget) {
        const uint32_t pc = m68k_get_reg(nullptr, M68K_REG_PC) & Bus::kAddressMask;
        JitBlock* block = find_block(bus, pc);
        if (block == nullptr)
            block = compile_block(bus, pc);
        if (block == nullptr || block->cycles > cycle_budget - executed)
            break;

        JitState state{};
        read_state(state);
        __asm__ volatile("isync" : : : "memory");
        const uint32_t cycles = block->entry(&state);
        if (cycles == 0u || cycles != block->cycles)
            break;
        write_state(state);
        executed += cycles;
    }
    return executed;
#else
    (void)bus;
    (void)cycle_budget;
    (void)irq_level;
    return 0;
#endif
}

void reset_powerpc_jit() noexcept {
#if defined(__XSDK__)
    g_block_count = 0;
    g_pool_used = 0;
    g_pool_initialized = false;
    g_pool = nullptr;
    g_pool_size = 0;
#endif
}

} // namespace kixsharp
