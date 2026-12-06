// livescript: ESPLiveScript 2 on SolarOS.
//
//   livescript run FILE.sc             compile the script and run its main()
//   livescript run FILE.bin            load a compiled script and run its main()
//   livescript check FILE.sc           compile it only, and report its errors
//   livescript compile FILE.sc [-o OUT.bin]
//                                      compile it and save the result (FILE.bin)
//   livescript FILE.sc|FILE.bin        the same as run (what opening a file does)
//
// A foreground console app (lifecycle ABI 2, like SolarOS's lua): it runs in
// the display shell or the serial shell, writes to that terminal, and a
// script that calls enableGraphicMode() takes the session's screen (a display
// shell's; a serial shell has none). The compiler, and the script, run on
// the app's worker, with the stack the manifest declares.
#include "livescript.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asm_execute.h"
#include "binding.h"
#include "compile_progress.h"
#include "script_executable.h"

#define LIVESCRIPT_VERSION "0.3.0"

SOLAR_OS_NATIVE_APP_MANIFEST = {
    SOLAR_OS_NATIVE_APP_MANIFEST_MAGIC,
    SOLAR_OS_NATIVE_APP_LIFECYCLE_ABI,
    sizeof(solar_os_native_app_manifest_v2_t),
    SOLAR_OS_NATIVE_APP_CLASS_TUI,
    SOLAR_OS_NATIVE_APP_CONSOLE,
    32768,              // worker stack: the compiler recurses (a 5000-line game needs this much)
    2,                  // worker priority
    0,                  // internal RAM beyond the stack
    1024U * 1024U,      // PSRAM: the compiler's tables, a script's code and data
    20,                 // tick interval (ms)
    "livescript",
    "ESPLiveScript 2: compile a small C on the device and run it",
    ".sc", // not .bin: other programs use it too
};

// ---- the screen ----
//
// enableGraphicMode() takes the session's surface (console_gfx_acquire) and
// gives the script a frame of width x height RGB565 pixels, `display`;
// updateDisplay() shows it (gfx.blit_raster, gfx.present). Released when the
// script ends.

static solar_os_gfx_t *surface = NULL;
static uint16_t *frame = NULL;
static uint16_t *display = NULL; // what the script sees as `uint16_t *display`
static uint32_t width = 0, height = 0, stride = 0;
// updateDisplay() draws the frame into the session's own surface with
// gfx.blit_raster (as RGB888), which SolarOS converts for its display:
// the 256 colours of a colour surface, or black and white with gray
// patterns. Then gfx.present shows that surface, the one the terminal also
// uses, so nothing else repaints over the picture. Scripts see monochrome = 1
// on a black-and-white display.
static uint32_t monochrome = 0;
static uint8_t *rgb888 = NULL;

static void scriptEnableGraphicMode()
{
    if (surface != NULL)
        return;
    const char *why = NULL;
    uint16_t w = 0, h = 0;
    if (ls.gfx == NULL || ls.app->struct_size < offsetof(solar_os_native_foreground_api_v1_t, console_gfx_release) +
                                                      sizeof(void *) ||
        ls.app->console_gfx_acquire == NULL)
        why = "this firmware has no graphics for apps";
    else if (ls.app->console_gfx_acquire(&surface) != 0 || surface == NULL)
    {
        surface = NULL;
        why = "this session has no screen (a serial shell?)";
    }
    else if (!ls.gfx->dimensions(surface, &w, &h) || w == 0 || h == 0)
        why = "the screen's size is unknown";
    else if ((frame = (uint16_t *)calloc((size_t)w * h, sizeof(uint16_t))) == NULL ||
             (rgb888 = (uint8_t *)malloc((size_t)w * h * 3)) == NULL)
        why = "no memory for the frame";
    if (why != NULL)
    {
        if (surface != NULL)
        {
            (void)ls.app->console_gfx_release();
            surface = NULL;
        }
        livescriptPrint("livescript: enableGraphicMode(): %s\n", why);
        livescriptAbort();
    }
    width = w;
    height = h;
    stride = w;
    display = frame;
    solar_os_display_format_t f = ls.gfx->format(surface);
    monochrome = f == SOLAR_OS_DISPLAY_FORMAT_MONO1 || f == SOLAR_OS_DISPLAY_FORMAT_INDEX2;
}

