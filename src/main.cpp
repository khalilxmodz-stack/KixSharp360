#include "kixsharp/audio.hpp"
#include "kixsharp/bus.hpp"
#include "kixsharp/m68k.hpp"
#include "kixsharp/video.hpp"
#include "kixsharp/fdc.hpp"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

namespace {
constexpr int kWidth = 1280;
constexpr int kHeight = 720;

using Glyph = std::array<uint8_t, 7>;

Glyph glyph_for(char ch) {
    switch (static_cast<char>(std::toupper(static_cast<unsigned char>(ch)))) {
    case 'A': return {14,17,17,31,17,17,17};
    case 'B': return {30,17,17,30,17,17,30};
    case 'C': return {14,17,16,16,16,17,14};
    case 'D': return {30,17,17,17,17,17,30};
    case 'E': return {31,16,16,30,16,16,31};
    case 'F': return {31,16,16,30,16,16,16};
    case 'G': return {14,17,16,23,17,17,15};
    case 'H': return {17,17,17,31,17,17,17};
    case 'I': return {14,4,4,4,4,4,14};
    case 'J': return {7,2,2,2,18,18,12};
    case 'K': return {17,18,20,24,20,18,17};
    case 'L': return {16,16,16,16,16,16,31};
    case 'M': return {17,27,21,21,17,17,17};
    case 'N': return {17,25,21,19,17,17,17};
    case 'O': return {14,17,17,17,17,17,14};
    case 'P': return {30,17,17,30,16,16,16};
    case 'Q': return {14,17,17,17,21,18,13};
    case 'R': return {30,17,17,30,20,18,17};
    case 'S': return {15,16,16,14,1,1,30};
    case 'T': return {31,4,4,4,4,4,4};
    case 'U': return {17,17,17,17,17,17,14};
    case 'V': return {17,17,17,17,17,10,4};
    case 'W': return {17,17,17,21,21,21,10};
    case 'X': return {17,17,10,4,10,17,17};
    case 'Y': return {17,17,10,4,4,4,4};
    case 'Z': return {31,1,2,4,8,16,31};
    case '0': return {14,17,19,21,25,17,14};
    case '1': return {4,12,4,4,4,4,14};
    case '2': return {14,17,1,2,4,8,31};
    case '3': return {30,1,1,14,1,1,30};
    case '4': return {2,6,10,18,31,2,2};
    case '5': return {31,16,16,30,1,1,30};
    case '6': return {14,16,16,30,17,17,14};
    case '7': return {31,1,2,4,8,8,8};
    case '8': return {14,17,17,14,17,17,14};
    case '9': return {14,17,17,15,1,1,14};
    case ':': return {0,4,4,0,4,4,0};
    case '.': return {0,0,0,0,0,4,4};
    case '-': return {0,0,0,31,0,0,0};
    case '/': return {1,2,2,4,8,8,16};
    default: return {0,0,0,0,0,0,0};
    }
}

void color(SDL_Renderer* renderer, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    SDL_SetRenderDrawColor(renderer, r, g, b, a);
}

void rect(SDL_Renderer* renderer, int x, int y, int w, int h,
          uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    color(renderer, r, g, b, a);
    SDL_Rect box{x, y, w, h};
    SDL_RenderFillRect(renderer, &box);
}

void outline(SDL_Renderer* renderer, int x, int y, int w, int h,
             uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    color(renderer, r, g, b, a);
    SDL_Rect box{x, y, w, h};
    SDL_RenderDrawRect(renderer, &box);
}

void text(SDL_Renderer* renderer, int x, int y, const std::string& value,
          int scale, uint8_t r, uint8_t g, uint8_t b) {
    color(renderer, r, g, b);
    int cursor = x;
    for (char ch : value) {
        const Glyph glyph = glyph_for(ch);
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if ((glyph[static_cast<std::size_t>(row)] & (1u << (4 - col))) != 0) {
                    SDL_Rect pixel{cursor + col * scale, y + row * scale, scale, scale};
                    SDL_RenderFillRect(renderer, &pixel);
                }
            }
        }
        cursor += 6 * scale;
    }
}

