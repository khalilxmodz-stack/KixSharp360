#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "KixSharp360_shaders.h"
#include "kixsharp/audio.hpp"
#include "kixsharp/bus.hpp"
#include "kixsharp/m68k.hpp"
#include "kixsharp/video.hpp"
#include "kixsharp/fdc.hpp"
#include "xsdk/audio.h"
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/shader.h"
#include "xsdk/splash.h"
#include "xsdk/text.h"
#include "xsdk/texture.h"

namespace {
constexpr uint32_t kBuffers = 2;
constexpr uint32_t kBeginTimeoutMs = 5000;
constexpr uint32_t kClearColor = 0xFF030914;
constexpr uint32_t kVertexCount = 6;
constexpr uint32_t kVertexBytes = kVertexCount * 2u * sizeof(float);

const float kFullscreenVertices[kVertexCount][2] = {
    {-1.0f, -1.0f}, { 1.0f, -1.0f}, { 1.0f,  1.0f},
    {-1.0f, -1.0f}, { 1.0f,  1.0f}, {-1.0f,  1.0f}
};

void log_status(const char* operation, NTSTATUS status)
{
    xsdk_log_write("KixSharp360: %s failed: 0x%08X",
                   operation, static_cast<unsigned>(status));
}

bool open_shaders(XsdkShader& vertex, XsdkShader& pixel)
{
    NTSTATUS status = xsdk_shader_load(
        &vertex, crt_vert.container, crt_vert.container_bytes);
    if (!NT_SUCCESS(status)) {
        log_status("load CRT vertex shader", status);
        return false;
    }

    status = xsdk_shader_load(
        &pixel, crt_frag.container, crt_frag.container_bytes);
    if (!NT_SUCCESS(status)) {
        log_status("load CRT pixel shader", status);
        xsdk_shader_free(&vertex);
        return false;
    }

    XsdkVertexElement element{};
    element.usage = XSDK_USAGE_POSITION;
    element.format = XSDK_VERTEX_FLOAT2;
    element.offset_bytes = 0;
    const uint32_t strides[] = {2u * static_cast<uint32_t>(sizeof(float))};
    status = xsdk_shader_set_vertex_layout(&vertex, &element, 1, strides);
    if (!NT_SUCCESS(status)) {
        log_status("set CRT vertex layout", status);
        xsdk_shader_free(&pixel);
        xsdk_shader_free(&vertex);
        return false;
    }
    return true;
}

volatile uint32_t* create_vertices()
{
    volatile uint32_t* memory = xsdk_gpu_alloc(kVertexBytes);
    if (!memory) {
        xsdk_log_write("KixSharp360: GPU vertex allocation failed");
        return nullptr;
    }

    uint32_t words[kVertexBytes / sizeof(uint32_t)]{};
    std::memcpy(words, kFullscreenVertices, sizeof(kFullscreenVertices));
    for (uint32_t i = 0; i < kVertexBytes / sizeof(uint32_t); ++i)
        memory[i] = words[i];

    xsdk_gpu_invalidate(xsdk_gpu_address(memory), kVertexBytes);
    return memory;
}

void feed_console_audio(kixsharp::Audio& audio, uint64_t& source_remainder)
{
    float* frame = nullptr;
    if (!NT_SUCCESS(xsdk_audio_next_frame(2, &frame)) || frame == nullptr)
        return;

    constexpr uint32_t kOutputSamples = XSDK_AUDIO_FRAME_SAMPLES;
    constexpr uint32_t kMaxSourceSamples = 340;
    const uint64_t accumulated =
        source_remainder + static_cast<uint64_t>(kOutputSamples) * audio.sample_rate();
    const uint32_t source_samples = static_cast<uint32_t>(accumulated / XSDK_AUDIO_RATE_HZ);
    source_remainder = accumulated % XSDK_AUDIO_RATE_HZ;
    const uint32_t count = std::clamp<uint32_t>(source_samples, 1u, kMaxSourceSamples);

    std::array<int16_t, kMaxSourceSamples * 2u> native{};
    audio.render_stereo(native.data(), count);

    for (uint32_t i = 0; i < kOutputSamples; ++i) {
        const float source = static_cast<float>(i) *
            static_cast<float>(count - 1u) / static_cast<float>(kOutputSamples - 1u);
        const uint32_t index = static_cast<uint32_t>(source);
        const float fraction = source - static_cast<float>(index);
        const uint32_t next = (index + 1u < count) ? index + 1u : index;
        const float left = (static_cast<float>(native[index * 2u]) * (1.0f - fraction) +
                            static_cast<float>(native[next * 2u]) * fraction) / 32768.0f;
        const float right = (static_cast<float>(native[index * 2u + 1u]) * (1.0f - fraction) +
                             static_cast<float>(native[next * 2u + 1u]) * fraction) / 32768.0f;

        frame[XSDK_AUDIO_FRONT_LEFT * kOutputSamples + i] = left;
        frame[XSDK_AUDIO_FRONT_RIGHT * kOutputSamples + i] = right;
        frame[XSDK_AUDIO_CENTER * kOutputSamples + i] = 0.0f;
        frame[XSDK_AUDIO_LOW_FREQUENCY * kOutputSamples + i] = 0.0f;
        frame[XSDK_AUDIO_BACK_LEFT * kOutputSamples + i] = 0.0f;
        frame[XSDK_AUDIO_BACK_RIGHT * kOutputSamples + i] = 0.0f;
    }
    xsdk_audio_queue_frame();
}

void draw_frame(
    const XsdkShader& vertex,
    const XsdkShader& pixel,
    const XsdkTexture& screen_texture,
    const XsdkSamplerState& screen_sampler,
    uint32_t vertex_address,
    uint32_t width,
    uint32_t height,
    bool ipl_loaded,
    uint32_t reset_pc,
    uint32_t initial_sp)
{
    xsdk_gpu_set_target(width, height);
    xsdk_gpu_set_shaders(&vertex, &pixel);
    xsdk_built_shader_set_literals(&crt_vert);
    xsdk_built_shader_set_literals(&crt_frag);
    xsdk_gpu_set_texture(CRT_FRAG_SAMPLER_0_0, &screen_texture, &screen_sampler);
    xsdk_gpu_set_vertices(0, vertex_address, kVertexBytes);
    xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, kVertexCount);

