#include "kixsharp/video.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

namespace kixsharp {
namespace {
constexpr std::array<uint16_t, 16> kSpriteXOffsets{{
    8, 12, 0, 4, 24, 28, 16, 20, 520, 524, 512, 516, 536, 540, 528, 532
}};
constexpr uint32_t kArgbBlack = 0xFF000000u;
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
    video_registers_.fill(0);
    sprite_registers_.fill(0);
    for (uint32_t i = 0; i < palette_.size(); ++i)
        palette_[i] = rgb332(static_cast<uint8_t>(i));
    palette_[0] = kArgbBlack;
    update_timing();
}

bool X68000Video::attach(Bus& bus) {
    return bus.map_device(kCrtcBase, 0x00E81FFF, this, bus_read8, bus_read16, bus_write8, bus_write16) &&
           bus.map_device(kVideoBase, 0x00E83FFF, this, video_read8, video_read16, video_write8, video_write16) &&
           bus.map_device(kSpriteRegisterBase, 0x00EB7FFF, this, sprite_read8, sprite_read16, sprite_write8, sprite_write16);
}

uint16_t X68000Video::read_crtc(uint32_t offset) const {
    if ((offset & ~1u) == 0x480u)
        return static_cast<uint16_t>(0xFF00u | operation_port_);
    if (offset < 48u)
        return crtc_[(offset >> 1) & 23u];
    return 0xFFFFu;
}

void X68000Video::write_crtc(uint32_t offset, uint16_t value) {
    if ((offset & ~1u) == 0x480u) {
        operation_port_ = static_cast<uint8_t>(value);
        return;
    }
    if (offset >= 48u) return;
    crtc_[(offset >> 1) & 23u] = value;
    update_timing();
}

uint16_t X68000Video::read_video_register(uint32_t offset) const {
    const uint32_t index = (offset >> 1) & 0x0FFFu;
    return video_registers_[index];
}

void X68000Video::write_video_register(uint32_t offset, uint16_t value) {
    const uint32_t index = (offset >> 1) & 0x0FFFu;
    video_registers_[index] = value;
}

uint16_t X68000Video::read_sprite_register(uint32_t offset) const {
    return sprite_registers_[(offset >> 1) & 0x3FFFu];
}

void X68000Video::write_sprite_register(uint32_t offset, uint16_t value) {
    sprite_registers_[(offset >> 1) & 0x3FFFu] = value;
}

void X68000Video::set_palette(uint8_t index, uint32_t argb) noexcept {
    palette_[index] = argb | 0xFF000000u;
}

void X68000Video::update_timing() noexcept {
    horizontal_total_ = (static_cast<uint32_t>(crtc_[0]) + 1u) * 8u;
    vertical_total_ = static_cast<uint32_t>(crtc_[4]) + 1u;
    visible_width_ = std::clamp<uint32_t>(
        (static_cast<uint32_t>(crtc_[3]) > crtc_[2])
            ? (static_cast<uint32_t>(crtc_[3] - crtc_[2]) * 8u)
            : 1u, 1u, 1024u);
    visible_height_ = std::clamp<uint32_t>(
        (static_cast<uint32_t>(crtc_[7]) > crtc_[6])
            ? static_cast<uint32_t>(crtc_[7] - crtc_[6])
            : 1u, 1u, 1024u);
    if ((crtc_[20] & 0x0Cu) == 0x08u)
        visible_height_ = std::min<uint32_t>(visible_height_ * 2u, 1024u);
}

bool X68000Video::in_vblank(uint32_t scanline) const noexcept {
    return scanline < crtc_[6] || scanline >= crtc_[7];
}

uint8_t X68000Video::bus_read8(void* context, uint32_t offset) {
    auto& self = *static_cast<X68000Video*>(context);
    const uint16_t word = self.read_crtc(offset & ~1u);
    return (offset & 1u) ? static_cast<uint8_t>(word) : static_cast<uint8_t>(word >> 8);
}
uint16_t X68000Video::bus_read16(void* context, uint32_t offset) {
    return static_cast<X68000Video*>(context)->read_crtc(offset);
}
void X68000Video::bus_write8(void* context, uint32_t offset, uint8_t value) {
    auto& self = *static_cast<X68000Video*>(context);
    uint16_t old = self.read_crtc(offset & ~1u);
    if (offset & 1u) old = static_cast<uint16_t>((old & 0xFF00u) | value);
    else old = static_cast<uint16_t>((old & 0x00FFu) | (static_cast<uint16_t>(value) << 8));
    self.write_crtc(offset & ~1u, old);
}
void X68000Video::bus_write16(void* context, uint32_t offset, uint16_t value) {
    static_cast<X68000Video*>(context)->write_crtc(offset, value);
}
uint8_t X68000Video::video_read8(void* context, uint32_t offset) {
    auto& self = *static_cast<X68000Video*>(context);
    const uint16_t word = self.read_video_register(offset & ~1u);
    return (offset & 1u) ? static_cast<uint8_t>(word) : static_cast<uint8_t>(word >> 8);
}
uint16_t X68000Video::video_read16(void* context, uint32_t offset) {
    return static_cast<X68000Video*>(context)->read_video_register(offset);
}
void X68000Video::video_write8(void* context, uint32_t offset, uint8_t value) {
    auto& self = *static_cast<X68000Video*>(context);
    uint16_t old = self.read_video_register(offset & ~1u);
    if (offset & 1u) old = static_cast<uint16_t>((old & 0xFF00u) | value);
    else old = static_cast<uint16_t>((old & 0x00FFu) | (static_cast<uint16_t>(value) << 8));
    self.write_video_register(offset & ~1u, old);
}
void X68000Video::video_write16(void* context, uint32_t offset, uint16_t value) {
    static_cast<X68000Video*>(context)->write_video_register(offset, value);
}
uint8_t X68000Video::sprite_read8(void* context, uint32_t offset) {
    auto& self = *static_cast<X68000Video*>(context);
    const uint16_t word = self.read_sprite_register(offset & ~1u);
    return (offset & 1u) ? static_cast<uint8_t>(word) : static_cast<uint8_t>(word >> 8);
}
uint16_t X68000Video::sprite_read16(void* context, uint32_t offset) {
    return static_cast<X68000Video*>(context)->read_sprite_register(offset);
}
void X68000Video::sprite_write8(void* context, uint32_t offset, uint8_t value) {
    auto& self = *static_cast<X68000Video*>(context);
    uint16_t old = self.read_sprite_register(offset & ~1u);
    if (offset & 1u) old = static_cast<uint16_t>((old & 0xFF00u) | value);
    else old = static_cast<uint16_t>((old & 0x00FFu) | (static_cast<uint16_t>(value) << 8));
    self.write_sprite_register(offset & ~1u, old);
}
void X68000Video::sprite_write16(void* context, uint32_t offset, uint16_t value) {
    static_cast<X68000Video*>(context)->write_sprite_register(offset, value);
}

uint16_t X68000Video::text_pixel(const Bus& bus, uint32_t x, uint32_t y) const {
    const uint32_t hstart = static_cast<uint32_t>(crtc_[2]) * 8u + 1u;
    const uint32_t vstart = static_cast<uint32_t>(crtc_[6]) + 1u;
    const uint32_t xscr = (static_cast<uint32_t>(crtc_[10]) + x) & 0x3FFu;
    uint32_t ylocal = (y + vstart) & 0x3FFu;
    if ((crtc_[20] & 0x1Eu) == 0x10u) ylocal >>= 1;
    ylocal = (ylocal + crtc_[11]) & 0x3FFu;
    const uint32_t word_offset = ((ylocal * 64u) + ((xscr >> 4) & 0x7Fu)) & 0xFFFFu;
    const uint32_t bit = 15u - (xscr & 15u);
    uint16_t pixel = 0;
    for (uint32_t plane = 0; plane < 4; ++plane) {
        const uint32_t address = Bus::kTextVramStart + plane * 0x20000u + word_offset * 2u;
        pixel |= static_cast<uint16_t>(((bus.read16(address) >> bit) & 1u) << plane);
    }
    if (pixel == 0 && (video_registers_[1] & 0x0C00u) != 0x0800u) return 0xFFFFu;
    (void)hstart;
    return pixel;
}

uint32_t X68000Video::rgb555(uint16_t raw) noexcept {
    const uint32_t intensity = raw & 1u;
    const uint32_t r6 = (((raw >> 5) & 0x3Eu) | intensity);
    const uint32_t g6 = (((raw >> 10) & 0x3Eu) | intensity);
    const uint32_t b6 = (((raw >> 0) & 0x3Eu) | intensity);
    const uint32_t r = (r6 << 2) | (r6 >> 4);
    const uint32_t g = (g6 << 2) | (g6 >> 4);
    const uint32_t b = (b6 << 2) | (b6 >> 4);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

uint32_t X68000Video::rgb332(uint8_t raw) noexcept {
    const uint32_t r3 = (raw >> 5) & 7u;
    const uint32_t g3 = (raw >> 2) & 7u;
    const uint32_t b2 = raw & 3u;
    const uint32_t r = (r3 << 5) | (r3 << 2) | (r3 >> 1);
    const uint32_t g = (g3 << 5) | (g3 << 2) | (g3 >> 1);
    const uint32_t b = (b2 << 6) | (b2 << 4) | (b2 << 2) | b2;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

uint32_t X68000Video::graphics_pixel(const Bus& bus, uint32_t x, uint32_t y) const {
    const uint16_t mode = crtc_[20];
    const uint32_t xmask = (mode & 0x0400u) ? 0x3FFu : 0x1FFu;
    const uint32_t ymask = xmask;
    if (mode & 0x0400u) {
        const uint32_t sx = (x + crtc_[12]) & xmask;
        const uint32_t sy = (y + crtc_[13]) & ymask;
        const uint32_t line = sy * 1024u;
        const uint32_t quadrant = line & 0xC0000u;
        const uint32_t word_offset = (line - quadrant) + sx;
        const uint16_t raw = bus.read16(Bus::kGraphicsVramStart + word_offset * 2u);
        const uint32_t shift = ((quadrant >> 18) & 3u) * 4u;
        const uint32_t color = (raw >> shift) & 0x0Fu;
        return color == 0 ? 0u : palette_[color];
    }

    const uint32_t color_mode = (mode >> 8) & 3u;
    const uint32_t pixel = (((y + crtc_[13]) & ymask) * 512u) +
                           ((x + crtc_[12]) & xmask);

    if (color_mode == 3u) {
        return rgb555(bus.read16(Bus::kGraphicsVramStart + pixel * 2u));
    }
    if (color_mode == 1u) {
        const uint32_t first = bus.read8(Bus::kGraphicsVramStart + pixel);
        const uint32_t second = bus.read8(Bus::kGraphicsVramStart + 0x80000u + pixel);
        const uint8_t index = static_cast<uint8_t>((second << 4) | (first & 0x0Fu));
        return index == 0 ? 0u : palette_[index];
    }

    // Four 16-colour bitmap pages with independent scroll values.
    uint32_t result = 0;
    for (uint32_t layer = 0; layer < 4; ++layer) {
        const uint32_t sx = (x + crtc_[12 + layer * 2]) & 0x1FFu;
        const uint32_t sy = (y + crtc_[13 + layer * 2]) & 0x1FFu;
        const uint32_t offset = layer * 0x80000u + ((sy * 512u + sx) * 2u);
        const uint16_t word = bus.read16(Bus::kGraphicsVramStart + offset);
        const uint32_t index = word & 0x0Fu;
        if (index != 0)
            result = palette_[index];
    }
    return result;
}

uint8_t X68000Video::sprite_pixel(const Bus& bus, uint8_t tile, uint32_t x, uint32_t y) const {
    const uint32_t base = Bus::kSpriteVramStart + static_cast<uint32_t>(tile) * 128u;
    const uint32_t bit_offset = y * 32u + kSpriteXOffsets[x & 15u];
    uint8_t color = 0;
    for (uint32_t plane = 0; plane < 4; ++plane) {
        const uint32_t address = base + (bit_offset + plane) / 8u;
        const uint32_t bit = 7u - ((bit_offset + plane) & 7u);
        color |= static_cast<uint8_t>(((bus.read8(address) >> bit) & 1u) << plane);
    }
    return color;
}

void X68000Video::draw_sprites(const Bus& bus, uint32_t* pixels, uint32_t width, uint32_t height,
                               uint32_t origin_x, uint32_t origin_y) const {
    std::array<uint8_t, 1024> per_scanline{};
    for (uint32_t priority = 1; priority <= 3; ++priority) {
        for (uint32_t index = 0; index < 128; ++index) {
            const uint32_t reg = index * 4u;
            const uint16_t xreg = sprite_registers_[reg];
            const uint16_t yreg = sprite_registers_[reg + 1u];
            const uint16_t attr = sprite_registers_[reg + 2u];
            const uint16_t control = sprite_registers_[reg + 3u];
            if ((control & 3u) != priority) continue;

            int32_t sx = static_cast<int32_t>(xreg & 0x03FFu) - 16;
            int32_t sy = static_cast<int32_t>(yreg & 0x03FFu) - 16;
            if (sx >= static_cast<int32_t>(width) || sy >= static_cast<int32_t>(height) ||
                sx <= -16 || sy <= -16)
                continue;

            const uint8_t tile = static_cast<uint8_t>(attr);
            const uint32_t palette_base = ((attr >> 8) & 0x0Fu) * 16u;
            const bool flip_x = (attr & 0x4000u) != 0;
            const bool flip_y = (attr & 0x8000u) != 0;

            for (uint32_t py = 0; py < 16; ++py) {
                const int32_t dy = sy + static_cast<int32_t>(py);
                if (dy < 0 || dy >= static_cast<int32_t>(height)) continue;
                const uint32_t scanline = static_cast<uint32_t>(dy);
                if (per_scanline[scanline] >= 16) continue;

                bool drew = false;
                for (uint32_t px = 0; px < 16; ++px) {
                    const int32_t dx = sx + static_cast<int32_t>(px);
                    if (dx < 0 || dx >= static_cast<int32_t>(width)) continue;
                    const uint32_t tx = flip_x ? 15u - px : px;
                    const uint32_t ty = flip_y ? 15u - py : py;
                    const uint8_t value = sprite_pixel(bus, tile, tx, ty);
                    if (value == 0) continue;
                    pixels[static_cast<std::size_t>(dy) * width + static_cast<uint32_t>(dx)] =
                        palette_[palette_base + value];
                    drew = true;
                }
                if (drew) ++per_scanline[scanline];
            }
        }
    }
    (void)origin_x;
    (void)origin_y;
}

void X68000Video::render(const Bus& bus, uint32_t* argb, uint32_t width, uint32_t height) const {
    if (argb == nullptr || width == 0 || height == 0) return;
    std::fill(argb, argb + static_cast<std::size_t>(width) * height, kArgbBlack);

    const uint32_t render_width = std::min(width, visible_width_);
    const uint32_t render_height = std::min(height, visible_height_);
    for (uint32_t y = 0; y < render_height; ++y) {
        for (uint32_t x = 0; x < render_width; ++x) {
            const uint32_t gfx = graphics_pixel(bus, x, y);
            if (gfx != 0)
                argb[static_cast<std::size_t>(y) * width + x] = gfx;
        }
    }

    draw_sprites(bus, argb, render_width, render_height,
                 static_cast<uint32_t>(crtc_[2]) * 8u + 1u,
                 static_cast<uint32_t>(crtc_[6]) + 1u);

    for (uint32_t y = 0; y < render_height; ++y) {
        for (uint32_t x = 0; x < render_width; ++x) {
            const uint16_t index = text_pixel(bus, x, y);
            if (index != 0xFFFFu)
                argb[static_cast<std::size_t>(y) * width + x] = palette_[index & 0x0Fu];
        }
    }
}

} // namespace kixsharp