void draw_crt(SDL_Renderer* renderer, SDL_Texture* video_texture,
              uint32_t ticks, bool ipl_loaded, bool cpu_halted, uint32_t pc) {
    // Modern bezel with a restrained cyan edge light.
    rect(renderer, 153, 119, 804, 500, 6, 12, 23);
    rect(renderer, 158, 124, 794, 490, 14, 23, 39);
    outline(renderer, 158, 124, 794, 490, 49, 174, 190);
    rect(renderer, 178, 144, 754, 440, 2, 7, 13);
    rect(renderer, 188, 154, 734, 420, 5, 14, 20);

    // The display is a diagnostic canvas until the X68000 video devices are implemented.
    rect(renderer, 205, 171, 700, 390, 3, 12, 17);
    if (video_texture != nullptr) {
        SDL_Rect display{205, 171, 700, 390};
        SDL_RenderCopy(renderer, video_texture, nullptr, &display);
    } else {
        for (int y = 180; y < 555; y += 24)
            rect(renderer, 205, y, 700, 1, 12, 54, 61, 95);
        for (int x = 220; x < 900; x += 35)
            rect(renderer, x, 171, 1, 390, 8, 34, 42, 75);
    }
    const int sweep_y = 190 + static_cast<int>((ticks / 12) % 340);
    rect(renderer, 205, sweep_y, 700, 2, 22, 170, 173, 65);
    rect(renderer, 205, 171, 700, 390, 0, 0, 0, 18);

    text(renderer, 244, 220, "KIXSHARP360", 3, 120, 239, 231);
    text(renderer, 246, 260, "SHARP X68000 CORE", 2, 91, 182, 190);
    if (ipl_loaded) {
        text(renderer, 246, 330, "IPL ROM MAPPED", 2, 128, 231, 179);
        text(renderer, 246, 360, cpu_halted ? "CPU HALTED ON OPCODE" : "MC68000 CORE ACTIVE", 2,
             cpu_halted ? 255 : 128, cpu_halted ? 178 : 231, cpu_halted ? 120 : 179);
    } else {
        text(renderer, 246, 330, "NO IPL ROM LOADED", 2, 240, 197, 118);
        text(renderer, 246, 360, "ADD --IPL PATH TO START", 1, 125, 166, 174);
    }
    char pc_line[40]{};
    std::snprintf(pc_line, sizeof(pc_line), "PC %06X", pc & 0x00FFFFFFu);
    text(renderer, 246, 410, pc_line, 2, 130, 171, 189);

    // CRT scanlines and a subtle edge falloff.
    color(renderer, 0, 0, 0, 54);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    for (int y = 172; y < 560; y += 3) SDL_RenderDrawLine(renderer, 205, y, 904, y);
    rect(renderer, 205, 171, 10, 390, 0, 0, 0, 50);
    rect(renderer, 895, 171, 10, 390, 0, 0, 0, 50);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);

    text(renderer, 190, 592, "ANALOG DISPLAY / SCANLINE FILTER", 1, 97, 156, 167);
}

