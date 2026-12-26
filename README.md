# KixSharp360

**Sharp X68000 emulator for Xbox 360 (RGH).**

KixSharp360 is a C++ project with two targets: a desktop SDL2 development
harness and a native Xbox 360 XEX. The console target uses the open-source
XSDK toolchain and Xenos GPU APIs.

## Visual direction

The console UI uses a modern dark graphite layout with restrained cyan/teal
accents, compact telemetry panels and a CRT display frame. The CRT treatment
is rendered in one Xenos fragment-shader pass: scanlines, phosphor tint,
subtle glow and vignette. Text is drawn through the GPU text renderer.

## Current implementation

- 24-bit, big-endian MC68000 memory bus.
- Configurable main RAM up to 12 MiB.
- Graphics VRAM, four text planes, sprite VRAM and SRAM regions.
- IPL ROM loading at 0xFE0000 and reset-time vector overlay from 0xFF0000.
- Musashi MC68000 core with the base 68000 instruction decoder, address-error
  handling, interrupt entry and exception stack frames.
- Experimental PowerPC dynamic-recompiler blocks for NOP, MOVEQ and BRA on the
  Xbox 360; all unsupported instructions fall back to Musashi. RAM writes bump
  code-page generations to invalidate stale translated blocks. Privileged
  STOP behaviour and reset vectors have dedicated regression tests.
- Desktop SDL2 diagnostic frontend with CRT-style presentation.
- YM2151 FM engine integrated through ymfm, MSM6258-compatible 4-bit ADPCM
  playback, PPI rate/pan control and a stereo mixer.
- Mapped CRTC, GVRAM/PCG palette windows, text planes, two PCG tilemap layers
  and 16x16 sprites.
- Raw floppy-sector images with auto-detected common geometries and a uPD765-
  compatible programmed-I/O controller.
- Native Xbox 360 XEX shell with Xenos CRT shader, GPU text overlay and Back exit.
- CI builds/tests the desktop core and builds the Xbox 360 XEX.

The console XEX is currently a visual/runtime milestone: the MC68000 core and
bus are linked, but the XEX does not yet mount an IPL file or execute it.
The MC68000 core is substantially more complete, but X68000 peripheral timing and device compatibility remain incomplete. Actual X68000 CRTC/graphics, sound,
keyboard, floppy and SCSI devices are not implemented yet. No commercial game
boot or 60 FPS emulation result is claimed at this stage.

## X68000 memory map baseline

| Address range | Purpose | Current status |
|---|---|---|
| 0x000000-0xBFFFFF | Main RAM (up to 12 MiB) | Implemented |
| 0xC00000-0xDFFFFF | Graphics VRAM | Backing memory |
| 0xE00000-0xE7FFFF | Text VRAM planes 1-4 | Backing memory |
| 0xE80000-0xE9FFFF | Main I/O registers | Open-bus placeholder |
| 0xEB0000-0xEB7FFF | Sprite registers | Open-bus placeholder |
| 0xEB8000-0xEBFFFF | Sprite VRAM | Backing memory |
| 0xED0000-0xED3FFF | SRAM | Implemented |
| 0xF00000-0xFBFFFF | CGROM | Not loaded yet |
| 0xFE0000-0xFFFFFF | IPL ROM | IPL loader |

The map follows the preliminary X68000 hardware map documented by MAME.

## Floppy image support

The desktop harness accepts raw floppy images in common sector geometries:
360K, 720K, 1.2MB, 1.23MB (77-track, 1024-byte sectors), 1.44MB, 1.6MB and
2.88MB. The current controller supports uPD765-style programmed-I/O commands;
the HD63450 DMA engine and D88 containers are not implemented yet.

~~~sh
./build/kixsharp360 --ipl /path/to/iplrom.dat --floppy0 /path/to/fd0.img --floppy1 /path/to/fd1.img
~~~

The Xbox 360 target checks for `fd0.img` and `fd1.img` beside the XEX, then
on `usb0:` or `usb:`.

## Build the desktop harness

Install CMake, a C++17 compiler, pkg-config and SDL2 development files.

~~~sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
~~~

Run the diagnostic frontend:

~~~sh
./build/kixsharp360
~~~

Supply a legally obtained IPL image:

~~~sh
./build/kixsharp360 --ipl /path/to/iplrom.dat
~~~

Press Escape to quit and F5 to reset the CPU after an IPL image is loaded.

## Build the Xbox 360 XEX

Follow xbox360/PORTING.md and the upstream XSDK getting-started guide:
https://github.com/xenosworks/xsdk/blob/main/docs/GETTING_STARTED.md

The CI workflow builds KixSharp360.xex and uploads it as the
KixSharp360-XEX artifact.

## Run on RGH

Copy KixSharp360.xex to the console over FTP and launch it from Aurora.
The expected first milestone is the modern CRT dashboard. Press Back to exit.
The XEX writes KixSharp360.log beside itself; the log is required when
reporting a console-side issue.

## Performance target and next CPU step

The target is 60 Hz presentation without running guest CPU time faster than
the configured 10 MHz clock. Native X68000 video timing is not the same as
the console's 60 Hz output. The PowerPC JIT is experimental and currently translates only NOP, MOVEQ and
BRA blocks. Musashi remains the fallback for all other operations. It is a
foundation for extending the translator, not a complete game-speed optimizer. A game-speed claim requires
profiling on a real RGH console with full DMA, video and audio timing.

## IPL loading on Xbox 360

The XEX checks for a legally obtained IPL image named `iplrom.dat` in its launch
folder (`game:/iplrom.dat`), then on the first USB drive
(`usb0:/iplrom.dat` or `usb:/iplrom.dat`). When found, the image is mapped and
the MC68000 reset PC and initial stack pointer are shown in the UI and log.
The current XEX captures the reset state only; it does not yet execute the BIOS.

## Audio milestone

The audio module exposes the YM2151 address/data ports, OPM synthesis and IRQ
line, YM2151 CT output wiring for ADPCM clock/FDC ready, and a bounded MSM6258
ADPCM byte FIFO/decoder with the X68000 sample-rate and pan controls. Host
audio is rendered as signed 16-bit stereo samples. The FDC/DMA path is not yet
connected to the ADPCM FIFO, and timing still needs differential validation
against MAME and on the Xbox 360.
