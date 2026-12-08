# solaros-livescript

[ESPLiveScript 2](https://github.com/hpwit/new-parser) for
[SolarOS](https://github.com/nilseuropa/solar_os), as a native package: a
small C compiled to Xtensa machine code on the device, and run there, from
the display or the serial shell.

```text
livescript run blink.sc
livescript check game.sc
livescript compile game.sc            (saves game.bin)
livescript compile game.sc -o life.bin
livescript run game.bin
```

Not yet in SolarOS's package catalog (`pkg install livescript` will work once
it is). Until then, install the `livescript.app.elf` that `build.py` makes
(or CI's artifact) by hand, where `pkg` puts apps:

```text
mkdir /modules
mkdir /modules/apps
cp livescript.app.elf /modules/apps/livescript.elf
```

`/modules` is on the storage volume SolarOS installs packages on (`/` on the
internal flash; `disk status` shows it). `livescript` is then a command from
any directory. If `load livescript.app.elf` was used since the last start,
restart first if SolarOS says "not available in the current state". Without
installing, `load PATH/livescript.app.elf run blink.sc` works too.

| Command | What it does |
|---|---|
| `livescript run FILE.sc [ARGS]` | compiles the script in memory and calls its `main()`; ARGS are the script's own (`argc`, `arg(i)`) |
| `livescript check FILE.sc` | only compiles it, and reports its errors with their line and position |
| `livescript compile FILE.sc` | compiles it and saves the result to `FILE.bin` (next to the script) |
| `livescript compile FILE.sc -o OUT.bin` | the same, to `OUT.bin` |
| `livescript run FILE.bin` | loads a saved script and calls its `main()`, without compiling |
| `livescript FILE.sc`, `livescript FILE.bin` | `run` |

While a script compiles (`run`, `check`, `compile`), one line of the terminal
shows how far it has got, rewritten in place: `compiling tetris.sc...  48%
optimizing`, then `100% done`, as solarOSmatouch's asm does.

A saved `.bin` is the compiler's own format (`parseScriptToBinary()`): the
script's machine code, its data, and the names it uses from SolarOS, which
are bound again when it is loaded. Loading takes milliseconds where compiling
a large game takes seconds, and needs no compiler memory. `compile` works on
any SolarOS; running a `.bin`, like running a `.sc`, needs the `code` hook
below. A `.bin` is for the livescript version that made it. Ctrl+C stops a running script at its next `delay()`, `millis()`, `micros()`,
`printf()` or `updateDisplay()`.

It is a command, like `asm` in a shell: it runs in the shell that started it,
display or serial, and what the script prints stays in that shell's terminal.
A script that calls `enableGraphicMode()` borrows the screen (SolarOS's
`display.lease`) while it runs, even from a serial shell; the terminal is
drawn again, whole, when it ends. The compiler runs on a 16 KB worker (the
thread service's largest): enough for ordinary scripts, not for games of
thousands of lines (see docs/host-hooks.md).

Like every ESPLiveScript host, it compiles to machine code in RAM and runs it
there: no file per script. ESP32-S3 with PSRAM only, which SolarOS's native
modules require anyway, and where the compiler's vector code (the S3's PIE
instructions, shaders) works.

## What a script can call

The compiler's own built-ins (`printf`, `printfln`, `alloc`, `free`,
`readInt`, `writeInt`, the vector helpers), and from SolarOS:

| | |
|---|---|
| `uint32_t millis()`, `uint32_t micros()` | time since the start |
| `void delay(uint32_t ms)` | wait |
| `uint32_t rand(uint32_t n)` | 0..n-1 |
| `void enableGraphicMode()` | borrow the screen: a frame of `width` x `height` pixels |
| `uint16_t *display`, `uint32_t width, height, stride` | the frame, RGB565, `display[y * stride + x]` |
| `uint16_t color565(int r, int g, int b)` | a pixel's colour |
| `uint16_t hsv2(int h, int s, int v)` | a pixel's colour from hue, saturation, value (FastLED's rainbow) |
| `void updateDisplay()` | show the frame |
| `void clear()` | the frame to black |
| `void keepFrame(int on)` | with the panel's frame buffer: 1, the next frame starts as a copy of the screen (for a script that only redraws what moved); 0, the default, a plain swap |
| `void setPixelSize(int n)` (or `setPixelsize`) | with the panel's frame buffer: each pixel shown as n x n (1..5), `width` and `height` divided by n, `stride` unchanged |
| `void drawText(int x, int y, char *text)`, `void drawNumber(int x, int y, int n)` | text over the frame at the next `updateDisplay()` (y: the baseline) |
| `void textColor(int r, int g, int b)` | their colour |
| `uint32_t monochrome` | 1 on a black-and-white display |
| `int readKey()` | the next key pressed (repeats included), 0 if none: its character, or 128..131 for Up, Down, Left, Right, 27 Escape, 10 Enter |
| `int keyHeld(int c)` | 1 while the key giving `c` is down |
| `int pause()` | waits for a character key and returns it |
| `void swapColorBytes(int on)` | 1: the script's pixels have their two bytes swapped, as the MaTouch sketches and solarOSmatouch's games draw them (`color565()` and `hsv2()` too) |
| `int loadFile(char *name, uint8_t *buffer, int max)` | up to `max` bytes of a file into `buffer` (a name without `/` is next to the script); the number read, or -1 |
| `int argc`, `int arg(int i)`, `float argf(int i)`, `char *argstr(int i)` | the script's parameters: `livescript run game.sc 1` |
| `uint8_t *wad`, `int wadLoaded`, `int wadFind(char *name)`, `int wadSprite(char *prefix, int frame, int angle)` | the WAD next to the script (`game.sc` → `game.wad`), read before `main()`; where a lump starts in `wad[]`, -1 if none |
| `void setResolution(r)`: `M800x480`, `M400x240`, `M266x160`, `M200x120`, `M160x96`, `W400x240` | asm's resolutions: a pixel size, or `W400x240`, 400x240 in the middle of the panel, each pixel once |
| `int romCount()`, `int romNameChar(int i, int j)`, `int romLoad(int i)`, `uint8_t *rom` | the `.gb` files of the script's folder, `/flash` and `/sdcard`, for the Game Boy emulator |
| `float sin(float)`, `atan2(float, float)`, `hypot(float, float)`, `log(float)`, `uint8_t sin8(uint8_t)` | maths |

