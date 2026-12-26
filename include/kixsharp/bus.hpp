#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace kixsharp {

class Bus {
public:
    static constexpr uint32_t kAddressMask = 0x00FFFFFF;
    static constexpr uint32_t kAddressSpace = 0x01000000;
    static constexpr uint32_t kDefaultRamBytes = 0x00100000;
    static constexpr uint32_t kGraphicsVramStart = 0x00C00000;
    static constexpr uint32_t kTextVramStart = 0x00E00000;
    static constexpr uint32_t kSpriteVramStart = 0x00EB8000;
    static constexpr uint32_t kSramStart = 0x00ED0000;
    static constexpr uint32_t kSramBytes = 0x00004000;
    static constexpr uint32_t kIplAddress = 0x00FE0000;
    static constexpr uint32_t kIplMaxBytes = 0x00020000;

    explicit Bus(uint32_t ram_bytes = kDefaultRamBytes);

    uint8_t read8(uint32_t address) const;
    uint16_t read16(uint32_t address) const;
    uint32_t read32(uint32_t address) const;

    void write8(uint32_t address, uint8_t value);
    void write16(uint32_t address, uint16_t value);
    void write32(uint32_t address, uint32_t value);

    bool load_ipl(const std::vector<uint8_t>& image);
    bool load_ipl_file(const std::string& path);
    bool ipl_loaded() const noexcept { return ipl_loaded_; }
    void disable_boot_overlay() noexcept { boot_overlay_ = false; }
    uint32_t ram_bytes() const noexcept { return ram_bytes_; }

private:
    bool is_writable(uint32_t address) const noexcept;

    std::vector<uint8_t> memory_;
    uint32_t ram_bytes_;
    bool ipl_loaded_ = false;
    bool boot_overlay_ = false;
};

} // namespace kixsharp