// ---- text on the screen ----
//
// drawText()/drawNumber() queue text for the next updateDisplay(), which
// writes it with SolarOS's gfx.text over the frame, before presenting.

struct QueuedText
{
    int x, y; // y: the baseline
    uint32_t color;
    char text[48];
};
static QueuedText texts[24];
static int textCount = 0;
static solar_os_gfx_color_t textColor = 0;
static bool textColorSet = false;

static void queueText(int x, int y, const char *text)
{
    if (surface == NULL || textCount == (int)(sizeof(texts) / sizeof(texts[0])))
        return;
    QueuedText *q = &texts[textCount++];
    q->x = x;
    q->y = y;
    if (!textColorSet)
    {
        textColor = monochrome ? ls.gfx->gray(0) : ls.gfx->rgb(255, 255, 255);
        textColorSet = true;
    }
    q->color = textColor;
    strncpy(q->text, text != NULL ? text : "", sizeof(q->text) - 1);
    q->text[sizeof(q->text) - 1] = 0;
}

static void scriptDrawText(int x, int y, const char *text) { queueText(x, y, text); }

static void scriptDrawNumber(int x, int y, int n)
{
    char text[16];
    snprintf(text, sizeof(text), "%d", n);
    queueText(x, y, text);
}

static void scriptTextColor(int r, int g, int b)
{
    if (ls.gfx == NULL)
        return;
    textColor = monochrome ? ls.gfx->gray((uint8_t)((r * 77 + g * 150 + b * 29) >> 8)) : ls.gfx->rgb(r, g, b);
    textColorSet = true;
}

static void drawQueuedText()
{
    if (textCount == 0)
        return;
    for (int i = 0; i < textCount; i++)
    {
        ls.gfx->set_color(surface, texts[i].color);
        ls.gfx->text(surface, texts[i].x, texts[i].y, texts[i].text);
    }
    textCount = 0;
}

static void scriptUpdateDisplay()
{
    livescriptStopIfRequested();
    if (surface == NULL)
        return;
    // RGB565 to RGB888, for blit_raster
    uint32_t n = width * height;
    uint8_t *out = rgb888;
    for (uint32_t i = 0; i < n; i++)
    {
        uint16_t c = frame[i];
        uint8_t r = (uint8_t)((c >> 11) & 31), g = (uint8_t)((c >> 5) & 63), b = (uint8_t)(c & 31);
        *out++ = (uint8_t)((r << 3) | (r >> 2));
        *out++ = (uint8_t)((g << 2) | (g >> 4));
        *out++ = (uint8_t)((b << 3) | (b >> 2));
    }
    solar_os_gfx_raster_t raster;
    raster.pixels = rgb888;
    raster.pixels_size = (size_t)n * 3;
    raster.width = width;
    raster.height = height;
    raster.stride = (size_t)width * 3;
    raster.format = SOLAR_OS_GFX_RASTER_RGB888;
    (void)ls.gfx->blit_raster(surface, &raster, 0, 0, (int)width, (int)height, NULL);
    drawQueuedText();
    ls.gfx->present(surface);
    solar_os_native_foreground_cooperate(ls.app);
}

static void scriptClear()
{
    if (frame != NULL)
        memset(frame, 0, (size_t)width * height * 2);
}

static uint16_t scriptColor565(int r, int g, int b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3));
}

// FastLED's hsv2rgb_rainbow(h, s, v), as an RGB565 pixel: what scripts
// written for ESPLiveScript's other hosts call hsv2().
static uint8_t scale8(uint8_t i, uint8_t scale) { return (uint8_t)(((uint16_t)i * (1 + scale)) >> 8); }
static uint8_t scale8Video(uint8_t i, uint8_t scale)
{
    return (uint8_t)((((uint16_t)i * scale) >> 8) + ((i && scale) ? 1 : 0));
}