`setPixelsize()` (asm's spelling) and `setResolution()` stop the script with a message on a screen smaller than what solarOSmatouch's 800x480 panel gives at that size: its games would draw past the frame.

The first of them takes the keyboard the command was typed on (the input
service's `keyboard_open`, without the desktop's shortcuts, so that the arrows
reach the script) until the script ends; Ctrl+C still stops it.

The frame goes to the screen through the lease's drawing surface
(`gfx.blit_raster`, `gfx.text`, `gfx.present`), which SolarOS converts for
every display it supports: 256 colours on a colour panel, black and white with
gray patterns on e-paper and reflective LCDs. E-paper shows a frame in about a
second.

On a panel with its own frame buffers, and a firmware with the proposed
`framebuffer` service (see [docs/host-hooks.md](docs/host-hooks.md)),
`display` is the panel's back buffer itself and `updateDisplay()` swaps the
two at the next vertical blank, as the MaTouch sketches do: no conversion,
65536 colours. On the MaTouch 7" (800x480): `ballshader.sc` 20 ms a frame
for the shader, a frame shown every 25 ms (the panel's own rate); the Game of
Life 51 ms a generation. Copying the screen into the next buffer
(`keepFrame(1)`) costs 50 to 77 ms a frame there.

The examples, from a display shell:

| | |
|---|---|
| [gameoflife.sc](examples/gameoflife.sc) | Conway's Game of Life on the whole screen, cells coloured by age (black on white on a black-and-white display), the generation drawn in a corner |
| [bouncingballs.sc](examples/bouncingballs.sc) | 20 balls bouncing off the edges, colours from `hsv2()` |
| [ballshader.sc](examples/ballshader.sc) | a chrome ball over a checkerboard, ray traced by a shader: the compiler's vector code for the S3's PIE instructions, 8 pixels at a time (400x240, each pixel 2x2 with the panel's frame buffer, else in the middle of the screen) |
| [tetris.sc](examples/tetris.sc) | Tetris, from solarOSmatouch's examples: Q/D or the arrows to move, Z or Up to turn, S or Down, Space to drop (400x240, 2x2 pixels on the MaTouch) |
| [gt32.sc](examples/gt32.sc) | GT 32: a city to drive and walk in, traffic, people, police (the compiler's CitySandbox, made by `tools/make_gt32.py`; needs [gt32.wad](examples/gt32.wad) next to it, and a 400x240 screen). About 3900 lines: 47 KB of code, compiled in 50 s on the MaTouch |
| [driftwing.sc](examples/driftwing.sc), [gameboy.sc](examples/gameboy.sc), [ironforge.sc](examples/ironforge.sc), [lumenfall.sc](examples/lumenfall.sc), [mazechase.sc](examples/mazechase.sc), [neonracer.sc](examples/neonracer.sc), [prismbreak.sc](examples/prismbreak.sc), [valmora.sc](examples/valmora.sc), [valmoralow.sc](examples/valmoralow.sc), [vault13h.sc](examples/vault13h.sc), [wickwire.sc](examples/wickwire.sc), [wickwirelow.sc](examples/wickwirelow.sc) | solarOSmatouch's games (its `examples/asm`), copied by `tools/make_games.py`: each with its WAD next to it when it has one (about 4 MB in all: the SD card). Compiled in QEMU; not yet played on the MaTouch |
| [hello.sc](examples/hello.sc), [blink.sc](examples/blink.sc) | text only, from any shell |

The language is in the compiler's
[README](https://github.com/hpwit/new-parser#readme).

## Status

- Tested in SolarOS 4.19.2's QEMU boards, `qemu_esp32s3` (serial shell),
  `qemu_esp32s3_rgb` (480x320 colour) and `qemu_esp32s3_mono` (300x400 black
  and white, the Game of Life at about 60 ms a generation), and on a MaTouch
  ESP32-S3 7" with SolarOS 4.19.2 and both proposed hooks (from a display
  shell and the serial shell, Wi-Fi on).
- The compiler and the script run on a worker of the thread service: 16 KB
  of stack, else 14 or 12 KB when internal RAM is short (the compiler needs
  about 9 KB for `ballshader.sc`). Below that `livescript run` says so instead
  of running on the shell's own task (8 KB for a display shell).
- `livescript check` works on SolarOS as it is. `livescript run` needs one
  host hook that SolarOS does not have yet: making code written at run time
  visible to instruction fetch (the cache maintenance the ELF loader already
  does for modules). See [docs/host-hooks.md](docs/host-hooks.md), with a
  ten-line implementation. When `publish()` refuses the code, the script is
  not run. A second hook, optional, gives the panel's frame buffer to the
  script. Everything else uses SolarOS's public API only.

## Layout

| | |
|---|---|
| `compiler/` | the compiler, a git submodule of [hpwit/new-parser](https://github.com/hpwit/new-parser), unchanged |
| `adapter/` | the SolarOS side: `main.cpp` (the command), `platform.cpp` (heap, stdio, C++ lifetimes on the services), `sscanf.cpp`, `idf/` (the ESP-IDF names the compiler uses) |
| `module.toml` | the package manifest |
| `build.py`, `CMakeLists.txt` | the build, after SolarOS's Lua module |

## Building

With Espressif's `xtensa-esp32s3-elf-gcc` and a SolarOS checkout:

```sh
git clone --recurse-submodules https://github.com/hpwit/solaros-livescript
cd solaros-livescript
python3 build.py --firmware ../solar_os --cc /path/to/xtensa-esp32s3-elf-gcc
```

or with CMake, as SolarOS builds its Lua module:

```sh
cmake -S . -B /tmp/livescript -DSOLAROS_FIRMWARE_PROJECT_DIR=../solar_os
cmake --build /tmp/livescript --target elf
```

The build checks `build/livescript.app.elf` with SolarOS's own validator
(`modules/espdl/verify.py`, `scripts/native_component_check.c`): it imports
only `solar_os_native_host_v1`. CI builds it every day against SolarOS's
`main` and the compiler's `main`.

To follow the compiler: `git submodule update --remote compiler`.
