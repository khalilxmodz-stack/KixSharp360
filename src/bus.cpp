#include "kixsharp/bus.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>

namespace kixsharp {

Bus::Bus(uint32_t ram_bytes)
    : memory_(kAddressSpace, 0xFF),
      ram_bytes_(std::min(ram_bytes, 0x00C00000u)) {
    std::fill(memory_.begin(), memory_.begin() + ram_bytes_, 0x00);
    std::fill(memory_.begin() + 0x00C00000, memory_.begin() + 0x00E80000, 0x00);
    std::fill(memory_.begin() + 0x00FF0000, memory_.begin() + 0x00FF8000, 0x00);
}

uint8_t Bus::read8(uint32_t address) const {
    address &= kAddressMask;

    // The X68000 briefly exposes the IPL vector area at address zero on reset.
    if (boot_overlay_ && address < 0x10000u) {
        return memory_[0x00FF0000u + address];
    }

    // I/O registers are deliberately open-bus until their devices are implemented.
    if (address >= 0x00E80000u && address <= 0x00EBFFFFu) {
        return 0xFF;
    }
    return memory_[address];
}

uint16_t Bus::read16(uint32_t address) const {
    const uint32_t a = address & kAddressMask;
    return static_cast<uint16_t>((static_cast<uint16_t>(read8(a)) << 8) |
                                 static_cast<uint16_t>(read8(a + 1)));
}

uint32_t Bus::read32(uint32_t address) const {
    return (static_cast<uint32_t>(read16(address)) << 16) |
           static_cast<uint32_t>(read16(address + 2));
}

bool Bus::is_writable(uint32_t address) const noexcept {
    address &= kAddressMask;
    if (address < ram_bytes_) return true;
    if (address >= 0x00C00000u && address <= 0x00E7FFFFu) return true; // GVRAM + TVRAM
    if (address >= 0x00FF0000u && address <= 0x00FF7FFFu) return true; // SRAM
    return false;
}

void Bus::write8(uint32_t address, uint8_t value) {
    address &= kAddressMask;
    if (is_writable(address)) memory_[address] = value;
}

void Bus::write16(uint32_t address, uint16_t value) {
    write8(address, static_cast<uint8_t>(value >> 8));
    write8(address + 1, static_cast<uint8_t>(value));
}

void Bus::write32(uint32_t address, uint32_t value) {
    write16(address, static_cast<uint16_t>(value >> 16));
    write16(address + 2, static_cast<uint16_t>(value));
}

bool Bus::load_ipl(const std::vector<uint8_t>& image) {
    if (image.empty() || image.size() > kIplMaxBytes) return false;

    std::copy(image.begin(), image.end(), memory_.begin() + kIplAddress);
    ipl_loaded_ = true;
    boot_overlay_ = image.size() >= 0x10000u;
    return true;
}

bool Bus::load_ipl_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;

    std::vector<uint8_t> image(
        (std::istreambuf_iterator<char>(file)),
        std::istreambuf_iterator<char>());
    return load_ipl(image);
}

} // namespace kixsharp
