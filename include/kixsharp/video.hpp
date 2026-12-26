#pragma once

#include "kixsharp/bus.hpp"

#include <array>
#include <cstdint>

namespace kixsharp {

class X68000Video {
public:
    static constexpr uint32_t kCrtcBase = 0x00E80000;
    static constexpr uint32_t kGfxPaletteBase = 0x00E82000;
    static constexpr uint32_t kPcgPaletteBase = 0x00E82200;
    static constexpr uint32_t kVideoBase = 0x00E82400;
    static constexpr uint32_t kSpriteRegisterBase = 0x00EB0000;

    X68000Video();
    bool attach(Bus& bus);

    uint16_t read_crtc(uint32_t byte_offset) const;
    void write_crtc(uint32_t byte_offset, uint16_t value);
    uint16_t read_video_register(uint32_t byte_offset) const;
    void write_video_register(uint32_t byte_offset, uint16_t value);
    uint16_t read_sprite_register(uint32_t byte_offset) const;
    void write_sprite_register(uint32_t byte_offset, uint16_t value);

    void set_palette(uint8_t index, uint32_t argb) noexcept;
    void render(const Bus& bus, uint32_t* argb, uint32_t width, uint32_t height) const;

    uint32_t visible_width() const noexcept { return visible_width_; }
    uint32_t visible_height() const noexcept { return visible_height_; }
    uint32_t horizontal_total() const noexcept { return horizontal_total_; }
    uint32_t vertical_total() const noexcept { return vertical_total_; }
    bool in_vblank(uint32_t scanline) const noexcept;

private:
    struct PalettePort {
        X68000Video* owner = nullptr;
        bool pcg = false;
    };

    static uint8_t crtc_read8(void*, uint32_t);
    static uint16_t crtc_read16(void*, uint32_t);
    static void crtc_write8(void*, uint32_t, uint8_t);
    static void crtc_write16(void*, uint32_t, uint16_t);
    static uint8_t video_read8(void*, uint32_t);
    static uint16_t video_read16(void*, uint32_t);
    static void video_write8(void*, uint32_t, uint8_t);
    static void video_write16(void*, uint32_t, uint16_t);
    static uint8_t sprite_read8(void*, uint32_t);
    static uint16_t sprite_read16(void*, uint32_t);
    static void sprite_write8(void*, uint32_t, uint8_t);
    static void sprite_write16(void*, uint32_t, uint16_t);
    static uint8_t palette_read8(void*, uint32_t);
    static uint16_t palette_read16(void*, uint32_t);
    static void palette_write8(void*, uint32_t, uint8_t);
    static void palette_write16(void*, uint32_t, uint16_t);

    uint16_t read_palette(uint32_t word_index, bool pcg) const;
    void write_palette(uint32_t word_index, bool pcg, uint16_t value);
    void update_timing() noexcept;
    uint16_t text_pixel(const Bus& bus, uint32_t x, uint32_t y) const;
    uint32_t graphics_pixel(const Bus& bus, uint32_t x, uint32_t y) const;
    uint32_t pcg_pixel(const Bus& bus, uint8_t tile, uint32_t x, uint32_t y,
                       uint32_t tile_size) const;
    void draw_background(const Bus& bus, uint32_t* pixels, uint32_t width,
                         uint32_t height, bool bg1) const;
    void draw_sprites(const Bus& bus, uint32_t* pixels, uint32_t width,
                      uint32_t height) const;
    static uint32_t rgb555(uint16_t raw) noexcept;
    static uint32_t default_color(uint8_t index) noexcept;

    std::array<uint16_t, 24> crtc_{};
    std::array<uint16_t, 3> video_registers_{};
    std::array<uint16_t, 0x4000> sprite_registers_{};
    std::array<uint16_t, 256> gfx_palette_raw_{};
    std::array<uint16_t, 256> pcg_palette_raw_{};
    std::array<uint32_t, 256> gfx_palette_{};
    std::array<uint32_t, 256> pcg_palette_{};
    PalettePort gfx_palette_port_{};
    PalettePort pcg_palette_port_{};
    std::array<uint8_t, 4> gfx_layer_page_{{0, 1, 2, 3}};
    uint8_t gfx_priority_ = 0;
    uint8_t text_priority_ = 1;
    uint8_t sprite_priority_ = 2;
    uint16_t operation_port_ = 0;
    uint32_t bg_hstart_ = 0;
    uint32_t bg_vstart_ = 0;
    uint32_t bg_resolution_ = 0;
    uint32_t visible_width_ = 768;
    uint32_t visible_height_ = 512;
    uint32_t horizontal_total_ = 1104;
    uint32_t vertical_total_ = 568;
};

} // namespace kixsharp
