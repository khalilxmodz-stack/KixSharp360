# Xbox 360 / RGH port

KixSharp360 is designed so the Motorola 68000 core and memory bus stay independent
from the display backend. The desktop SDL2 preview is a development harness; it
does not by itself produce an Xbox 360 XEX.

## Target toolchain

The intended RGH target is a retail-kernel XEX built with a compatible Xbox 360
XDK/XSDK toolchain. Keep the proprietary Microsoft SDK files out of this
repository and out of public GitHub Actions artifacts.

For the SDL-based frontend, evaluate the community SDL2x360 port:
https://github.com/Wolf3s/SDL2x360

That port is a work in progress. Verify controller, audio and renderer behavior
on the actual RGH console before treating it as stable. Do not substitute NXDK:
NXDK targets the original Xbox, not Xbox 360.

## Performance rules

- Keep the 68000 core free of SDL calls and heap allocation in the instruction loop.
- Render into a native X68000-sized framebuffer, then upload once per video frame.
- Use the Xenos GPU for the CRT pass: scanlines, subtle phosphor tint and vignette
  should be a single post-process pass, not per-pixel CPU work at 720p.
- Keep the UI refresh separate from emulated machine timing.
- Add profiling counters for CPU instructions, frame time, render time and audio
  underruns before attempting cycle-accurate optimization.

## Current status

The first milestone contains the bus, reset-vector overlay, a partial MC68000
interpreter, tests, and a modern CRT-styled SDL2 diagnostic frontend. The
X68000 video chips, YM2151/MSM6258 audio, keyboard controller, floppy/SCSI
controllers and complete 68000 instruction set are not implemented yet.
