// livescript: ESPLiveScript 2 on SolarOS.
//
//   livescript run FILE.sc     compile the script and run its main()
//   livescript check FILE.sc   compile it only, and report its errors
//   livescript FILE.sc         the same as run (what opening a .sc file does)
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

#define LIVESCRIPT_VERSION "0.2.0"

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
    ".sc",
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

// ---- the script's text ----

static char *readScript(const char *name)
{
    char path[160];
    if (ls.app->resolve_path(name, path, sizeof(path)) != 0)
    {
        livescriptPrint("livescript: %s: no such path\n", name);
        return NULL;
    }
    uint32_t size = 0;
    if (ls.app->file_size(path, &size) != 0)
    {
        livescriptPrint("livescript: %s: cannot read it\n", path);
        return NULL;
    }
    char *text = (char *)malloc((size_t)size + 1);
    if (text == NULL)
    {
        livescriptPrint("livescript: %s: no memory for %u bytes\n", path, (unsigned)size);
        return NULL;
    }
    uint32_t done = 0;
    while (done < size)
    {
        size_t want = size - done > 32768 ? 32768 : size - done;
        size_t got = 0;
        if (ls.app->read_file(path, done, text + done, want, &got) != 0 || got == 0)
        {
            livescriptPrint("livescript: %s: read failed at byte %u\n", path, (unsigned)done);
            free(text);
            return NULL;
        }
        done += (uint32_t)got;
    }
    text[size] = 0;
    return text;
}

// the host's other work goes on during a long compile
static void compileProgress(int, const char *, void *)
{
    solar_os_native_foreground_cooperate(ls.app);
}

static int runOrCheck(bool run, const char *name)
{
    char *text = readScript(name);
    if (text == NULL)
        return 1;
    bindAll();
    setCompileProgress(compileProgress, NULL);
    uint64_t t0 = ls.app->time_us();
    if (!run)
    {
        bool ok = checkScript(text);
        free(text);
        if (ok)
            livescriptPrint("%s: no errors (%u ms)\n", name, (unsigned)((ls.app->time_us() - t0) / 1000));
        return ok ? 0 : 1;
    }
    // scripts' code in PSRAM, run through its instruction alias (the code
    // service makes it visible to instruction fetch)
    setScriptCodeMemory(SCRIPT_CODE_PSRAM);
    ScriptExecutable exec = parseScript(text);
    free(text);
    if (!exec.isExeExists())
        return 1; // the compiler has said why
    livescriptPrint("%s: %u bytes of code, compiled in %u ms\n", name, (unsigned)exec.exe.binary_size,
                    (unsigned)((ls.app->time_us() - t0) / 1000));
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
                    "  livescript run FILE.sc     compile and run main()\n"
                    "  livescript check FILE.sc   compile only, report errors\n");
    if (ls.code == NULL)
        livescriptPrint("This firmware has no 'code' service: scripts can be checked, not run.\n");
}

static bool endsWith(const char *s, const char *suffix)
{
    size_t n = strlen(s), m = strlen(suffix);
    return n >= m && strcmp(s + n - m, suffix) == 0;
}

extern "C" __attribute__((visibility("default"))) int app_main(int argc, char **argv)
{
    if (!livescriptConnect())
        return 1;
    bool run;
    const char *name;
    if (argc >= 3 && (strcmp(argv[1], "run") == 0 || strcmp(argv[1], "check") == 0))
    {
        run = strcmp(argv[1], "run") == 0;
        name = argv[2];
    }
    else if (argc == 2 && endsWith(argv[1], ".sc"))
    {
        run = true;
        name = argv[1];
    }
    else
    {
        usage();
        ls.app->set_exit_code(argc < 2 ? 0 : 2);
        return argc < 2 ? 0 : 2;
    }
    if (run && ls.code == NULL)
    {
        livescriptPrint("livescript: this firmware cannot run compiled code yet (no 'code' service); "
                        "'livescript check %s' compiles it\n",
                        name);
        ls.app->set_exit_code(1);
        return 1;
    }
    livescriptConstruct();
    int status = runOrCheck(run, name);
    releaseScreen();
    livescriptRelease();
    ls.app->set_exit_code(status);
    return status;
}
