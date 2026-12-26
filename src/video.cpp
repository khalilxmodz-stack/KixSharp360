#include "kixsharp/video.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

namespace kixsharp {
namespace {
constexpr std::array<uint16_t, 16> kSpriteXOffsets{{
    8, 12, 0, 4, 24, 28, 16, 20,
    520, 524, 512, 516, 536, 540, 528, 532
}};
constexpr std::array<uint16_t, 8> kTile8XOffsets{{8, 12, 0, 4, 24, 28, 16, 20}};
constexpr uint32_t kBlack = 0xFF000000u;
}

X68000Video::X68000Video() {
    crtc_.fill(0);
    crtc_[0] = 137;
    crtc_[1] = 14;
    crtc_[2] = 28;
    crtc_[3] = 124;
    crtc_[4] = 567;
    crtc_[5] = 5;
    crtc_[6] = 40;
    crtc_[7] = 552;
    crtc_[8] = 27;
    crtc_[20] = 0x0006;
    video_registers_.fill(0);
    sprite_registers_.fill(0);
    gfx_palette_port_ = PalettePort{this, false};
    pcg_palette_port_ = PalettePort{this, true};
    for (uint32_t i = 0; i < 256; ++i) {
        gfx_palette_[i] = default_color(static_cast<uint8_t>(i));
        pcg_palette_[i] = default_color(static_cast<uint8_t>(i));
        gfx_palette_raw_[i] = 0;
        pcg_palette_raw_[i] = 0;
    }
    gfx_palette_[0] = pcg_palette_[0] = kBlack;
    update_timing();
}

bool X68000Video::attach(Bus& bus) {
    return bus.map_device(kCrtcBase, 0x00E81FFF, this,
                          crtc_read8, crtc_read16, crtc_write8, crtc_write16) &&
           bus.map_device(kGfxPaletteBase, 0x00E821FF, &gfx_palette_port_,
                          palette_read8, palette_read16, palette_write8, palette_write16) &&
           bus.map_device(kPcgPaletteBase, 0x00E823FF, &pcg_palette_port_,
                          palette_read8, palette_read16, palette_write8, palette_write16) &&
           bus.map_device(kVideoBase, 0x00E83FFF, this,
                          video_read8, video_read16, video_write8, video_write16) &&
           bus.map_device(kSpriteRegisterBase, 0x00EB7FFF, this,
                          sprite_read8, sprite_read16, sprite_write8, sprite_write16);
}

uint16_t X68000Video::read_crtc(uint32_t offset) const {
    if ((offset & ~1u) == 0x480u)
        return operation_port_;
    if (offset < 48u)
        return crtc_[(offset >> 1) & 23u];
    return 0xFFFFu;
}

void X68000Video::write_crtc(uint32_t offset, uint16_t value) {
    if ((offset & ~1u) == 0x480u) {
        operation_port_ = static_cast<uint16_t>(value & ~0x0002u);
        return;
    }
    if (offset >= 48u) return;
    crtc_[(offset >> 1) & 23u] = value;
    update_timing();
}

uint16_t X68000Video::read_video_register(uint32_t offset) const {
    const uint32_t word = offset >> 1;
    if (word == 0x000u) return video_registers_[0];
    if (word == 0x080u) return video_registers_[1];
    if (word == 0x100u) return video_registers_[2];
    return 0x00FFu;
}

void X68000Video::write_video_register(uint32_t offset, uint16_t value) {
    const uint32_t word = offset >> 1;
    if (word < 0x80u) {
        video_registers_[0] = value;
    } else if (word < 0x100u) {
        video_registers_[1] = value;
        gfx_layer_page_[0] = static_cast<uint8_t>(value & 3u);
        gfx_layer_page_[1] = static_cast<uint8_t>((value >> 2) & 3u);
        gfx_layer_page_[2] = static_cast<uint8_t>((value >> 4) & 3u);
        gfx_layer_page_[3] = static_cast<uint8_t>((value >> 6) & 3u);
        gfx_priority_ = static_cast<uint8_t>((value >> 8) & 3u);
        text_priority_ = static_cast<uint8_t>((value >> 10) & 3u);
        sprite_priority_ = static_cast<uint8_t>((value >> 12) & 3u);
        if (gfx_priority_ == 3u) gfx_priority_ = 2u;
        if (text_priority_ == 3u) text_priority_ = 2u;
        if (sprite_priority_ == 3u) sprite_priority_ = 2u;
    } else if (word < 0x180u) {
        video_registers_[2] = value;
    }
}

uint16_t X68000Video::read_sprite_register(uint32_t offset) const {
    const uint32_t index = (offset >> 1) & 0x3FFFu;
    if (index >= 0x400u && index <= 0x403u)
        return static_cast<uint16_t>(sprite_registers_[index] & 0x03FFu);
    return sprite_registers_[index];
}

void X68000Video::write_sprite_register(uint32_t offset, uint16_t value) {
    const uint32_t index = (offset >> 1) & 0x3FFFu;
    sprite_registers_[index] = value;
    switch (index) {
    case 0x406: bg_hstart_ = (static_cast<uint32_t>(value) - 4u) * 8u + 1u; break;
    case 0x407: bg_vstart_ = value; break;
    case 0x408: bg_resolution_ = value & 0x1Fu; break;
    default: break;
    }
}

uint16_t X68000Video::read_palette(uint32_t index, bool pcg) const {
    if (index >= 256u) return 0xFFFFu;
    return pcg ? pcg_palette_raw_[index] : gfx_palette_raw_[index];
}

void X68000Video::write_palette(uint32_t index, bool pcg, uint16_t value) {
    if (index >= 256u) return;
    if (pcg) {
        pcg_palette_raw_[index] = value;
        pcg_palette_[index] = rgb555(value);
    } else {
        gfx_palette_raw_[index] = value;
        gfx_palette_[index] = rgb555(value);
    }
}

uint8_t X68000Video::crtc_read8(void* context, uint32_t offset) {
    const uint16_t value = static_cast<X68000Video*>(context)->read_crtc(offset & ~1u);
    return (offset & 1u) ? static_cast<uint8_t>(value) : static_cast<uint8_t>(value >> 8);
}
uint16_t X68000Video::crtc_read16(void* context, uint32_t offset) {
    return static_cast<X68000Video*>(context)->read_crtc(offset);
}
void X68000Video::crtc_write8(void* context, uint32_t offset, uint8_t value) {
    auto& self = *static_cast<X68000Video*>(context);
    uint16_t old = self.read_crtc(offset & ~1u);
    old = (offset & 1u)
        ? static_cast<uint16_t>((old & 0xFF00u) | value)
        : static_cast<uint16_t>((old & 0x00FFu) | (static_cast<uint16_t>(value) << 8));
    self.write_crtc(offset & ~1u, old);
}
void X68000Video::crtc_write16(void* context, uint32_t offset, uint16_t value) {
    static_cast<X68000Video*>(context)->write_crtc(offset, value);
}

uint8_t X68000Video::video_read8(void* context, uint32_t offset) {
    const uint16_t value = static_cast<X68000Video*>(context)->read_video_register(offset & ~1u);
    return (offset & 1u) ? static_cast<uint8_t>(value) : static_cast<uint8_t>(value >> 8);
}
uint16_t X68000Video::video_read16(void* context, uint32_t offset) {
    return static_cast<X68000Video*>(context)->read_video_register(offset);
}
void X68000Video::video_write8(void* context, uint32_t offset, uint8_t value) {
    auto& self = *static_cast<X68000Video*>(context);
    uint16_t old = self.read_video_register(offset & ~1u);
    old = (offset & 1u)
        ? static_cast<uint16_t>((old & 0xFF00u) | value)
        : static_cast<uint16_t>((old & 0x00FFu) | (static_cast<uint16_t>(value) << 8));
    self.write_video_register(offset & ~1u, old);
}
void X68000Video::video_write16(void* context, uint32_t offset, uint16_t value) {
    static_cast<X68000Video*>(context)->write_video_register(offset, value);
}

uint8_t X68000Video::sprite_read8(void* context, uint32_t offset) {
    const uint16_t value = static_cast<X68000Video*>(context)->read_sprite_register(offset & ~1u);
    return (offset & 1u) ? static_cast<uint8_t>(value) : static_cast<uint8_t>(value >> 8);
}
uint16_t X68000Video::sprite_read16(void* context, uint32_t offset) {
    return static_cast<X68000Video*>(context)->read_sprite_register(offset);
}
void X68000Video::sprite_write8(void* context, uint32_t offset, uint8_t value) {
    auto& self = *static_cast<X68000Video*>(context);
    uint16_t old = self.read_sprite_register(offset & ~1u);
    old = (offset & 1u)
        ? static_cast<uint16_t>((old & 0xFF00u) | value)
        : static_cast<uint16_t>((old & 0x00FFu) | (static_cast<uint16_t>(value) << 8));
    self.write_sprite_register(offset & ~1u, old);
}
void X68000Video::sprite_write16(void* context, uint32_t offset, uint16_t value) {
    static_cast<X68000Video*>(context)->write_sprite_register(offset, value);
}

uint8_t X68000Video::palette_read8(void* context, uint32_t offset) {
    auto& port = *static_cast<PalettePort*>(context);
    const uint16_t value = port.owner->read_palette((offset >> 1) & 0xFFu, port.pcg);
    return (offset & 1u) ? static_cast<uint8_t>(value) : static_cast<uint8_t>(value >> 8);
}
uint16_t X68000Video::palette_read16(void* context, uint32_t offset) {
    auto& port = *static_cast<PalettePort*>(context);
    return port.owner->read_palette((offset >> 1) & 0xFFu, port.pcg);
}
void X68000Video::palette_write8(void* context, uint32_t offset, uint8_t value) {
    auto& port = *static_cast<PalettePort*>(context);
    const uint32_t index = (offset >> 1) & 0xFFu;
    uint16_t old = port.owner->read_palette(index, port.pcg);
    old = (offset & 1u)
        ? static_cast<uint16_t>((old & 0xFF00u) | value)
        : static_cast<uint16_t>((old & 0x00FFu) | (static_cast<uint16_t>(value) << 8));
    port.owner->write_palette(index, port.pcg, old);
}
void X68000Video::palette_write16(void* context, uint32_t offset, uint16_t value) {
    auto& port = *static_cast<PalettePort*>(context);
    port.owner->write_palette((offset >> 1) & 0xFFu, port.pcg, value);
}

void X68000Video::set_palette(uint8_t index, uint32_t argb) noexcept {
    gfx_palette_[index] = argb | 0xFF000000u;
    pcg_palette_[index] = argb | 0xFF000000u;
}

uint32_t X68000Video::default_color(uint8_t index) noexcept {
    const uint32_t r5 = (index >> 3) & 0x1Fu;
    const uint32_t g5 = (index >> 1) & 0x1Fu;
    const uint32_t b5 = (index << 2) & 0x1Fu;
    return 0xFF000000u | (((r5 << 3) | (r5 >> 2)) << 16) |
           (((g5 << 3) | (g5 >> 2)) << 8) | ((b5 << 3) | (b5 >> 2));
}

uint32_t X68000Video::rgb555(uint16_t raw) noexcept {
    const uint32_t intensity = raw & 1u;
    const uint32_t b5 = (raw >> 1) & 0x1Fu;
    const uint32_t r5 = (raw >> 6) & 0x1Fu;
    const uint32_t g5 = (raw >> 11) & 0x1Fu;
    const uint32_t gain = intensity ? 255u : 224u;
    const uint32_t r = std::min(255u, ((r5 * 255u) / 31u) * gain / 255u);
    const uint32_t g = std::min(255u, ((g5 * 255u) / 31u) * gain / 255u);
    const uint32_t b = std::min(255u, ((b5 * 255u) / 31u) * gain / 255u);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

void X68000Video::update_timing() noexcept {
    horizontal_total_ = (static_cast<uint32_t>(crtc_[0]) + 1u) * 8u;
    vertical_total_ = static_cast<uint32_t>(crtc_[4]) + 1u;
    visible_width_ = std::clamp<uint32_t>(
        static_cast<uint32_t>(crtc_[3]) > crtc_[2]
            ? static_cast<uint32_t>(crtc_[3] - crtc_[2]) * 8u : 1u, 1u, 1024u);
    visible_height_ = std::clamp<uint32_t>(
        static_cast<uint32_t>(crtc_[7]) > crtc_[6]
            ? static_cast<uint32_t>(crtc_[7] - crtc_[6]) : 1u, 1u, 1024u);
    if ((crtc_[20] & 0x0Cu) == 0x08u)
        visible_height_ = std::min<uint32_t>(visible_height_ * 2u, 1024u);
}

bool X68000Video::in_vblank(uint32_t scanline) const noexcept {
    return scanline < crtc_[6] || scanline >= crtc_[7];
}

uint16_t X68000Video::text_pixel(const Bus& bus, uint32_t x, uint32_t y) const {
    const uint32_t xscroll = crtc_[10] & 0x03FFu;
    const uint32_t yscroll = crtc_[11] & 0x03FFu;
    const uint32_t divisor = ((crtc_[20] & 0x0Cu) == 0x00u) ? 2u : 1u;
    const uint32_t xscr = (xscroll + x) & 0x03FFu;
    const uint32_t yscr = ((y / divisor) + yscroll) & 0x03FFu;
    const uint32_t word_offset = ((yscr * 64u) + ((xscr >> 4) & 0x7Fu)) & 0xFFFFu;
    const uint32_t bit = 15u - (xscr & 15u);
    uint16_t pixel = 0;
    for (uint32_t plane = 0; plane < 4; ++plane) {
        const uint32_t address = Bus::kTextVramStart + plane * 0x20000u + word_offset * 2u;
        pixel |= static_cast<uint16_t>(((bus.read16(address) >> bit) & 1u) << plane);
    }
    if (pixel == 0 && (video_registers_[1] & 0x0C00u) != 0x0800u)
        return 0xFFFFu;
    return pixel;
}

uint32_t X68000Video::graphics_pixel(const Bus& bus, uint32_t x, uint32_t y) const {
    const uint32_t sx = (x + crtc_[12]) & 0x03FFu;
    const uint32_t sy = (y + crtc_[13]) & 0x03FFu;
    if (crtc_[20] & 0x0400u) {
        const uint32_t line = sy * 1024u;
        const uint32_t quadrant = line & 0x0C0000u;
        const uint32_t word_offset = (line - quadrant) + sx;
        const uint16_t raw = bus.read16(Bus::kGraphicsVramStart + word_offset * 2u);
        const uint32_t shift = ((quadrant >> 18) & 3u) * 4u;
        const uint32_t color = (raw >> shift) & 0x0Fu;
        return color == 0 ? 0u : gfx_palette_[color];
    }

    const uint32_t mode = video_registers_[0] & 3u;
    const uint32_t sx512 = (x + crtc_[12]) & 0x01FFu;
    const uint32_t sy512 = (y + crtc_[13]) & 0x01FFu;
    const uint32_t pixel = sy512 * 512u + sx512;
    if (mode == 3u)
        return rgb555(bus.read16(Bus::kGraphicsVramStart + pixel * 2u));
    if (mode == 1u) {
        const uint32_t word0 = bus.read16(Bus::kGraphicsVramStart + pixel * 2u);
        const uint32_t word1 = bus.read16(Bus::kGraphicsVramStart + (0x40000u + pixel) * 2u);
        const uint32_t index = ((word1 & 0x00FFu) << 8) | (word0 & 0x00FFu);
        return index == 0 ? 0u : gfx_palette_[index & 0xFFu];
    }

    uint32_t result = 0;
    for (uint32_t priority = 0; priority < 4; ++priority) {
        if ((video_registers_[2] & (1u << priority)) == 0) continue;
        const uint32_t page = gfx_layer_page_[priority] & 3u;
        const uint32_t offset_words = page * 0x40000u + pixel;
        const uint32_t color = bus.read16(Bus::kGraphicsVramStart + offset_words * 2u) & 0x0Fu;
        if (color != 0) result = gfx_palette_[color];
    }
    return result;
}

uint32_t X68000Video::pcg_pixel(const Bus& bus, uint8_t tile, uint32_t x,
                               uint32_t y, uint32_t tile_size) const {
    const uint32_t bytes_per_tile = tile_size == 8u ? 32u : 128u;
    const uint32_t base = Bus::kSpriteVramStart + static_cast<uint32_t>(tile) * bytes_per_tile;
    const uint32_t bit_offset = y * 32u +
        (tile_size == 8u ? kTile8XOffsets[x & 7u] : kSpriteXOffsets[x & 15u]);
    uint8_t color = 0;
    for (uint32_t plane = 0; plane < 4; ++plane) {
        const uint32_t bit_index = bit_offset + plane;
        const uint32_t address = base + bit_index / 8u;
        const uint32_t bit = 7u - (bit_index & 7u);
        color |= static_cast<uint8_t>(((bus.read8(address) >> bit) & 1u) << plane);
    }
    return color;
}

void X68000Video::draw_background(const Bus& bus, uint32_t* pixels,
                                  uint32_t width, uint32_t height, bool bg1) const {
    const uint16_t control = sprite_registers_[0x404u];
    const uint16_t enable = bg1 ? 0x0008u : 0x0001u;
    if ((control & enable) == 0) return;
    const uint32_t tile_size = (bg_resolution_ & 3u) == 0u ? 8u : 16u;
    const uint32_t scroll_x = sprite_registers_[bg1 ? 0x402u : 0x400u] & 0x03FFu;
    const uint32_t scroll_y = sprite_registers_[bg1 ? 0x403u : 0x401u] & 0x03FFu;
    const uint32_t map_base_words = bg1 ? 0x2000u : 0x3000u;
    for (uint32_t y = 0; y < height; ++y) {
        const uint32_t source_y = (y + scroll_y) & 0x03FFu;
        const uint32_t tile_y = (source_y / tile_size) & 0x3Fu;
        const uint32_t pixel_y = source_y % tile_size;
        for (uint32_t x = 0; x < width; ++x) {
            const uint32_t source_x = (x + scroll_x) & 0x03FFu;
            const uint32_t tile_x = (source_x / tile_size) & 0x3Fu;
            const uint32_t pixel_x = source_x % tile_size;
            const uint32_t tile_index = map_base_words + tile_y * 64u + tile_x;
            const uint16_t entry = bus.read16(Bus::kSpriteVramStart + tile_index * 2u);
            const uint8_t code = static_cast<uint8_t>(entry & 0xFFu);
            const uint32_t palette_base = ((entry >> 8) & 0x0Fu) * 16u;
            const uint32_t px = (entry & 0x4000u) ? tile_size - 1u - pixel_x : pixel_x;
            const uint32_t py = (entry & 0x8000u) ? tile_size - 1u - pixel_y : pixel_y;
            const uint32_t color = pcg_pixel(bus, code, px, py, tile_size);
            if (color == 0) continue;
            pixels[static_cast<std::size_t>(y) * width + x] =
                pcg_palette_[(palette_base + color) & 0xFFu];
        }
    }
}

void X68000Video::draw_sprites(const Bus& bus, uint32_t* pixels,
                               uint32_t width, uint32_t height) const {
    std::array<uint8_t, 1024> per_scanline{};
    for (uint32_t priority = 1; priority <= 3; ++priority) {
        for (uint32_t index = 0; index < 128; ++index) {
            const uint32_t reg = index * 4u;
            const uint16_t xreg = sprite_registers_[reg];
            const uint16_t yreg = sprite_registers_[reg + 1u];
            const uint16_t attr = sprite_registers_[reg + 2u];
            const uint16_t control = sprite_registers_[reg + 3u];
            if ((control & 3u) != priority) continue;
            const int32_t sx = static_cast<int32_t>(xreg & 0x03FFu) - 16;
            const int32_t sy = static_cast<int32_t>(yreg & 0x03FFu) - 16;
            if (sx >= static_cast<int32_t>(width) || sy >= static_cast<int32_t>(height) ||
                sx <= -16 || sy <= -16) continue;
            const uint8_t tile = static_cast<uint8_t>(attr);
            const uint32_t palette_base = ((attr >> 8) & 0x0Fu) * 16u;
            const bool flip_x = (attr & 0x4000u) != 0;
            const bool flip_y = (attr & 0x8000u) != 0;
            for (uint32_t py = 0; py < 16; ++py) {
                const int32_t dy = sy + static_cast<int32_t>(py);
                if (dy < 0 || dy >= static_cast<int32_t>(height)) continue;
                const uint32_t scanline = static_cast<uint32_t>(dy);
                if (per_scanline[scanline] >= 16u) continue;
                bool drew = false;
                for (uint32_t px = 0; px < 16; ++px) {
                    const int32_t dx = sx + static_cast<int32_t>(px);
                    if (dx < 0 || dx >= static_cast<int32_t>(width)) continue;
                    const uint32_t tx = flip_x ? 15u - px : px;
                    const uint32_t ty = flip_y ? 15u - py : py;
                    const uint32_t color = pcg_pixel(bus, tile, tx, ty, 16u);
                    if (color == 0) continue;
                    pixels[static_cast<std::size_t>(dy) * width + static_cast<uint32_t>(dx)] =
                        pcg_palette_[(palette_base + color) & 0xFFu];
                    drew = true;
                }
                if (drew) ++per_scanline[scanline];
            }
        }
    }
}

void X68000Video::render(const Bus& bus, uint32_t* argb,
                         uint32_t width, uint32_t height) const {
    if (argb == nullptr || width == 0 || height == 0) return;
    std::fill(argb, argb + static_cast<std::size_t>(width) * height, kBlack);
    const uint32_t render_width = std::min(width, visible_width_);
    const uint32_t render_height = std::min(height, visible_height_);
    for (uint32_t y = 0; y < render_height; ++y) {
        for (uint32_t x = 0; x < render_width; ++x) {
            const uint32_t pixel = graphics_pixel(bus, x, y);
            if (pixel != 0)
                argb[static_cast<std::size_t>(y) * width + x] = pixel;
        }
    }
    draw_background(bus, argb, render_width, render_height, true);
    draw_background(bus, argb, render_width, render_height, false);
    draw_sprites(bus, argb, render_width, render_height);
    if (video_registers_[2] & 0x0020u) {
        for (uint32_t y = 0; y < render_height; ++y) {
            for (uint32_t x = 0; x < render_width; ++x) {
                const uint16_t index = text_pixel(bus, x, y);
                if (index != 0xFFFFu)
                    argb[static_cast<std::size_t>(y) * width + x] = pcg_palette_[index & 0x0Fu];
            }
        }
    }
}

} // namespace kixsharp