static uint16_t scriptHsv2(int hue, int sat, int val)
{
    uint8_t h = (uint8_t)hue, s = (uint8_t)sat, v = (uint8_t)val;
    uint8_t offset8 = (uint8_t)((h & 31) << 3);
    uint8_t third = scale8(offset8, 85), twothirds = scale8(offset8, 170);
    uint8_t r = 0, g = 0, b = 0;
    switch (h >> 5)
    {
    case 0: r = 255 - third; g = third; break;
    case 1: r = 171; g = 85 + third; break;
    case 2: r = 171 - twothirds; g = 170 + third; break;
    case 3: g = 255 - third; b = third; break;
    case 4: g = 171 - twothirds; b = 85 + twothirds; break;
    case 5: r = third; b = 255 - third; break;
    case 6: r = 85 + third; b = 171 - third; break;
    default: r = 170 + third; b = 85 - third; break;
    }
    if (s != 255)
    {
        if (s == 0)
            r = g = b = 255;
        else
        {
            uint8_t desat = scale8(255 - s, 255 - s);
            uint8_t satscale = 255 - desat;
            r = scale8(r, satscale) + desat;
            g = scale8(g, satscale) + desat;
            b = scale8(b, satscale) + desat;
        }
    }
    if (v != 255)
    {
        v = scale8Video(v, v);
        if (v == 0)
            r = g = b = 0;
        else
        {
            r = scale8(r, v);
            g = scale8(g, v);
            b = scale8(b, v);
        }
    }
    return scriptColor565(r, g, b);
}

static void releaseScreen()
{
    if (surface != NULL)
        (void)ls.app->console_gfx_release();
    surface = NULL;
    free(frame);
    free(rgb888);
    frame = display = NULL;
    rgb888 = NULL;
    width = height = stride = monochrome = 0;
    textCount = 0;
    textColorSet = false;
}

// ---- time, chance ----
// Each one that waits or is called often is a place where a stop ends the
// script.

static uint32_t scriptMillis()
{
    livescriptStopIfRequested();
    return (uint32_t)(ls.app->time_us() / 1000);
}

static uint32_t scriptMicros()
{
    livescriptStopIfRequested();
    return (uint32_t)ls.app->time_us();
}

static void scriptDelay(uint32_t ms)
{
    while (ms > 0)
    {
        livescriptStopIfRequested();
        uint32_t slice = ms > 50 ? 50 : ms;
        ls.app->sleep_ms(slice);
        ms -= slice;
    }
    livescriptStopIfRequested();
}

static uint32_t randomState = 1;

static uint32_t scriptRand(uint32_t n)
{
    randomState = randomState * 1103515245u + 12345u;
    uint32_t r = randomState >> 8;
    return n ? r % n : r;
}

static void bindAll()
{
    bindFunction((char *)"uint32_t", (char *)"millis", NULL, (void *)scriptMillis);
    bindFunction((char *)"uint32_t", (char *)"micros", NULL, (void *)scriptMicros);
    bindFunction((char *)"void", (char *)"delay", (char *)"uint32_t", (void *)scriptDelay);
    bindFunction((char *)"uint32_t", (char *)"rand", (char *)"uint32_t", (void *)scriptRand);
    bindFunction((char *)"void", (char *)"enableGraphicMode", NULL, (void *)scriptEnableGraphicMode);
    bindFunction((char *)"void", (char *)"updateDisplay", NULL, (void *)scriptUpdateDisplay);
    bindFunction((char *)"void", (char *)"clear", NULL, (void *)scriptClear);
    bindFunction((char *)"uint16_t", (char *)"color565", (char *)"int,int,int", (void *)scriptColor565);
    bindFunction((char *)"uint16_t", (char *)"hsv2", (char *)"int,int,int", (void *)scriptHsv2);
    bindFunction((char *)"void", (char *)"drawText", (char *)"int,int,char*", (void *)scriptDrawText);
    bindFunction((char *)"void", (char *)"drawNumber", (char *)"int,int,int", (void *)scriptDrawNumber);
    bindFunction((char *)"void", (char *)"textColor", (char *)"int,int,int", (void *)scriptTextColor);
    // a pointer, read again at each use: enableGraphicMode() sets it
    bindVariable((char *)"uint16_t *", (char *)"display", NULL, (void *)&display);
    bindVariable((char *)"uint32_t", (char *)"width", NULL, (void *)&width);
    bindVariable((char *)"uint32_t", (char *)"height", NULL, (void *)&height);
    bindVariable((char *)"uint32_t", (char *)"stride", NULL, (void *)&stride);
    bindVariable((char *)"uint32_t", (char *)"monochrome", NULL, (void *)&monochrome);
}

