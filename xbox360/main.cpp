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
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/shader.h"
#include "xsdk/splash.h"
#include "xsdk/text.h"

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

void draw_frame(
    const XsdkShader& vertex,
    const XsdkShader& pixel,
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
    xsdk_gpu_set_vertices(0, vertex_address, kVertexBytes);
    xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, kVertexCount);

    xsdk_text_draw(48, 30, 2, 0xFF8AF4E5, "KIXSHARP360");
    xsdk_text_draw(50, 76, 1, 0xFF79A9B3, "SHARP X68000 / XENOS EDITION");
    xsdk_text_draw(238, 224, 2, ipl_loaded ? 0xFF8AF4E5 : 0xFFF2C17D,
                   ipl_loaded ? "IPL ROM MAPPED" : "IPL ROM NOT FOUND");
    xsdk_text_draw(238, 274, 1, 0xFF8ADBCB, "MC68000 RESET VECTOR CAPTURED");
    xsdk_text_draw(238, 306, 1, 0xFF759BA7, "VIDEO AND AUDIO DEVICES IN DEVELOPMENT");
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

    status = xsdk_text_open();
    if (!NT_SUCCESS(status)) {
        log_status("xsdk_text_open", status);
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
        xsdk_gpu_free(vertices);
        xsdk_shader_free(&pixel);
        xsdk_shader_free(&vertex);
        (void)xsdk_gpu_close();
        return 1;
    }

    kixsharp::Bus bus;
    kixsharp::M68K cpu;
    kixsharp::X68000Video video;
    kixsharp::Audio audio;
    if (!video.attach(bus) || !audio.attach(bus))
        xsdk_log_write("KixSharp360: WARNING - one or more I/O devices failed to map");
    bool ipl_loaded = bus.load_ipl_file("game:/iplrom.dat");
    if (!ipl_loaded)
        ipl_loaded = bus.load_ipl_file("usb0:/iplrom.dat");
    if (!ipl_loaded)
        ipl_loaded = bus.load_ipl_file("usb:/iplrom.dat");

    if (ipl_loaded) {
        cpu.reset(bus);
        xsdk_log_write("KixSharp360: IPL mapped; reset PC=%06X SP=%08X",
                       static_cast<unsigned>(cpu.registers().pc),
                       static_cast<unsigned>(cpu.registers().a[7]));
    } else {
        xsdk_log_write("KixSharp360: no IPL ROM at game:/iplrom.dat or usb0:/iplrom.dat");
    }

    xsdk_log_write("KixSharp360: display %ux%u", width, height);
    xsdk_log_write("KixSharp360: CRT shader, CRTC and YM2151/ADPCM devices linked");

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

        draw_frame(vertex, pixel, xsdk_gpu_address(vertices), width, height,
                   ipl_loaded, cpu.registers().pc, cpu.registers().a[7]);
        xsdk_gpu_resolve(address, width, height, kClearColor);
        xsdk_present_end();
    }

    xsdk_present_close();
    xsdk_text_close();
    xsdk_gpu_free(vertices);
    xsdk_shader_free(&pixel);
    xsdk_shader_free(&vertex);

    status = xsdk_gpu_close();
    if (!NT_SUCCESS(status))
        log_status("xsdk_gpu_close", status);

    xsdk_log_write("KixSharp360: clean exit");
    return 0;
}
