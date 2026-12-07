/* PROPOSED host service, not yet in SolarOS: see docs/host-hooks.md.
 *
 * The panel's own frame buffer for a native program, as the MaTouch sketches
 * and solarOSmatouch's asm used it: the program draws straight into the back
 * buffer and show() swaps the two at the next vertical blank. Without it,
 * livescript goes through display.lease and gfx: three conversions of every
 * frame and the 256 colours of a SolarOS surface. A display driver that has
 * frame buffers (the MaTouch's rgb-lgfx) provides it. */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SOLAR_OS_NATIVE_FRAMEBUFFER_SERVICE "framebuffer"
#define SOLAR_OS_NATIVE_FRAMEBUFFER_ABI 1U

typedef struct {
    uint32_t abi_version, struct_size;
    /* Takes the primary display: SolarOS's own drawing there is dropped until
     * release() (hold a display lease with the BLOCK_TERMINAL policy too, so
     * that the terminal does not draw meanwhile). Both buffers start black.
     * Pixels are native RGB565. 0, or EBUSY (taken) / ENODEV. */
    int (*acquire)(uint32_t *width, uint32_t *height, uint32_t *stride);
    /* The buffer to draw into now (stride pixels a row); another after show(). */
    uint16_t *(*back)(void);
    /* Shows the back buffer at the next vertical blank, then returns. keep: the
     * new back buffer starts as a copy of the screen (a program that redraws
     * only what changed); 0: it holds the frame before last. */
    void (*show)(int keep);
    /* Gives the display back; the terminal is redrawn. */
    void (*release)(void);
    /* Each pixel of the buffer shown as size x size pixels of the panel
     * (1..5): the picture becomes width / size x height / size (returned),
     * its rows still `stride` pixels apart. Both buffers are cleared. 0, or
     * EINVAL / ENODEV (not acquired). */
    int (*set_pixel_size)(uint32_t size, uint32_t *width, uint32_t *height);
    /* 1: pixels with their two bytes swapped, as LovyanGFX keeps them (the
     * programs written for the MaTouch sketches draw them so); 0, the
     * default after acquire(): native RGB565. 0, or ENODEV. */
    int (*set_swapped)(int swapped);
} solar_os_native_framebuffer_api_v1_t;

#ifdef __cplusplus
}
#endif