// ---- files ----

// The whole of a file, with a 0 after it; *size gets its length.
static char *readFile(const char *name, uint32_t *size)
{
    char path[160];
    if (ls.app->resolve_path(name, path, sizeof(path)) != 0)
    {
        livescriptPrint("livescript: %s: no such path\n", name);
        return NULL;
    }
    *size = 0;
    if (ls.app->file_size(path, size) != 0)
    {
        livescriptPrint("livescript: %s: cannot read it\n", path);
        return NULL;
    }
    char *data = (char *)malloc((size_t)*size + 1);
    if (data == NULL)
    {
        livescriptPrint("livescript: %s: no memory for %u bytes\n", path, (unsigned)*size);
        return NULL;
    }
    uint32_t done = 0;
    while (done < *size)
    {
        size_t want = *size - done > 32768 ? 32768 : *size - done;
        size_t got = 0;
        if (ls.app->read_file(path, done, data + done, want, &got) != 0 || got == 0)
        {
            livescriptPrint("livescript: %s: read failed at byte %u\n", path, (unsigned)done);
            free(data);
            return NULL;
        }
        done += (uint32_t)got;
    }
    data[*size] = 0;
    return data;
}

static bool endsWith(const char *s, const char *suffix)
{
    size_t n = strlen(s), m = strlen(suffix);
    return n >= m && strcmp(s + n - m, suffix) == 0;
}

// the host's other work goes on during a long compile
static void compileProgress(int, const char *, void *)
{
    solar_os_native_foreground_cooperate(ls.app);
}

static unsigned msSince(uint64_t t0) { return (unsigned)((ls.app->time_us() - t0) / 1000); }

// ---- the commands ----

// livescript check FILE.sc
static int check(const char *name)
{
    uint32_t size;
    char *text = readFile(name, &size);
    if (text == NULL)
        return 1;
    uint64_t t0 = ls.app->time_us();
    bool ok = checkScript(text);
    free(text);
    if (ok)
        livescriptPrint("%s: no errors (%u ms)\n", name, msSince(t0));
    return ok ? 0 : 1;
}

// livescript compile FILE.sc [-o OUT.bin]: the script's machine code and
// what it needs to be loaded (parseScriptToBinary()), saved for run to load
// without compiling.
static int compile(const char *name, const char *out)
{
    char outName[160];
    if (out == NULL)
    {
        // FILE.sc -> FILE.bin, anything else -> FILE.bin after it
        size_t n = strlen(name);
        if (endsWith(name, ".sc"))
            n -= 3;
        if (n + 5 > sizeof(outName))
        {
            livescriptPrint("livescript: %s: name too long\n", name);
            return 1;
        }
        memcpy(outName, name, n);
        strcpy(outName + n, ".bin");
        out = outName;
    }
    char path[160];
    if (ls.app->resolve_path(out, path, sizeof(path)) != 0)
    {
        livescriptPrint("livescript: %s: no such path\n", out);
        return 1;
    }
    uint32_t size;
    char *text = readFile(name, &size);
    if (text == NULL)
        return 1;
    uint64_t t0 = ls.app->time_us();
    uint32_t binSize = 0;
    uint8_t *bin = parseScriptToBinary(text, &binSize);
    free(text);
    if (bin == NULL)
        return 1; // the compiler has said why
    unsigned ms = msSince(t0);
    int err = ls.app->replace_file(path, bin, binSize);
    free(bin);
    if (err != 0)
    {
        livescriptPrint("livescript: %s: cannot write it (%d)\n", path, err);
        return 1;
    }
    livescriptPrint("%s: compiled in %u ms, %u bytes saved to %s\n", name, ms, (unsigned)binSize, path);
    return 0;
}

