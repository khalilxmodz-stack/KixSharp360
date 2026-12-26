#pragma once

#include "kixsharp/bus.hpp"

#include <array>
#include <cstdint>

namespace kixsharp {

class X68000Video {
public:
    static constexpr uint32_t kCrtcBase = 0x00E80000;
    static constexpr uint32_t kVideoBase = 0x00E82000;
    static constexpr uint32_t kSpriteRegisterBase = 0x00EB0000;
    static constexpr uint32_t kTextWidth = 1024;
    static constexpr uint32_t kTextHeight = 1024;

    X68000Video();
    bool attach(Bus& bus);

    uint16_t read_crtc(uint32_t offset) const;
    void write_crtc(uint32_t offset, uint16_t value);
    uint16_t read_video_register(uint32_t offset) const;
    void write_video_register(uint32_t offset, uint16_t value);
    uint16_t read_sprite_register(uint32_t offset) const;
    void write_sprite_register(uint32_t offset, uint16_t value);

    void set_palette(uint8_t index, uint32_t argb) noexcept;
    void render(const Bus& bus, uint32_t* argb, uint32_t width, uint32_t height) const;

    uint32_t visible_width() const noexcept { return visible_width_; }
    uint32_t visible_height() const noexcept { return visible_height_; }
    uint32_t horizontal_total() const noexcept { return horizontal_total_; }
    uint32_t vertical_total() const noexcept { return vertical_total_; }
    bool in_vblank(uint32_t scanline) const noexcept;

private:
    static uint8_t bus_read8(void*, uint32_t);
    static uint16_t bus_read16(void*, uint32_t);
    static void bus_write8(void*, uint32_t, uint8_t);
    static void bus_write16(void*, uint32_t, uint16_t);
    static uint8_t video_read8(void*, uint32_t);
    static uint16_t video_read16(void*, uint32_t);
    static void video_write8(void*, uint32_t, uint8_t);
    static void video_write16(void*, uint32_t, uint16_t);
    static uint8_t sprite_read8(void*, uint32_t);
    static uint16_t sprite_read16(void*, uint32_t);
    static void sprite_write8(void*, uint32_t, uint8_t);
    static void sprite_write16(void*, uint32_t, uint16_t);

    void update_timing() noexcept;
    uint16_t text_pixel(const Bus& bus, uint32_t x, uint32_t y) const;
    uint32_t graphics_pixel(const Bus& bus, uint32_t x, uint32_t y) const;
    void draw_sprites(const Bus& bus, uint32_t* pixels, uint32_t width, uint32_t height,
                      uint32_t origin_x, uint32_t origin_y) const;
    uint8_t sprite_pixel(const Bus& bus, uint8_t tile, uint32_t x, uint32_t y) const;
    static uint32_t rgb555(uint16_t raw) noexcept;
    static uint32_t rgb332(uint8_t raw) noexcept;

    std::array<uint16_t, 24> crtc_{};
    std::array<uint16_t, 4096> video_registers_{};
    std::array<uint16_t, 0x4000> sprite_registers_{};
    std::array<uint32_t, 256> palette_{};
    uint8_t operation_port_ = 0;
    uint32_t visible_width_ = 768;
    uint32_t visible_height_ = 512;
    uint32_t horizontal_total_ = 1104;
    uint32_t vertical_total_ = 568;
};

} // namespace kixsharp
