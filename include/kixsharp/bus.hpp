#pragma once

#include <array>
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
    static constexpr std::size_t kMaxDevices = 12;
    static constexpr uint32_t kCodePageShift = 12;
    static constexpr uint32_t kCodePageCount = kAddressSpace >> kCodePageShift;

    using DeviceRead8 = uint8_t (*)(void*, uint32_t);
    using DeviceRead16 = uint16_t (*)(void*, uint32_t);
    using DeviceWrite8 = void (*)(void*, uint32_t, uint8_t);
    using DeviceWrite16 = void (*)(void*, uint32_t, uint16_t);

    explicit Bus(uint32_t ram_bytes = kDefaultRamBytes);

    uint8_t read8(uint32_t address) const;
    uint16_t read16(uint32_t address) const;
    uint32_t read32(uint32_t address) const;

    void write8(uint32_t address, uint8_t value);
    void write16(uint32_t address, uint16_t value);
    void write32(uint32_t address, uint32_t value);

    bool map_device(uint32_t start, uint32_t end, void* context,
                    DeviceRead8 read8, DeviceRead16 read16,
                    DeviceWrite8 write8, DeviceWrite16 write16) noexcept;
    void clear_devices() noexcept { device_count_ = 0; }

    bool load_ipl(const std::vector<uint8_t>& image);
    bool load_ipl_file(const std::string& path);
    bool ipl_loaded() const noexcept { return ipl_loaded_; }
    void disable_boot_overlay() noexcept { boot_overlay_ = false; }
    uint32_t ram_bytes() const noexcept { return ram_bytes_; }
    uint32_t page_generation(uint32_t address) const noexcept {
        return page_generation_[(address & kAddressMask) >> kCodePageShift];
    }

private:
    struct DeviceRegion {
        uint32_t start = 0;
        uint32_t end = 0;
        void* context = nullptr;
        DeviceRead8 read8 = nullptr;
        DeviceRead16 read16 = nullptr;
        DeviceWrite8 write8 = nullptr;
        DeviceWrite16 write16 = nullptr;
    };

    const DeviceRegion* find_device(uint32_t address, uint32_t bytes) const noexcept;
    DeviceRegion* find_device(uint32_t address, uint32_t bytes) noexcept;
    bool is_writable(uint32_t address) const noexcept;

    std::vector<uint8_t> memory_;
    uint32_t ram_bytes_;
    bool ipl_loaded_ = false;
    bool boot_overlay_ = false;
    std::array<DeviceRegion, kMaxDevices> devices_{};
    std::size_t device_count_ = 0;
    std::array<uint32_t, kCodePageCount> page_generation_{};
};

} // namespace kixsharp
