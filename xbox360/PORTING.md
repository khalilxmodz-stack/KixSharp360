# Xbox 360 / RGH target

The native console target is an unsigned retail-kernel .xex built with the
open-source xenosworks/xsdk toolchain. It uses the Xbox 360 Xenos GPU directly
for a single-pass CRT shader and the SDK GPU text renderer.

## Build prerequisites

Follow the upstream instructions:
https://github.com/xenosworks/xsdk/blob/main/docs/GETTING_STARTED.md

On Debian/Ubuntu:

~~~sh
sudo apt update
sudo apt install build-essential bison flex texinfo libgmp-dev libmpfr-dev \
  libmpc-dev curl xz-utils patch python3 cmake ninja-build git

git clone https://github.com/xenosworks/xsdk.git ~/xsdk
cd ~/xsdk
PREFIX=$HOME/xsdk-gcc WORK=$HOME/xsdk-gcc-work JOBS=$(nproc) tools/toolchain/build.sh
make -j"$(nproc)"

cmake -S /path/to/KixSharp360/xbox360 -B /path/to/KixSharp360/build-xbox360 \
  -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$HOME/xsdk/cmake/xsdk.cmake \
  -DXSDK_TOOLCHAIN=$HOME/xsdk-gcc \
  -DCMAKE_BUILD_TYPE=Release
cmake --build /path/to/KixSharp360/build-xbox360 --parallel
~~~

The project also requires glslang for the CRT shader. The CI workflow builds
the pinned glslang-xenon revision and installs it beside the XSDK toolchain.
See the upstream getting-started guide, section 4.

The build creates KixSharp360.xex. GitHub Actions uploads this as the
KixSharp360-XEX artifact.

## Current console milestone

- Native XEX startup and shutdown.
- Xenos GPU fullscreen CRT shader: scanlines, phosphor tint, glow and vignette.
- GPU-rendered text overlay and Back-button exit.
- The Musashi MC68000 core, address bus, YM2151/MSM6258 mixer and uPD765 PIO
  floppy path are linked into the XEX.
- An executable PowerPC JIT pool with page-generation invalidation.
- Experimental translated blocks for NOP, MOVEQ and BRA; unsupported guest
  opcodes execute through the Musashi interpreter.
- Presentation is synchronized through XSDK's vblank-aware present API.

The XEX now maps IPL, executes the 10 MHz MC68000 cycle budget, mounts raw
floppy images and feeds YM2151/MSM6258 audio into the XSDK output queue. It is
not yet a complete bootable X68000 emulator: it now renders the CPU-generated
768x512 video framebuffer through a Xenos texture, but the CPU software
renderer may need optimization on-console. FDC transfers are PIO only, and
keyboard, SCSI, HD63450 DMA and full device timing remain incomplete. The desktop SDL2 frontend is
a separate diagnostic harness.

## Floppy images and audio

Place raw images named `fd0.img` and `fd1.img` beside the XEX, or at the
root of `usb0:` / `usb:`. Geometry is selected from the supported image
sizes. The FDC currently implements programmed-I/O sector reads and writes;
HD63450 DMA is still pending. YM2151 and MSM6258 output is mixed into the XSDK
48 kHz audio queue. The PowerPC JIT is limited to NOP/MOVEQ/BRA and falls back
to Musashi for every other instruction.

## RGH run check

Copy KixSharp360.xex to the console with FTP and launch it from Aurora.
Expected screen: a dark teal dashboard, framed CRT display, scanlines, X68000
status labels and a right-side telemetry column. Press Back to return to Aurora.
The title writes KixSharp360.log beside the XEX; attach that log when reporting
a crash or display issue.

## Performance policy

xsdk_present_begin and xsdk_present_end pace presentation against vblank.
The CRT treatment is one Xenos shader pass, not a CPU pixel loop. This supports
a 60 Hz presentation target, but does not prove the emulator can execute every
X68000 game at 60 FPS. Game speed will be measured only after CPU, CRTC/graphics,
audio and storage emulation are active and profiled on RGH.

## IPL image

Place a legally obtained IPL ROM image named `iplrom.dat` beside the XEX in
its launch folder, or at the root of the first USB drive as `usb0:/iplrom.dat`. The
XEX checks `game:/iplrom.dat` first, then `usb0:/iplrom.dat` and `usb:/iplrom.dat`. A successful load
maps the ROM and logs/displays the MC68000 reset PC and initial stack pointer.
The current milestone reads the reset vectors only; BIOS execution is not
implemented yet.
