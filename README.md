# KixSharp360

**Sharp X68000 emulator foundation for Xbox 360 (RGH).**

KixSharp360 is a C++17 emulator project targeting the original Sharp X68000
family. The long-term goal is a fast native Xbox 360 build with a modern
interface wrapped around an authentic CRT presentation.

## Visual direction

The frontend uses a contemporary dark control-room layout: graphite panels,
restrained cyan accents, compact system telemetry and a CRT display frame.
The CRT preview includes scanlines and a subtle edge falloff. The real X68000
video signal will replace the diagnostic screen as the video hardware is added.

## Current implementation

- 24-bit big-endian bus and initial X68000 address map.
- Configurable main RAM, graphics/text VRAM storage and SRAM storage.
- IPL ROM loading at 0xFE0000 with the reset-time vector overlay.
- Partial MC68000 interpreter: reset, MOVE/MOVEQ, branches, quick arithmetic,
  CMP, CLR/TST, LEA, JMP/JSR, NOP, STOP, RTS and RTE.
- SDL2 diagnostic frontend with CRT-styled presentation.
- Automated core tests and Linux CI build.

This is an early development milestone, not yet a game-compatible emulator.
The MC68000 instruction set is incomplete and the video, sound, keyboard,
floppy and SCSI devices are still pending. A BIOS file can be mapped for
development, but successful Human68k or game boot is not claimed.

## Build on Linux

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

Supply a legally obtained IPL image to exercise the ROM mapping and CPU reset:

~~~sh
./build/kixsharp360 --ipl /path/to/iplrom.dat
~~~

Press Escape to quit and F5 to reset the CPU when an IPL image was loaded.

## Xbox 360

The desktop build is a development harness and does not create an XEX.
Xbox 360 build notes and the experimental SDL2 backend are documented in
[xbox360/PORTING.md](xbox360/PORTING.md). NXDK is not an Xbox 360 SDK; it targets
the original Xbox.

## Planned milestones

1. Complete 68000 addressing modes, exceptions and instruction coverage.
2. Implement the CRTC, graphics planes, sprite engine and palette/priority rules.
3. Add YM2151 FM and MSM6258 ADPCM audio.
4. Implement keyboard, floppy disk and SCSI media.
5. Add a hardware-accelerated Xenos renderer and CRT post-process.
6. Add timing, compatibility tests and per-game performance profiling.

## Performance target

The target is 60 FPS presentation on selected games, with headroom where the
hardware and game permit it. The SDL2 preview's refresh rate is not an
emulation-performance result. A 60 FPS claim will only be made after real
X68000 software runs on Xbox 360 and is profiled on the console.
