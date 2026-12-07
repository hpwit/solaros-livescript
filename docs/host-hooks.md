# Host hooks livescript needs from SolarOS

livescript compiles a script to Xtensa machine code in memory and calls it,
as ESPLiveScript always has: no ELF per script, no file. Two things are not
in SolarOS's public SDK today.

## 1. Running code written at run time (needed for `livescript run`)

**What is missing.** The compiler writes a script's code into a buffer, then
jumps to it. On the ESP32-S3 with PSRAM this already works the way SolarOS's
ELF loader runs every module (`esp_elf_adapter.c`, `CONFIG_ELF_LOADER_LOAD_PSRAM`):

1. the code is written into PSRAM through its data address (`0x3C000000 + n`);
2. the data cache is written back over it;
3. the instruction cache is invalidated over its instruction-bus alias
   (`0x42000000 + n`, the same MMU page);
4. the code is called at the alias.

The memory service's `alloc()` already gives PSRAM in that window, so (1) and
(4) need nothing new. Steps 2 and 3 are `esp_cache_msync()`, which a module
cannot call: it imports only `solar_os_native_host_v1()`.

**Proposed: a `code` service, ABI 1** (the header livescript builds with is
[`adapter/solar_os_native_code_abi.h`](../adapter/solar_os_native_code_abi.h)):

```c
#define SOLAR_OS_NATIVE_CODE_SERVICE "code"
#define SOLAR_OS_NATIVE_CODE_ABI 1U
typedef struct {
    uint32_t abi_version, struct_size;
    /* bytes of code just written at buffer (from the memory service): data
     * cache written back, instruction cache invalidated over its alias.
     * Returns the address to call, or NULL if the buffer has no alias. */
    void *(*publish)(void *buffer, size_t bytes);
} solar_os_native_code_api_v1_t;
```

It hands out no memory and no new rights over memory: only the cache
maintenance the ELF loader already does for module images, on a buffer the
module owns. A firmware that does not want modules to generate code simply
does not offer the service (or gates it, like other services, per caller);
livescript then still installs and `livescript check` still works, and
`livescript run` says the firmware cannot run compiled code. When the
service is there but `publish()` refuses a buffer (returns NULL, or an
address other than the buffer's alias), livescript does not run the script:
`livescript run` says the code cannot run, frees it and fails, instead of
jumping to code the instruction bus would not see.

The implementation is ten lines, the same calls as `esp_elf_adapter.c`.
[`host-hooks/code-service.patch`](host-hooks/code-service.patch) adds it to
SolarOS 4.19.2 by hand, for testing; the real change goes through
`api/native/services.toml` and `scripts/generate_native_api.py`. With it, in
SolarOS's `qemu_esp32s3`: `livescript run hello.sc` compiles in 228 ms and
runs (fib(24), floats, `micros()`), `blink.sc` is stopped (Ctrl+C), and the
managed PSRAM's free bytes are the same before and after several runs.

```c
static void *native_code_publish(void *buffer, size_t bytes)
{
    uintptr_t data = (uintptr_t)buffer;
    if (buffer == NULL || bytes == 0 || data < SOC_DROM_LOW || data + bytes > SOC_DROM_HIGH)
        return NULL;
    if (esp_cache_msync(buffer, bytes, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED) != ESP_OK)
        return NULL;
    uintptr_t run = data + (SOC_IROM_LOW - SOC_DROM_LOW);
    uintptr_t line = CONFIG_ESP32S3_INSTRUCTION_CACHE_LINE_SIZE;
    uintptr_t begin = run & ~(line - 1), end = (run + bytes + line - 1) & ~(line - 1);
    if (esp_cache_msync((void *)begin, end - begin, ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_TYPE_INST) != ESP_OK)
        return NULL;
    return (void *)run;
}
```

An alternative with the same effect: append `publish_code` to the memory
service, since it acts on that service's buffers. A separate service lets the
system service report and gate it on its own.

## 3. The panel's frame buffer (optional, for speed)

Without it, a frame goes through `gfx`: converted to RGB888 for
`blit_raster`, which maps every pixel to the 256 colours of the session's
surface, which the display driver converts back to RGB565. On the MaTouch
7" (800x480) that is about 0.6 s a frame. A panel driver that keeps its own
frame buffers (the MaTouch's, LovyanGFX's Bus_RGB) can hand the back buffer
to the program instead, as the board's Arduino sketches use it:

```c
#define SOLAR_OS_NATIVE_FRAMEBUFFER_SERVICE "framebuffer"
#define SOLAR_OS_NATIVE_FRAMEBUFFER_ABI 1U
typedef struct {
    uint32_t abi_version, struct_size;
    int (*acquire)(uint32_t *width, uint32_t *height, uint32_t *stride);
    uint16_t *(*back)(void);           /* where to draw now */
    void (*show)(int keep);            /* swap at the next vertical blank */
    void (*release)(void);             /* the terminal is redrawn */
    int (*set_pixel_size)(uint32_t size, uint32_t *width, uint32_t *height);
} solar_os_native_framebuffer_api_v1_t;
```

(full comments in `adapter/solar_os_native_framebuffer_abi.h`). Pixels are
native RGB565: the driver routes the panel's data lines for them while the
program holds it. livescript still takes a display lease with
`BLOCK_TERMINAL`, so the terminal stays off the picture. The service is
looked up by name; without it livescript uses `gfx` as before. On the
MaTouch: `ballshader.sc` 20 ms a frame, the Game of Life 128 -> 51 ms a
generation once the copy into the next buffer was made optional.

The driver side is being prepared in the `matouch-display` branch of
[hpwit/solar_os](https://github.com/hpwit/solar_os) (not published yet).

## 2. A larger stack for the compiler (wanted, not blocking)

The compiler is recursive; large scripts (a 5000-line game) need about 32 KB
of stack. livescript is a command, so that its output stays in the shell
like any command's; a command runs on the shell's task, and the thread
service's workers take at most 16 KB, which livescript uses: enough for the
scripts a shell command is meant for, not for the largest games. A larger
`worker_start` stack (in PSRAM is fine: the compiler is not time-critical)
would lift it. (As a foreground app livescript could declare 32 KB, but a
foreground app is a session of its own, and its output goes with it.)

## What livescript does without hooks

Everything else goes through the public services: `storage` for the script
file (the shell's working directory, Ctrl+C), `time`, `thread` for the
worker, `display.lease` to borrow the screen (with `BLOCK_TERMINAL`, so the
terminal is redrawn when it is given back), `gfx` for drawing (`blit_raster`,
`text`, `present`), the host's `write_utf8` for output, `memory` for the
compiler's heap (PSRAM), `libc` for formatting. The ELF imports
`solar_os_native_host_v1` only, and passes `modules/espdl/verify.py` and
`scripts/native_component_check.c`.
