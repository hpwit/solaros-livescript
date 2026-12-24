// Pictures for scripts, on SolarOS's image service (the "image" service: it
// reads JPEG, baseline and progressive, PNG, GIF and WebP files, up to 4 MB
// and 2 million pixels):
//
//   uint16_t *pixels = loadJpeg("fuji.jpg");   // or a .png, a .webp...
//   imageWidth(), imageHeight()                // the size it has
//   freeImage(pixels);
//
// and the applications' uiImage("fuji.jpg") (the toolkit's loadImage()).
//
// SolarOS decodes the file whole (three bytes a pixel, in its own memory);
// what the script gets is brought down to a box, the script's frame or the
// widget, each pixel the average of those it covers, in the frame's 16-bit
// colours. A photograph's orientation (the EXIF tag of a telephone held
// upright) is followed. SolarOS's picture is given back before the function
// returns; the script's pixels when it calls freeImage(), or ends.
#include "livescript.h"
#include "binding.h"
#include "solar_os_native_image_abi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void livescriptStopIfRequested();

static const solar_os_native_image_api_v1_t *imageService()
{
    return (const solar_os_native_image_api_v1_t *)livescriptService(
        SOLAR_OS_NATIVE_IMAGE_SERVICE, SOLAR_OS_NATIVE_IMAGE_ABI,
        LIVESCRIPT_THROUGH(solar_os_native_image_api_v1_t, pixels));
}

// ---- a JPEG file's orientation ----

// the orientation out of an EXIF block ("Exif\0\0", then a TIFF header and
// its first directory): 1 when it has none
static int exifOrientation(const uint8_t *data, size_t size)
{
    if (size < 14 || memcmp(data, "Exif\0\0", 6) != 0)
        return 1;
    const uint8_t *tiff = data + 6;
    const size_t room = size - 6;
    const bool little = tiff[0] == 'I' && tiff[1] == 'I';
    if (!little && !(tiff[0] == 'M' && tiff[1] == 'M'))
        return 1;
    auto u16 = [&](size_t at) -> unsigned {
        return little ? (unsigned)(tiff[at] | tiff[at + 1] << 8) : (unsigned)(tiff[at] << 8 | tiff[at + 1]);
    };
    auto u32 = [&](size_t at) -> uint32_t {
        return little ? (uint32_t)tiff[at] | (uint32_t)tiff[at + 1] << 8 | (uint32_t)tiff[at + 2] << 16 |
                            (uint32_t)tiff[at + 3] << 24
                      : (uint32_t)tiff[at] << 24 | (uint32_t)tiff[at + 1] << 16 | (uint32_t)tiff[at + 2] << 8 |
                            (uint32_t)tiff[at + 3];
    };
    const uint32_t directory = u32(4);
    if (directory > room || room - directory < 2)
        return 1;
    const unsigned count = u16(directory);
    for (unsigned i = 0; i < count; i++)
    {
        const size_t at = (size_t)directory + 2 + (size_t)i * 12;
        if (at + 12 > room)
            break;
        if (u16(at) == 0x0112)
        {
            const unsigned value = u16(at + 8);
            return value >= 1 && value <= 8 ? (int)value : 1;
        }
    }
    return 1;
}

// The file's first segments, up to its EXIF block: 1 when it is not a JPEG
// file or has none. (The block comes first in a camera's file, after a JFIF
// header at most: the file's first 4096 bytes are enough.)
static int jpegOrientation(const char *path)
{
    static const size_t HEAD = 4096;
    uint8_t *head = (uint8_t *)malloc(HEAD);
    if (head == NULL)
        return 1;
    size_t got = 0;
    int orientation = 1;
    if (ls.storage->read_file(ls.storage->context, path, 0, head, HEAD, &got) == 0 && got > 4 &&
        head[0] == 0xFF && head[1] == 0xD8)
    {
        size_t at = 2;
        while (at + 4 <= got && head[at] == 0xFF)
        {
            const unsigned marker = head[at + 1];
            if (marker == 0xFF)
            {
                at++; // (a fill byte)
                continue;
            }
            if (marker == 0xDA || marker == 0xD9)
                break; // (the picture's data: no EXIF block before it)
            const size_t length = (size_t)(head[at + 2] << 8 | head[at + 3]);
            if (length < 2)
                break;
            if (marker == 0xE1)
            {
                const size_t room = got - (at + 4);
                orientation = exifOrientation(head + at + 4, length - 2 < room ? length - 2 : room);
                if (orientation != 1)
                    break;
            }
            at += 2 + length;
        }
    }
    free(head);
    return orientation;
}

