# LiveScript host ABI

LiveScript is a synchronous native command. The module imports
`solar_os_native_host_v1` and looks up services through that ABI. SolarOS
provides storage for source and compiled files, managed memory for the compiler,
time functions, thread workers, and terminal output for the invoking session.

## Running compiled code

SolarOS 4.19.3 provides the [`code` service ABI](https://github.com/nilseuropa/solar_os/blob/main/include/solar_os_native_code_abi.h)
on supported ESP32-S3 firmware. The compiler emits Xtensa code into managed
PSRAM. LiveScript calls `code.publish()` for that buffer before executing it.
The service writes back the data cache, invalidates the instruction cache and
returns the executable address. If the service is absent or publication fails,
`livescript run` reports an error. Syntax checks and compilation to a file
only need the compiler.

The compiler and script run on a thread service worker. LiveScript requests
a 16 KiB stack and can retry with a 14 or 12 KiB stack when memory is short.
Compiler stack use depends on the source.

## Display access

LiveScript acquires a `display.lease` for the primary display and releases it
when a script ends. The lease keeps the terminal out of the picture and restores
it on release. The adapter uses two native display interfaces.

- `enableGraphicMode()` uses the lease's drawing surface and `gfx`. An
  optional `framebuffer` service can provide a native back buffer with buffer
  swapping, frame retention, and pixel scaling.
- `enableDirectGraphicMode()` uses the lease's RGB565 frame presenter where
  available. SolarOS handles panel presentation and monochrome conversion.
  On displays without the presenter the adapter uses the drawing surface
  with the same script pixel format.

Scripts get `width`, `height`, `stride`, and `monochrome` from the adapter,
so they can use the same source across supported displays. The
[LiveScript guide](../README.md) describes the drawing functions and buffer
lifetime.

## Keyboard access

The optional `input` service lets LiveScript capture a ready key-event source
for the lifetime of a script. The adapter resolves layout-dependent keys,
tracks held keys by physical identity, and closes the capture on exit. Scripts
can still compile on firmware without keyboard capture.