// livescript run FILE.sc | FILE.bin: compiled now, or loaded as compile
// saved it, then main()
static int run(const char *name)
{
    bool binary = endsWith(name, ".bin");
    uint32_t size;
    char *data = readFile(name, &size);
    if (data == NULL)
        return 1;
    // scripts' code in PSRAM, run through its instruction alias (the code
    // service makes it visible to instruction fetch)
    setScriptCodeMemory(SCRIPT_CODE_PSRAM);
    uint64_t t0 = ls.app->time_us();
    ScriptExecutable exec = binary ? createExecutableFromBuffer((const uint8_t *)data, size) : parseScript(data);
    free(data);
    if (!exec.isExeExists())
        return 1; // the compiler or the loader has said why
    livescriptPrint("%s: %u bytes of code, %s in %u ms\n", name, (unsigned)exec.exe.binary_size,
                    binary ? "loaded" : "compiled", msSince(t0));
    livescriptSetRunning(&exec.exe);
    bool completed = exec.execute("main");
    livescriptSetRunning(NULL);
    releaseScreen();
    exec.free();
    return completed ? 0 : 1;
}

static void usage()
{
    livescriptPrint("livescript " LIVESCRIPT_VERSION " (ESPLiveScript 2)\n"
                    "  livescript run FILE.sc             compile and run main()\n"
                    "  livescript run FILE.bin            load a compiled script and run main()\n"
                    "  livescript check FILE.sc           compile only, report errors\n"
                    "  livescript compile FILE.sc [-o OUT.bin]\n"
                    "                                     compile and save (default FILE.bin)\n");
    if (ls.code == NULL)
        livescriptPrint("This firmware has no 'code' service: scripts can be checked and compiled, not run.\n");
}

// Started from a display shell, livescript is a session of its own, which
// closes when it returns, and whatever it printed with it. So it says how it
// ended and waits for a key (as SolarOS's own error screens do); Ctrl+] or
// closing the session does not wait.
static int finish(int status, const char *outcome)
{
    ls.app->set_exit_code(status);
    if (livescriptStopRequested())
        return status;
    livescriptPrint("\n-- %s -- press a key to close --", outcome);
    while (!livescriptStopRequested())
    {
        solar_os_native_foreground_key_v1_t key;
        bool available = false;
        if (ls.app->read_key(&key, &available) != 0)
            break;
        if (available && !key.reset && key.action == SOLAR_OS_NATIVE_FOREGROUND_KEY_PRESS)
            break;
        if (!available)
            ls.app->sleep_ms(20);
    }
    livescriptPrint("\n");
    return status;
}

extern "C" __attribute__((visibility("default"))) int app_main(int argc, char **argv)
{
    if (!livescriptConnect())
        return 1;
    const char *command = NULL, *name = NULL, *out = NULL;
    bool bad = false;
    if (argc == 2 && (endsWith(argv[1], ".sc") || endsWith(argv[1], ".bin")))
    {
        command = "run"; // livescript FILE: what opening a file does
        name = argv[1];
    }
    else if (argc >= 3)
    {
        command = argv[1];
        name = argv[2];
        if (strcmp(command, "compile") == 0 && argc == 5 && strcmp(argv[3], "-o") == 0)
            out = argv[4];
        else if (argc != 3 ||
                 (strcmp(command, "run") != 0 && strcmp(command, "check") != 0 && strcmp(command, "compile") != 0))
            bad = true;
    }
    else
        bad = argc >= 2;
    if (command == NULL || bad)
    {
        usage();
        return finish(bad ? 2 : 0, bad ? "unknown command" : "livescript");
    }
    if (strcmp(command, "run") == 0 && ls.code == NULL)
    {
        livescriptPrint("livescript: this firmware cannot run compiled code yet (no 'code' service); "
                        "'livescript check %s' compiles it\n",
                        name);
        return finish(1, "cannot run");
    }
    livescriptConstruct();
    bindAll(); // a saved binary finds its names when it is loaded
    setCompileProgress(compileProgress, NULL);
    int status = strcmp(command, "check") == 0     ? check(name)
                 : strcmp(command, "compile") == 0 ? compile(name, out)
                                                   : run(name);
    releaseScreen();
    livescriptRelease();
    const char *outcome = status == 0                     ? (strcmp(command, "run") == 0 ? "the script has ended" : "done")
                          : strcmp(command, "run") == 0    ? "the script stopped, see above"
                                                           : "failed, see above";
    return finish(status, outcome);
}