// ---- SolarOS's picture to the script's pixels ----

static inline uint16_t swap16(uint16_t c) { return (uint16_t)(c << 8 | c >> 8); }

// The picture (w x h, three bytes a pixel, rows `stride` bytes apart) turned
// as its orientation says and brought to tw x th: each pixel the average of
// those it covers. False when the script was asked to stop.
static bool reduce(const uint8_t *from, int w, int h, size_t stride, int orientation, uint16_t *to, int tw, int th,
                   bool swapped)
{
    const bool turned = orientation >= 5; // (its width is the file's height)
    // the file's columns, or rows, counted from the other end
    const bool mirrorX = orientation == 2 || orientation == 3 || orientation == 7 || orientation == 8;
    const bool mirrorY = orientation == 3 || orientation == 4 || orientation == 6 || orientation == 7;
    const int pw = turned ? h : w, ph = turned ? w : h; // as shown
    for (int y = 0; y < th; y++)
    {
        const int oy0 = (int)((int64_t)y * ph / th);
        int oy1 = (int)((int64_t)(y + 1) * ph / th);
        if (oy1 <= oy0)
            oy1 = oy0 + 1;
        for (int x = 0; x < tw; x++)
        {
            const int ox0 = (int)((int64_t)x * pw / tw);
            int ox1 = (int)((int64_t)(x + 1) * pw / tw);
            if (ox1 <= ox0)
                ox1 = ox0 + 1;
            // the same box in the file: columns sx0..sx1, rows sy0..sy1
            int sx0 = turned ? oy0 : ox0, sx1 = turned ? oy1 : ox1;
            int sy0 = turned ? ox0 : oy0, sy1 = turned ? ox1 : oy1;
            if (mirrorX)
            {
                const int a = w - sx1;
                sx1 = w - sx0;
                sx0 = a;
            }
            if (mirrorY)
            {
                const int a = h - sy1;
                sy1 = h - sy0;
                sy0 = a;
            }
            unsigned r = 0, g = 0, b = 0, n = 0;
            for (int sy = sy0; sy < sy1; sy++)
            {
                const uint8_t *p = from + (size_t)sy * stride + (size_t)sx0 * 3;
                for (int sx = sx0; sx < sx1; sx++, p += 3)
                {
                    r += p[0];
                    g += p[1];
                    b += p[2];
                    n++;
                }
            }
            r = (r + n / 2) / n;
            g = (g + n / 2) / n;
            b = (b + n / 2) / n;
            const uint16_t c = (uint16_t)((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3);
            to[(size_t)y * tw + x] = swapped ? swap16(c) : c;
        }
        if ((y & 31) == 31)
        {
            // (a large picture takes a moment: the other tasks' turn, and Ctrl+C)
            ls.time->sleep_ms(1);
            if (livescriptStopRequested())
                return false;
        }
    }
    return true;
}

uint16_t *livescriptLoadPicture(const char *name, int fitW, int fitH, bool swapped, int *w, int *h)
{
    *w = *h = 0;
    char path[SOLAR_OS_NATIVE_STORAGE_PATH_MAX];
    if (!livescriptScriptFile(name, path, sizeof(path)))
    {
        livescriptPrint("livescript: %s: no such file\n", name != NULL ? name : "");
        return NULL;
    }
    const solar_os_native_image_api_v1_t *api = imageService();
    if (api == NULL || api->open == NULL || api->pixels == NULL || api->release == NULL)
    {
        livescriptPrint("livescript: %s: this firmware has no 'image' service to read pictures\n", name);
        return NULL;
    }
    solar_os_raster_image_t *image = NULL;
    const int opened = api->open(path, &image);
    solar_os_raster_image_pixels_t source = {};
    if (opened != 0 || image == NULL || api->pixels(image, &source) != 0 || source.data == NULL ||
        source.width == 0 || source.height == 0)
    {
        if (image != NULL)
            api->release(image);
        // (SolarOS gives the same error for a file that is no picture and
        // for one that is too large)
        livescriptPrint("livescript: %s: %s\n", name,
                        opened == SOLAR_OS_NATIVE_ERROR_NO_MEMORY
                            ? "not enough memory to read it"
                            : "not a picture SolarOS reads (JPEG, PNG, GIF, WebP), or too large "
                              "(2 million pixels and 4 MB at most)");
        return NULL;
    }
    const int orientation = jpegOrientation(path);
    const bool turned = orientation >= 5;
    const int pw = (int)(turned ? source.height : source.width);
    const int ph = (int)(turned ? source.width : source.height);
    // no larger than the box, its proportions kept; never made larger
    int tw = pw, th = ph;
    if (fitW > 0 && fitH > 0 && (pw > fitW || ph > fitH))
    {
        tw = fitW;
        th = (int)((int64_t)ph * fitW / pw);
        if (th > fitH)
        {
            th = fitH;
            tw = (int)((int64_t)pw * fitH / ph);
        }
        if (tw < 1)
            tw = 1;
        if (th < 1)
            th = 1;
    }
    uint16_t *pixels = (uint16_t *)malloc((size_t)tw * th * sizeof(uint16_t));
    bool ok = pixels != NULL;
    if (!ok)
        livescriptPrint("livescript: %s: no memory for its %d x %d pixels\n", name, tw, th);
    else
        ok = reduce(source.data, (int)source.width, (int)source.height, source.stride, orientation, pixels, tw, th,
                    swapped);
    api->release(image);
    if (!ok)
    {
        free(pixels);
        return NULL;
    }
    *w = tw;
    *h = th;
    return pixels;
}

// ---- for scripts ----
// loadJpeg(file) gives a picture's pixels, no larger than the script's
// frame (imageWidth() x imageHeight()), which presentCanvas() shows or the
// script copies into display[]; freeImage() gives its memory back, and the
// script's end does for those still held.

struct Held
{
    uint16_t *pixels;
};
static Held held[8];
static int lastW = 0, lastH = 0;

static uint16_t *scriptLoadJpeg(const char *name)
{
    livescriptStopIfRequested();
    lastW = lastH = 0;
    int slot = -1;
    for (int i = 0; i < (int)(sizeof(held) / sizeof(held[0])); i++)
        if (held[i].pixels == NULL)
            slot = i;
    if (slot < 0)
    {
        livescriptPrint("livescript: loadJpeg(): 8 pictures are held already (freeImage() gives one back)\n");
        return NULL;
    }
    int fitW = 0, fitH = 0;
    bool swapped = false;
    livescriptFrame(&fitW, &fitH, &swapped);
    int w = 0, h = 0;
    uint16_t *pixels = livescriptLoadPicture(name, fitW, fitH, swapped, &w, &h);
    livescriptStopIfRequested(); // (Ctrl+C while it was read: the script stops)
    if (pixels == NULL)
        return NULL;
    held[slot].pixels = pixels;
    lastW = w;
    lastH = h;
    return pixels;
}

static int scriptImageWidth() { return lastW; }
static int scriptImageHeight() { return lastH; }

// (only a picture loadJpeg() gave: any other pointer is left alone)
static void scriptFreeImage(const uint16_t *pixels)
{
    for (int i = 0; pixels != NULL && i < (int)(sizeof(held) / sizeof(held[0])); i++)
        if (held[i].pixels == pixels)
        {
            free(held[i].pixels);
            held[i].pixels = NULL;
        }
}

void livescriptImagesEnd()
{
    for (int i = 0; i < (int)(sizeof(held) / sizeof(held[0])); i++)
    {
        free(held[i].pixels);
        held[i].pixels = NULL;
    }
    lastW = lastH = 0;
}

void livescriptImagesBind()
{
    bindFunction((char *)"uint16_t*", (char *)"loadJpeg", (char *)"char*", (void *)scriptLoadJpeg);
    // (the same function: SolarOS reads other kinds of pictures too)
    bindFunction((char *)"uint16_t*", (char *)"loadPicture", (char *)"char*", (void *)scriptLoadJpeg);
    bindFunction((char *)"int", (char *)"imageWidth", NULL, (void *)scriptImageWidth);
    bindFunction((char *)"int", (char *)"imageHeight", NULL, (void *)scriptImageHeight);
    bindFunction((char *)"void", (char *)"freeImage", (char *)"uint16_t*", (void *)scriptFreeImage);
}