    xsdk_text_draw(48, 30, 2, 0xFF8AF4E5, "KIXSHARP360");
    xsdk_text_draw(50, 76, 1, 0xFF79A9B3, "SHARP X68000 / XENOS EDITION");
    xsdk_text_draw(238, 224, 2, ipl_loaded ? 0xFF8AF4E5 : 0xFFF2C17D,
                   ipl_loaded ? "IPL ROM MAPPED" : "IPL ROM NOT FOUND");
    xsdk_text_draw(238, 274, 1, 0xFF8ADBCB, "MC68000 RESET VECTOR CAPTURED");
    xsdk_text_draw(238, 306, 1, 0xFF759BA7, "LIVE X68000 FRAMEBUFFER / PCG LAYERS");
    xsdk_text_draw(238, 340, 1, 0xFF759BA7, "YM2151 + MSM6258 AUDIO MIX");
    char cpu_line[48]{};
    std::snprintf(cpu_line, sizeof(cpu_line), "RESET PC %06X  SP %08X",
                  static_cast<unsigned>(reset_pc & kixsharp::Bus::kAddressMask),
                  static_cast<unsigned>(initial_sp));
    xsdk_text_draw(238, 340, 1, 0xFF789DA8, cpu_line);
    xsdk_text_draw(238, 368, 1, 0xFF789DA8, "CRT: SCANLINES / PHOSPHOR / VIGNETTE");
    xsdk_text_draw(238, 404, 1, 0xFF789DA8, "RENDER PATH: XENOS GPU");
    xsdk_text_draw(1010, 150, 1, 0xFF82B8C0, "MACHINE");
    xsdk_text_draw(1010, 184, 2, 0xFF8AF4E5, "X68000");
    xsdk_text_draw(1010, 222, 1, 0xFF789DA8, "MOTOROLA 68000");
    xsdk_text_draw(1010, 320, 1, 0xFF82B8C0, "EMULATION");
    xsdk_text_draw(1010, 354, 2, ipl_loaded ? 0xFF8AF4E5 : 0xFFF2C17D,
                   ipl_loaded ? "IPL READY" : "BOOT WAIT");
    xsdk_text_draw(1010, 392, 1, 0xFF789DA8,
                   ipl_loaded ? "RESET VECTOR READ" : "IPL NOT MOUNTED");
    xsdk_text_draw(1010, 464, 1, 0xFF82B8C0, "SYSTEM");
    xsdk_text_draw(1010, 500, 1, 0xFF8AF4E5, "CORE LINKED");
    xsdk_text_draw(1010, 528, 1, 0xFF8AF4E5, "GPU CRT ACTIVE");
    xsdk_text_draw(1010, 556, 1, 0xFFF2C17D, "GAME BOOT NOT READY");
    xsdk_text_draw(56, 654, 1, 0xFF80AAB4,
                   "RGH / XEX  -  VBLANK PACED  -  PRESS BACK TO EXIT");
}
} // namespace