void render_ui(SDL_Renderer* renderer, SDL_Texture* video_texture,
               uint32_t ticks, bool ipl_loaded, bool cpu_halted,
               uint32_t pc, unsigned fps) {
    color(renderer, 4, 8, 17);
    SDL_RenderClear(renderer);
    rect(renderer, 0, 0, kWidth, 80, 8, 15, 28);
    rect(renderer, 0, 78, kWidth, 2, 23, 157, 171);
    text(renderer, 40, 27, "KIXSHARP360", 3, 131, 244, 232);
    text(renderer, 350, 33, "X68000 EMULATION STATION", 1, 120, 153, 174);
    text(renderer, 1080, 30, "60HZ UI", 1, 123, 226, 192);

    // Left instrument rail.
    rect(renderer, 40, 125, 92, 486, 9, 18, 32);
    outline(renderer, 40, 125, 92, 486, 31, 82, 96);
    text(renderer, 57, 151, "SYS", 1, 103, 181, 190);
    rect(renderer, 59, 183, 54, 3, 26, 181, 176);
    text(renderer, 57, 220, "CPU", 1, 135, 174, 184);
    text(renderer, 57, 245, "68K", 1, 136, 220, 208);
    text(renderer, 57, 302, "GPU", 1, 135, 174, 184);
    text(renderer, 57, 327, "TODO", 1, 230, 187, 117);
    text(renderer, 57, 385, "SND", 1, 135, 174, 184);
    text(renderer, 57, 410, "TODO", 1, 230, 187, 117);
    text(renderer, 57, 470, "CRT", 1, 135, 174, 184);
    text(renderer, 57, 495, "ON", 1, 136, 220, 208);

    draw_crt(renderer, video_texture, ticks, ipl_loaded, cpu_halted, pc);

    // Right-side modern system cards.
    rect(renderer, 982, 125, 258, 146, 10, 20, 35);
    outline(renderer, 982, 125, 258, 146, 38, 102, 117);
    text(renderer, 1003, 147, "MACHINE", 1, 104, 176, 185);
    text(renderer, 1003, 180, "X68000", 2, 135, 231, 211);
    text(renderer, 1003, 220, "68000 / 10 MHZ", 1, 131, 158, 173);

    rect(renderer, 982, 286, 258, 146, 10, 20, 35);
    outline(renderer, 982, 286, 258, 146, 38, 102, 117);
    text(renderer, 1003, 308, "RUNTIME", 1, 104, 176, 185);
    text(renderer, 1003, 341, ipl_loaded ? "IPL READY" : "WAITING", 2,
         ipl_loaded ? 132 : 235, ipl_loaded ? 225 : 190, ipl_loaded ? 186 : 125);
    char fps_line[32]{};
    std::snprintf(fps_line, sizeof(fps_line), "UI FPS %u", fps);
    text(renderer, 1003, 385, fps_line, 1, 131, 158, 173);

    rect(renderer, 982, 447, 258, 164, 10, 20, 35);
    outline(renderer, 982, 447, 258, 164, 38, 102, 117);
    text(renderer, 1003, 470, "MODULES", 1, 104, 176, 185);
    text(renderer, 1003, 502, "M68K INTERPRETER", 1, 135, 231, 211);
    text(renderer, 1003, 527, "MEMORY BUS", 1, 135, 231, 211);
    text(renderer, 1003, 552, "VIDEO / SOUND TODO", 1, 235, 190, 125);
    text(renderer, 1003, 577, "FLOPPY / SCSI TODO", 1, 235, 190, 125);

    rect(renderer, 40, 650, 1200, 34, 8, 16, 29);
    rect(renderer, 40, 650, 1200, 1, 34, 91, 104);
    text(renderer, 58, 664, "RGH HOMEbrew BUILD  /  CRT PREVIEW  /  60 FPS PRESENTATION TARGET",
         1, 116, 163, 174);
    text(renderer, 1102, 664, "V0.1.0", 1, 111, 215, 194);
}
}

void sdl_audio_callback(void* userdata, Uint8* stream, int length) {
    auto* audio = static_cast<kixsharp::Audio*>(userdata);
    if (audio == nullptr || length <= 0) return;
    const std::size_t frames = static_cast<std::size_t>(length) / (sizeof(int16_t) * 2u);
    audio->render_stereo(reinterpret_cast<int16_t*>(stream), frames);
}

