# solaros-livescript

[ESPLiveScript 2](https://github.com/hpwit/new-parser) for
[SolarOS](https://github.com/nilseuropa/solar_os), as a native package: a
small C compiled to Xtensa machine code on the device, and run there, from
the display or the serial shell.

```text
livescript run blink.sc
livescript check game.sc
```

Not yet in SolarOS's package catalog: `build.py` makes `livescript.app.elf`,
which `load livescript.app.elf run blink.sc` runs from a SolarOS shell.

`livescript run FILE.sc` compiles the script in memory and calls its `main()`;
`livescript check FILE.sc` only compiles it and reports its errors with their
line and position. Ctrl+C stops a running script at its next `delay()`,
`millis()`, `micros()` or `printf()`.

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

The language is in the compiler's
[README](https://github.com/hpwit/new-parser#readme).

## Status

- Tested in SolarOS 4.19.2's `qemu_esp32s3`, not yet on a board.
  `livescript check` works on SolarOS as it is (errors with their line and
  position); `livescript run` works with the hook below (Ctrl+C stops a
  script, nothing is left allocated after a run).
- `livescript run` needs one host hook that SolarOS does not have yet: making
  code written at run time visible to instruction fetch (the cache
  maintenance the ELF loader already does for modules). See
  [docs/host-hooks.md](docs/host-hooks.md), with a ten-line implementation.
- The compiler runs on a 16 KB worker (the thread service's largest): large
  scripts (thousands of lines) need more; also in docs/host-hooks.md.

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