int main()
{
    xsdk_log_write("KixSharp360: starting Sharp X68000 emulator shell");
    (void)xsdk_splash_show(1000);

    NTSTATUS status = xsdk_gpu_open();
    if (!NT_SUCCESS(status)) {
        log_status("xsdk_gpu_open", status);
        return 1;
    }

    XsdkShader vertex{};
    XsdkShader pixel{};
    if (!open_shaders(vertex, pixel)) {
        (void)xsdk_gpu_close();
        return 1;
    }

    volatile uint32_t* const vertices = create_vertices();
    if (!vertices) {
        xsdk_shader_free(&pixel);
        xsdk_shader_free(&vertex);
        (void)xsdk_gpu_close();
        return 1;
    }

    constexpr uint32_t kEmulatedWidth = 768;
    constexpr uint32_t kEmulatedHeight = 512;
    XsdkTexture screen_texture{};
    status = xsdk_texture_create(&screen_texture, XSDK_FORMAT_A8R8G8B8,
                                 kEmulatedWidth, kEmulatedHeight, 1, true);
    if (!NT_SUCCESS(status)) {
        log_status("xsdk_texture_create", status);
        xsdk_gpu_free(vertices);
        xsdk_shader_free(&pixel);
        xsdk_shader_free(&vertex);
        (void)xsdk_gpu_close();
        return 1;
    }

    XsdkSampler screen_sampler{};
    screen_sampler.mag_filter = XSDK_FILTER_POINT;
    screen_sampler.min_filter = XSDK_FILTER_POINT;
    screen_sampler.mip_filter = XSDK_FILTER_POINT;
    screen_sampler.address_u = XSDK_ADDRESS_CLAMP;
    screen_sampler.address_v = XSDK_ADDRESS_CLAMP;
    screen_sampler.level_count = 1;
    XsdkSamplerState screen_sampler_state{};
    xsdk_texture_sampler_state(&screen_sampler_state, &screen_sampler);

    status = xsdk_text_open();
    if (!NT_SUCCESS(status)) {
        log_status("xsdk_text_open", status);
        xsdk_texture_free(&screen_texture);
        xsdk_gpu_free(vertices);
        xsdk_shader_free(&pixel);
        xsdk_shader_free(&vertex);
        (void)xsdk_gpu_close();
        return 1;
    }

    uint32_t width = 0;
    uint32_t height = 0;
    status = xsdk_present_open(XSDK_DISPLAY_720P, kBuffers, 1, &width, &height);
    if (!NT_SUCCESS(status)) {
        log_status("xsdk_present_open", status);
        xsdk_text_close();
        xsdk_texture_free(&screen_texture);
        xsdk_gpu_free(vertices);
        xsdk_shader_free(&pixel);
        xsdk_shader_free(&vertex);
        (void)xsdk_gpu_close();
        return 1;
    }

    // The video framebuffer is static to keep a 1.5 MiB pixel array off the small title stack.
    static std::array<uint32_t, kEmulatedWidth * kEmulatedHeight> emulated_frame{};
    kixsharp::Bus bus;
    kixsharp::M68K cpu;
    kixsharp::X68000Video video;
    kixsharp::Audio audio;
    kixsharp::FloppyController floppy;

    const bool video_mapped = video.attach(bus);
    const bool audio_mapped = audio.attach(bus);
    const bool floppy_mapped = floppy.attach(bus);
    if (!video_mapped || !audio_mapped || !floppy_mapped)
        xsdk_log_write("KixSharp360: one or more device mappings failed");

    bool floppy0_loaded = floppy.mount_floppy(0, "game:/fd0.img");
    if (!floppy0_loaded) floppy0_loaded = floppy.mount_floppy(0, "usb0:/fd0.img");
    if (!floppy0_loaded) floppy0_loaded = floppy.mount_floppy(0, "usb:/fd0.img");
    bool floppy1_loaded = floppy.mount_floppy(1, "game:/fd1.img");
    if (!floppy1_loaded) floppy1_loaded = floppy.mount_floppy(1, "usb0:/fd1.img");
    if (!floppy1_loaded) floppy1_loaded = floppy.mount_floppy(1, "usb:/fd1.img");

    const NTSTATUS audio_status = xsdk_audio_open(XSDK_AUDIO_FRAMES_AHEAD_DEFAULT);
    const bool console_audio_open = NT_SUCCESS(audio_status);
    if (!console_audio_open)
        log_status("xsdk_audio_open", audio_status);

    bool ipl_loaded = bus.load_ipl_file("game:/iplrom.dat");
    if (!ipl_loaded) ipl_loaded = bus.load_ipl_file("usb0:/iplrom.dat");
    if (!ipl_loaded) ipl_loaded = bus.load_ipl_file("usb:/iplrom.dat");
    if (ipl_loaded) {
        cpu.reset(bus);
        xsdk_log_write("KixSharp360: IPL mapped; reset PC=%06X SP=%08X",
                       static_cast<unsigned>(cpu.registers().pc),
                       static_cast<unsigned>(cpu.registers().a[7]));
    } else {
        xsdk_log_write("KixSharp360: no IPL ROM at game:/iplrom.dat or usb0:/iplrom.dat");
    }
    xsdk_log_write("KixSharp360: floppy images drive0=%u drive1=%u",
                   floppy0_loaded ? 1u : 0u, floppy1_loaded ? 1u : 0u);

    xsdk_log_write("KixSharp360: display %ux%u", width, height);
    xsdk_log_write("KixSharp360: CRT shader, CRTC and YM2151/ADPCM devices linked");

    uint32_t screen_texture_fence = 0;
    for (;;) {
        INPUT_STATE input{};
        if (XamInputGetState(0, 0, &input) == ERROR_SUCCESS &&
            (input.gamepad.buttons & INPUT_GAMEPAD_BACK) != 0)
            break;

        uint32_t address = 0;
        status = xsdk_present_begin(&address, kBeginTimeoutMs);
        if (!NT_SUCCESS(status)) {
            log_status("xsdk_present_begin", status);
            break;
        }

        static uint32_t guest_cycle_remainder = 0;
        static uint64_t audio_source_remainder = 0;
        static uint32_t presented_frames = 0;
        if (ipl_loaded && !cpu.halted()) {
            // A 10 MHz guest clock, independent of the UI's 60 Hz presentation.
            guest_cycle_remainder += 10000000u;
            const uint32_t budget = guest_cycle_remainder / 60u;
            guest_cycle_remainder %= 60u;
            (void)cpu.run_cycles(bus, budget);
            const uint8_t irq = floppy.interrupt_pending() ? 1u : (audio.fm_irq() ? 2u : 0u);
            cpu.set_irq_level(irq);
        }
        if (console_audio_open) {
            // 25 blocks over 8 presentations averages 48 kHz at 60 Hz.
            const uint32_t blocks = (presented_frames % 8u == 7u) ? 4u : 3u;
            for (uint32_t block = 0; block < blocks; ++block)
                feed_console_audio(audio, audio_source_remainder);
        }
        ++presented_frames;

        // Do not overwrite the streaming texture while the previous frame's draw still samples it.
        if (screen_texture_fence != 0) {
            status = xsdk_gpu_wait(screen_texture_fence, 1000);
            if (!NT_SUCCESS(status)) {
                log_status("xsdk_gpu_wait before video upload", status);
                break;
            }
        }

        video.render(bus, emulated_frame.data(), kEmulatedWidth, kEmulatedHeight);
        xsdk_texture_upload(&screen_texture, 0, emulated_frame.data(),
                            kEmulatedWidth * static_cast<uint32_t>(sizeof(uint32_t)));
        xsdk_gpu_invalidate(screen_texture.address, screen_texture.size_bytes);

        draw_frame(vertex, pixel, screen_texture, screen_sampler_state,
                   xsdk_gpu_address(vertices), width, height,
                   ipl_loaded, cpu.registers().pc, cpu.registers().a[7]);
        xsdk_gpu_resolve(address, width, height, kClearColor);
        screen_texture_fence = xsdk_gpu_fence();
        xsdk_present_end();
    }

    xsdk_present_close();
    if (console_audio_open) {
        status = xsdk_audio_close();
        if (!NT_SUCCESS(status))
            log_status("xsdk_audio_close", status);
    }
    xsdk_text_close();
    xsdk_texture_free(&screen_texture);
    xsdk_gpu_free(vertices);
    xsdk_shader_free(&pixel);
    xsdk_shader_free(&vertex);

    status = xsdk_gpu_close();
    if (!NT_SUCCESS(status))
        log_status("xsdk_gpu_close", status);

    xsdk_log_write("KixSharp360: clean exit");
    return 0;
}