int main(int argc, char** argv) {
    std::string ipl_path;
    std::string floppy0_path;
    std::string floppy1_path;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--ipl" && i + 1 < argc) ipl_path = argv[++i];
        else if (arg == "--floppy0" && i + 1 < argc) floppy0_path = argv[++i];
        else if (arg == "--floppy1" && i + 1 < argc) floppy1_path = argv[++i];
        else if (arg == "--help") {
            std::cout << "KixSharp360 --ipl path/to/iplrom.dat --floppy0 disk.img --floppy1 disk2.img\n";
            return 0;
        }
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow("KixSharp360 | Sharp X68000",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, kWidth, kHeight, SDL_WINDOW_SHOWN);
    if (!window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer) {
        std::cerr << "SDL_CreateRenderer failed: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    SDL_Texture* video_texture = SDL_CreateTexture(
        renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 768, 512);
    if (!video_texture) {
        std::cerr << "SDL_CreateTexture failed: " << SDL_GetError() << "\\n";
    }

    kixsharp::Bus bus;
    kixsharp::M68K cpu;
    kixsharp::X68000Video video;
    kixsharp::Audio audio;
    kixsharp::FloppyController floppy;
    const bool video_mapped = video.attach(bus);
    const bool audio_mapped = audio.attach(bus);
    const bool floppy_mapped = floppy.attach(bus);
    if (!video_mapped || !audio_mapped || !floppy_mapped)
        std::cerr << "Warning: one or more X68000 devices could not map into the bus\\n";
    if (!floppy0_path.empty() && !floppy.mount_floppy(0, floppy0_path))
        std::cerr << "Could not mount floppy 0 image: " << floppy0_path << "\\n";
    if (!floppy1_path.empty() && !floppy.mount_floppy(1, floppy1_path))
        std::cerr << "Could not mount floppy 1 image: " << floppy1_path << "\\n";

    SDL_AudioSpec wanted{};
    wanted.freq = static_cast<int>(audio.sample_rate());
    wanted.format = AUDIO_S16SYS;
    wanted.channels = 2;
    wanted.samples = 1024;
    wanted.callback = sdl_audio_callback;
    wanted.userdata = &audio;
    SDL_AudioDeviceID audio_device = SDL_OpenAudioDevice(nullptr, 0, &wanted, nullptr, 0);
    if (audio_device != 0) SDL_PauseAudioDevice(audio_device, 0);

    std::vector<uint32_t> video_pixels(768u * 512u, 0xFF000000u);
    bool ipl_loaded = false;
    if (!ipl_path.empty()) {
        ipl_loaded = bus.load_ipl_file(ipl_path);
        if (!ipl_loaded) {
            std::cerr << "Could not load IPL image: " << ipl_path << "\n";
        } else {
            cpu.reset(bus);
        }
    }

    bool running = true;
    unsigned fps = 0;
    unsigned frames = 0;
    uint32_t fps_epoch = SDL_GetTicks();
    uint32_t last_tick = fps_epoch;
    uint64_t cycle_accumulator = 0;

    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) running = false;
            if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE) running = false;
            if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_F5 && ipl_loaded) {
                cpu.reset(bus);
            }
        }

        const uint32_t now = SDL_GetTicks();
        const uint32_t elapsed = now - last_tick;
        last_tick = now;
        (void)elapsed;

        if (ipl_loaded && !cpu.halted()) {
            // Guest CPU time follows elapsed host time, not the UI frame counter.
            cycle_accumulator += static_cast<uint64_t>(elapsed) * 10000u;
            const uint64_t budget = std::min<uint64_t>(cycle_accumulator, 500000u);
            const uint64_t executed = cpu.run_cycles(bus, budget);
            cycle_accumulator -= std::min(cycle_accumulator, executed);
            const uint8_t irq = floppy.interrupt_pending() ? 1u : (audio.fm_irq() ? 2u : 0u);
            cpu.set_irq_level(irq);
        } else {
            cycle_accumulator = 0;
        }

        video.render(bus, video_pixels.data(), 768, 512);
        if (video_texture != nullptr)
            SDL_UpdateTexture(video_texture, nullptr, video_pixels.data(), 768 * static_cast<int>(sizeof(uint32_t)));

        render_ui(renderer, video_texture, now, ipl_loaded, cpu.halted(),
                  cpu.registers().pc, fps);
        SDL_RenderPresent(renderer);

        ++frames;
        if (now - fps_epoch >= 1000u) {
            fps = frames;
            frames = 0;
            fps_epoch = now;
        }
    }

    if (audio_device != 0) SDL_CloseAudioDevice(audio_device);
    if (video_texture != nullptr) SDL_DestroyTexture(video_texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
