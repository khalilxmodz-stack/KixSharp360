#ifdef NDEBUG
#undef NDEBUG
#endif

#include "kixsharp/bus.hpp"
#include "kixsharp/video.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

using namespace kixsharp;

static void test_memory_mapped_crtc() {
    Bus bus;
    X68000Video video;
    assert(video.attach(bus));

    bus.write16(X68000Video::kCrtcBase, 143);
    bus.write16(X68000Video::kCrtcBase + 4, 28);
    bus.write16(X68000Video::kCrtcBase + 6, 124);

    assert(bus.read16(X68000Video::kCrtcBase) == 143);
    assert(video.horizontal_total() == 1152);
    assert(video.visible_width() == 768);

    // The palette windows precede the video controller in the hardware map.
    bus.write16(X68000Video::kGfxPaletteBase, 0x7C01u);
    assert(bus.read16(X68000Video::kGfxPaletteBase) == 0x7C01u);
    bus.write16(X68000Video::kVideoBase + 0x0200u, 0x0040u);
    assert(bus.read16(X68000Video::kVideoBase + 0x0200u) == 0x0040u);
}

static void test_text_plane_render() {
    Bus bus;
    X68000Video video;
    assert(video.attach(bus));
    video.set_palette(1, 0xFFFF0000u);

    // The text layer is enabled through video-controller register 2 at E82400+0x200.
    bus.write16(X68000Video::kVideoBase + 0x0200u, 0x0020u);
    // First pixel of the first visible text scanline, plane 0.
    const uint32_t first_visible_row = 0;
    const uint32_t word_offset = first_visible_row * 64u;
    bus.write16(Bus::kTextVramStart + word_offset * 2u, 0x8000u);

    std::vector<uint32_t> frame(video.visible_width() * video.visible_height());
    video.render(bus, frame.data(), video.visible_width(), video.visible_height());
    assert(frame[0] == 0xFFFF0000u);
}

static void test_gfx_layer_and_sprite_pixels() {
    Bus bus;
    X68000Video video;
    assert(video.attach(bus));
    video.set_palette(1, 0xFF00FF00u);
    video.set_palette(2, 0xFF0000FFu);

    // Enable 16-colour graphics page 0 and the sprite/PCG controller.
    bus.write16(X68000Video::kVideoBase + 0x0200u, 0x0041u);
    // Layer 0, pixel (0,0): the low nibble is palette index 1.
    bus.write16(Bus::kGraphicsVramStart, 0x0001u);

    // Sprite 0 is at (0,0), 16x16 tile zero, priority 1.
    bus.write16(X68000Video::kSpriteRegisterBase, 16);
    bus.write16(X68000Video::kSpriteRegisterBase + 2, 16);
    bus.write16(X68000Video::kSpriteRegisterBase + 4, 0);
    bus.write16(X68000Video::kSpriteRegisterBase + 6, 1);

    // Plane zero, top-left tile pixel, using the X68000 16x16 PCG bit layout.
    bus.write8(Bus::kSpriteVramStart + 1, 0x40);

    std::vector<uint32_t> frame(video.visible_width() * video.visible_height());
    video.render(bus, frame.data(), video.visible_width(), video.visible_height());
    assert(frame[0] == 0xFF0000FFu); // Sprite palette entry 2 is composed over graphics entry 1.
}

int main() {
    test_memory_mapped_crtc();
    test_text_plane_render();
    test_gfx_layer_and_sprite_pixels();
    std::cout << "KixSharp360 video tests passed\n";
    return 0;
}
