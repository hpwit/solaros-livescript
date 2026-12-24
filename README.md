# LiveScript on SolarOS

[ESPLiveScript 2](https://github.com/hpwit/new-parser) is a C-like language
that compiles to Xtensa machine code on the device. LiveScript is an optional
[SolarOS](https://github.com/nilseuropa/solar_os) package for ESP32-S3 devices
with PSRAM. Running scripts requires SolarOS 4.19.3 or later with native
module support.

## Install and run

Install the runtime from the package catalog for your firmware version.

```text
pkg install livescript
```

Open `edit hello.sc`, save the following script, then run
`livescript run hello.sc` from the shell.

```c
int main()
{
    printfln("Hello from LiveScript");
    return 0;
}
```

On firmware with LiveScript support in Playground, use the same commands as
for other Playground scripts. Install the runtime first.

```text
playground refresh
playground install hello-livescript
playground run hello-livescript
```

| Command | What it does |
|---|---|
| `livescript run FILE.sc [ARGS]` | Compile the source in memory and call its `main()`. ARGS reach the script through `argc` and `arg(i)`. |
| `livescript check FILE.sc` | Compile for diagnostics without running the script. |
| `livescript compile FILE.sc` | Save the compiled script as `FILE.bin` next to the source. |
| `livescript compile FILE.sc -o OUT.bin` | Save the compiled script to another path. |
| `livescript run FILE.bin [ARGS]` | Load a compiled script and call its `main()` with the same argument bindings as for source. |
| `livescript FILE.sc` or `livescript FILE.bin` | Run the given file. |

The shell displays live compile progress for `run FILE.sc`, `check`, and
`compile`. The progress line clears when compilation ends.

Share `.sc` sources. Compiled `.bin` files contain Xtensa machine code and
depend on the LiveScript runtime version that produced them. Playground
entries use `.sc` files. Arguments after the script name reach it through
`argc` and `arg(i)`.

Ctrl+C stops a script the next time it calls a cancellation-aware function
such as `delay()`, `millis()`, `micros()`, `printf()` or `updateDisplay()`.
Include one of these calls in long-running loops. Graphical scripts draw on
their display session. A direct run from a port shell borrows the primary
display. SolarOS redraws the terminal when the script exits.

With firmware that supports resumable LiveScript sessions, `Alt+Tab` or
`Alt+Right` pauses a running display script at one of these calls. Switch back
to continue with its script state and frame buffers intact. The optional
hardware `framebuffer` service still requires an uninterrupted display session.

## What a script can call

Scripts can call the compiler's built-ins (`printf`, `printfln`, `alloc`,
`free`, `readInt`, `writeInt`, and the vector helpers) and the LiveScript
bindings below. LiveScript 0.7.0 adds keyboard input, file reads, and
RGB565 byte-order control. LiveScript 0.8.0 adds script arguments, WAD files,
resolutions, Game Boy cartridges and maths functions for solarOSmatouch's games.
LiveScript 0.9.0 uses ESPLiveScript 2.5.0: the compiler is 18% faster on
the board for the same machine code, takes C escapes in strings, and stops
with an error where it used to give wrong code. LiveScript 0.10.0 adds the
touch screen, the script's own tasks and the network (below). LiveScript
0.11.0 adds sound on SolarOS's synthesizer, with music played in the
background. LiveScript 0.12.0 adds UI widgets and background playback of WAV
and MP3 files on firmware with the corresponding codecs.

| | |
|---|---|
| `uint32_t millis()`, `uint32_t micros()` | time on the device |
| `void delay(uint32_t ms)` | wait |
| `uint32_t rand(uint32_t n)` | 0..n-1 |
| `void enableGraphicMode()` | borrow the screen: a frame of `width` x `height` pixels |
| `void enableDirectGraphicMode()` | borrow a full RGB565 frame in display byte order |
| `uint16_t *display`, `uint32_t width, height, stride` | the frame, RGB565, `display[y * stride + x]` |
| `uint16_t color565(int r, int g, int b)` | a pixel's colour |
| `uint16_t hsv2(int h, int s, int v)` | a pixel's colour from hue, saturation, value (FastLED's rainbow) |
| `void updateDisplay()` | show the frame |
| `void presentCanvas(uint16_t *pixels, int w, int h, int fit)` | since 0.8.1, show a separate packed RGB565 canvas in display byte order after `enableDirectGraphicMode()`. Centers it with black margins and preserves its aspect ratio. Use `fit = 1` to fill the available area or `fit = 0` for native size when it fits |
| `void clear()` | the frame to black |
| `void keepFrame(int on)` | with the optional framebuffer service: 1, the next frame starts as a copy of the screen (for a script that only redraws what moved); 0, the default, a plain swap |
| `void setPixelSize(int n)` | with the optional framebuffer service: each pixel shown as n x n (1..5), `width` and `height` divided by n, `stride` unchanged |
| `void drawText(int x, int y, char *text)`, `void drawNumber(int x, int y, int n)` | text over the frame at the next `updateDisplay()` (y: the baseline) |
| `void textColor(int r, int g, int b)` | their colour |
| `void textSize(int n)` | their size: each dot of the 5x7 font n x n (1..8); 1, the default, is SolarOS's own font with gfx |
| `uint32_t monochrome` | 1 on a black-and-white display |
| `int readKey()` | next key press or repeat, 0 when none is queued. Returns a character or key code, including 128–131 for Up, Down, Left, and Right, 27 for Escape, and 10 for Enter |
| `int keyHeld(int c)` | 1 while a key that produced `c` is held |
| `void usePhysicalKeys()` | since 0.8.2, call before reading input to use unshifted US QWERTY key positions for printable game controls. Sources without a keyboard usage code fall back to their usual key code, with ASCII letters folded to lowercase |
| `int pause()` | discard queued keys and wait for an ASCII key. Returns 0 if keyboard capture is unavailable |
| `int touched()`, `int touchX()`, `int touchY()` | the touch screen: 1 while a finger is on it, and where it is (or was last), in the pixels of the script's display, rotated with it. They read the foreground session's pointer queue, routed to the script's display and rotated with it: SolarOS whose LiveScript launcher has pointer events (`SOLAR_OS_NATIVE_APP_POINTER_EVENTS`, from 4.19.8); before, `touched()` stays 0. A press stays down until `touched()` or `touchIn()` has reported it and for 120 ms more, so that a quick tap is not lost between two frames, nor by a script that checks several controls one after the other. SolarOS reports one finger |
| `int touchIn(int x0, int y0, int x1, int y1)` | 1 while the finger is in that rectangle (x0 <= x < x1, y0 <= y < y1): a key of a game pad drawn on the screen |
| `int touchWidth()`, `int touchHeight()` | the size of the touch coordinates (the screen's, once `enableGraphicMode()` has run; 800 x 480 before), to place zones whatever the display |
| `void swapColorBytes(int on)` | 1 makes `color565()` and `hsv2()` return high-byte-first pixels. It also selects high-byte-first pixels for `enableGraphicMode()`. Set 0 to restore the defaults |
| `int loadFile(char *name, uint8_t *buffer, int max)` | read up to `max` bytes into `buffer`. Returns the number of bytes read or -1 on error. **A file's name**, here and in `playSound()`, `loadJpeg()`, `uiImage()`, `uiCanvasSave()`: a name that starts with `/` is a path of its own (`/sd/photos/a.jpg`); any other is from the folder of the running `.sc` or `.bin` (`a.jpg` next to it, `pictures/a.jpg`, `../a.jpg`), then, when it is not there, from the shell's directory |
| `uint16_t *loadJpeg(char *file)`, `int imageWidth()`, `int imageHeight()`, `freeImage(uint16_t *pixels)` | a picture file's pixels, read by SolarOS's `image` service: a JPEG (baseline or progressive), a PNG, a GIF or a WebP file of up to 2 million pixels and 4 MB (`loadPicture()` is the same function). The pixels are in the frame's colours, row after row, no larger than the script's frame: a larger picture is brought down to it, its proportions kept, each pixel the average of those it covers, and a photograph's EXIF orientation is followed. `imageWidth()` and `imageHeight()` are the size it has. 0 when the file cannot be shown (the terminal says why). Up to 8 pictures held; `freeImage()` gives one back, the script's end all of them |
| `int argc`, `int arg(int i)`, `float argf(int i)`, `char *argstr(int i)` | the script's arguments, as in `livescript run game.sc 1` |
| `uint8_t *wad`, `int wadLoaded`, `int wadFind(char *name)`, `int wadSprite(char *prefix, int frame, int angle)` | load the PWAD or IWAD next to the script before `main()`. `game.sc`, `game.bin`, and, since 0.8.1, Playground's cached `game.sc.playground.bin` load `game.wad`. `wadFind()` returns where a lump starts in `wad[]`, or -1 |
| `void setResolution(r)` with `M800x480`, `M400x240`, `M266x160`, `M200x120`, `M160x96` or `W400x240` | solarOSmatouch's resolutions: a pixel size, or 400x240 centred on the panel at one panel pixel each |
| `int romCount()`, `int romNameChar(int i, int j)`, `int romLoad(int i)`, `uint8_t *rom` | the `.gb` files in the script's directory, `/flash` and `/sdcard`, for the Game Boy emulator |
| `float sin(float)`, `atan2(float, float)`, `hypot(float, float)`, `log(float)`, `uint8_t sin8(uint8_t)` | maths |

`setPixelsize()` and `setResolution()` require the optional MaTouch 800×480
framebuffer with an 800-pixel stride. The runtime stops the script with a
message if that framebuffer is unavailable.

Call `swapColorBytes(1)` before `enableGraphicMode()` to let LiveScript
select a compatible display path.

In a SolarOS display session with foreground LiveScript support, keyboard,
navigation, and other key sources share the session's input queue. The app-exit
key and Ctrl+C stop the script. When run directly from a port shell or on older
firmware, the first keyboard call tries to capture a ready input source and
releases it when the script ends.

With `usePhysicalKeys()`, the W/A/S/D positions give the same codes on
QWERTY and AZERTY keyboards. Arrow keys keep their usual codes. This mode
applies only to the running script.

With `enableGraphicMode()`, the frame goes through the lease's drawing surface
(`gfx.blit_raster`, `gfx.text`, `gfx.present`), which SolarOS converts for
every display it supports: 256 colours on a colour panel, black and white with
gray patterns on e-paper and reflective LCDs. E-paper shows a frame in about a
second.

`enableDirectGraphicMode()` uses the frame presenter in `display.lease`.
Write a full frame in high-byte-first RGB565 using `rgb565swap()` in shaders
or `swapColorBytes(1)` with `color565()` and `hsv2()`.
SolarOS presents RGB565 directly or dithers it on monochrome targets. Displays
without a frame presenter use the lease's drawing surface with the same script
pixel format. Always read `width`, `height`, and `stride` after opening the lease.
`updateDisplay()` can queue the frame and replace `display` with the next
writable buffer. Use the current pointer and redraw the whole frame each time.
When using the presenter, LiveScript reports submitted, presented and replaced
frames on exit. Use `enableGraphicMode()` if the script retains pixels between
updates.

With `enableGraphicMode()` and the optional `framebuffer` service,
`display` can be the panel's back buffer. `updateDisplay()` then swaps the
buffers at the next vertical blank. `keepFrame(1)` copies the displayed
pixels to the next buffer. See [host hooks](docs/host-hooks.md).

The examples run from any shell. Graphical examples need a display.
Tetris and GT 32 use a 400×240 logical canvas that fits the current display.
Both games use a keyboard for controls.

| | |
|---|---|
| [gameoflife.sc](examples/gameoflife.sc) | Conway's Game of Life on the whole screen, cells coloured by age (black on white on a black-and-white display), the generation drawn in a corner |
| [bouncingballs.sc](examples/bouncingballs.sc) | 20 balls bouncing off the edges, colours from `hsv2()` |
| [ballshader.sc](examples/ballshader.sc) | a chrome ball over a checkerboard, ray traced eight pixels at a time and scaled to fit the display |
| [mandelbrot_direct.sc](examples/mandelbrot_direct.sc) | a 500-frame Mandelbrot zoom using the RGB565 frame presenter. Reports shader time, buffer exchange time and the presenter frame counts |
| [tetris.sc](examples/tetris.sc) | falling blocks. Use the arrows or Q/D to move, Z or Up to turn, S or Down to descend, and Space to drop |
| [gt32.sc](examples/gt32.sc) | the compiler's CitySandbox port. Keep [gt32.wad](examples/gt32.wad) next to the script. Use the arrows or Q/D/Z/S to move, Enter or E to select, Space to brake, and Escape for the title screen |
| [driftwing.sc](examples/driftwing.sc), [gameboy.sc](examples/gameboy.sc), [ironforge.sc](examples/ironforge.sc), [lumenfall.sc](examples/lumenfall.sc), [mazechase.sc](examples/mazechase.sc), [neonracer.sc](examples/neonracer.sc), [prismbreak.sc](examples/prismbreak.sc), [valmora.sc](examples/valmora.sc), [valmoralow.sc](examples/valmoralow.sc), [vault13h.sc](examples/vault13h.sc), [wickwire.sc](examples/wickwire.sc), [wickwirelow.sc](examples/wickwirelow.sc) | solarOSmatouch's games, copied by `tools/make_games.py`. Keep each WAD next to its script. They draw for an 800x480 panel with the framebuffer service |
| [hello.sc](examples/hello.sc), [blink.sc](examples/blink.sc) | text only, from any shell |
| [terminal.sc](examples/terminal.sc) | writing on the terminal: `printf()`, `printfln()`, a table of numbers, a timing |
| [textcolors.sc](examples/textcolors.sc) | text on the screen in colours and four sizes (`textColor()`, `textSize()`) over a moving rainbow. Any key ends it |
| [keyboard.sc](examples/keyboard.sc) | the keyboard: `keyHeld()` moves a square with the arrows or Z/Q/S/D, `readKey()` writes what you type. Escape ends it |
| [checkerball.sc](examples/checkerball.sc) | a red and white checkered ball that turns and bounces in a room of lines, sized from `width` and `height` and timed by `millis()`: the same picture on any screen. Only what the ball covered is drawn again at each frame. `q` or Esc ends it, and the terminal says how many frames a second it drew |
| [jpeg/jpeg.sc](examples/jpeg/jpeg.sc) | a photograph on the screen without the toolkit: `loadJpeg()`, its pixels copied into `display[]`. `livescript run jpeg.sc /sd/a.jpg` shows another file |

The three simple examples in QEMU's colour board (480x320): the terminal, text in colours and sizes, the keyboard's start screen.

<img src="docs/images/terminal.png" width="300"> <img src="docs/images/textcolors.png" width="300"> <img src="docs/images/keyboard.png" width="300">

### Tasks

A script can run its own functions on tasks of their own (the compiler's
`startTask()`), on SolarOS's thread service. A task function is `void f(int)`.

| | |
|---|---|
| `int startTask(f, arg)`, `int startTaskOn(f, arg, core, priority, stack)` | runs `f(arg)` on a task: the task's number, or -1. `core` 0 or 1 (another value: 1); `stack` 2048 to 16384 bytes (the service's range), from internal RAM; `priority` is not used |
| `waitTask(t)`, `int taskRunning(t)`, `stopTask(t)` | waits for task `t`; 1 while it runs; asks it to stop |
| `lock(n)`, `unlock(n)` | 8 locks, `n` from 0 to 7, for the globals the tasks share |

- A task stops when asked (`stopTask()`, the end of `main()`, Ctrl+C) at a cancellation point such as `delay()`, `printf()` or a wait in `lock()`. Include one in each long-running task loop. `main()` releases its locks before joining the tasks.
- A task's loop gives its core back for a millisecond every 50 ms of work, at those calls, as `main()` does.
- **The screen, the keys and the touch screen are `main()`'s**: SolarOS's foreground calls belong to its thread. From a task, `updateDisplay()`, `readKey()`, `touched()`... do nothing (and say so once). A task may write into `display`, which `main()` then shows: a frame drawn by several tasks.
- At most 8 tasks; each stack comes from internal RAM, which some boards are short of: keep them small.

[tasks.sc](examples/tasks.sc) has two tasks adding under a lock, then one stopped.

### The network

Through SolarOS's net service: one context for the run, closed with it. Turn
Wi-Fi on first (`wifi on`). TCP, TLS and UDP require the firmware's
`service.script-network` package. On builds with only `network.base`,
`netPing()` is available and socket calls return `-1`.

| | |
|---|---|
| `int netConnect(char *host, int port)`, `int netConnectTLS(char *host, int port)` | a TCP connection, or TLS checked against the firmware's trust bundle: the socket, or -1 |
| `int netUdp(int localPort)`, `int netSendTo(int u, char *host, int port, char *data, int len)` | UDP |
| `int netSend(int s, char *data, int len)`, `int netPrint(int s, char *text)` | bytes sent (all), -1 on an error |
| `int netRecv(int s, char *buf, int max, int timeoutMs)` | bytes received, 0 if none came in time, -1 when closed; on UDP, the sender is then `netRemoteIP()`, `netRemotePort()` |
| `netClose(int s)`, `char *netRemoteIP(int s)`, `int netRemotePort(int s)` | |
| `int netPing(char *host, int timeoutMs)` | the round trip in ms, -1 if no reply |
| `int netReady()`, `char *netLocalIP()` | 1 once Wi-Fi has an address, and which |

- `netListen()` and `netAccept()` give -1: SolarOS's net service has no TCP server.
- 8 sockets per script, closed when `main()` ends. The calls work from tasks too; a `netRecv()` that waits does so in slices of 20 ms, so that Ctrl+C stops it and the other tasks' calls go through.

[net.sc](examples/net.sc) prints the board's address, a ping, and a page over HTTP and HTTPS.
[ntpclock.sc](examples/ntpclock.sc) sets a clock from `pool.ntp.org` over UDP and keeps it with `millis()`, asking again every 15 minutes: a dial, the time and the date, sized to the screen. Its argument is the time zone in hours (`livescript run ntpclock.sc 1`, `5.5`).

### Sound

On SolarOS's synthesizer (the `audio.voice` service): 8 voices sharing one
sound, on the board's default audio output.

| | |
|---|---|
| `synthWave(int w)` | the waveform: 0 square, 1 triangle, 2 saw, 3 sine, 4 noise |
| `synthEnvelope(int attackMs, int decayMs, int sustainPercent, int releaseMs)` | how each note starts and fades |
| `synthFilter(int cutoffHz, int resonancePercent)` | a low-pass filter |
| `noteOn(int note, int velocity)`, `noteOff(int note)`, `allNotesOff()` | a MIDI note (60: middle C), velocity 1 to 127 |
| `int playMusic(char *tune, int loop)` | starts an MML tune in the background. Returns 0 on start or -1 if the tune has no notes or rests, the player cannot start, or the synthesizer rejects an opening note. |
| `stopMusic()`, `int musicPlaying()` | stops it; 1 while it plays |

- **MML**: up to 4 parts separated by `;`, played together. In a part: notes `c d e f g a b` (`+` or `#` sharp, `-` flat), each with an optional length (`4` a quarter, `8` an eighth...) and dots; `r` a rest; `o4` the octave, `<` and `>` one down and up; `l8` the length of the notes that give none; `t120` the tempo (quarters a minute); `v100` the velocity; `n60` a note by its number.
- If a later note cannot play, for example when the audio output is busy after an opening rest, the player reports the error in the shell and `musicPlaying()` returns 0.
- The tune is copied and played on a worker of the thread service, pinned to core 0. On firmware with LiveScript foreground suspend, switching away pauses the tune and releases the audio output. Returning resumes the tune and any held notes. The music and every note stop when the script ends.
- The language does not join string literals: a tune is one literal (or a `char *` global).

[music3d.sc](examples/music3d.sc) turns a shaded torus over a starfield while three parts (melody, bass, arpeggio) play in the background. The demo draws into one half-resolution buffer and enlarges each frame with `presentCanvas()`.

### Applications

Buttons, labels, text boxes, checkboxes, sliders, dropdown lists, menus, message boxes and pictures to draw in, drawn and run by the runtime (the compiler's `script_ui.h`) with the look of a classic Windows application or, with `uiTheme(1)`, a console look in the style of LCARS, their actions functions of the script. **[The tutorial](docs/ui_tutorial.md)** builds the applications step by step, from one button to a calculator, a paint application and the console look; its scripts are in [examples/ui](examples/ui).

The tutorial's applications on a 480 x 320 screen (pictures drawn by the library itself, on a computer):

| | |
|---|---|
| ![1. A button and a message](docs/ui/1_hello_message.png)<br>**1. A button and a message** · [1_hello.sc](examples/ui/1_hello.sc) | ![2. A question, and a key](docs/ui/2_quit_question.png)<br>**2. A question, and a key** · [2_quit.sc](examples/ui/2_quit.sc) |
| ![3. A text box](docs/ui/3_textbox.png)<br>**3. A text box** · [3_textbox.sc](examples/ui/3_textbox.sc) | ![4. A counter](docs/ui/4_counter.png)<br>**4. A counter** · [4_counter.sc](examples/ui/4_counter.sc) |
| ![5. A checkbox and a slider](docs/ui/5_options.png)<br>**5. A checkbox and a slider** · [5_options.sc](examples/ui/5_options.sc) | ![6. Colours and other properties](docs/ui/6_colors.png)<br>**6. Colours and other properties** · [6_colors.sc](examples/ui/6_colors.sc) |
| ![7. A calculator](docs/ui/7_calculator.png)<br>**7. A calculator** · [calculator.sc](examples/calculator.sc) | ![8. A paint application](docs/ui/8_paint_drawing.png)<br>**8. A paint application** · [paint.sc](examples/paint.sc) |
| ![Its File menu](docs/ui/8_paint_menu.png)<br>**Its File menu** | ![Its list of shapes](docs/ui/8_paint_list.png)<br>**Its list of shapes** |
| ![9. The console look](docs/ui/c800_7_calculator.png)<br>**9. The console look** · every example again in [examples/ui/console](examples/ui/console) | ![A panel in the console look](docs/ui/c800_9_panel.png)<br>**A panel in it** · [9_panel.sc](examples/ui/console/9_panel.sc) |
| ![A question in the console look](docs/ui/c800_2_quit_question.png)<br>**Step 2 in the console look** · [2_quit.sc](examples/ui/console/2_quit.sc) | ![The paint application in the console look](docs/ui/c800_8_paint_menu.png)<br>**Step 8 in the console look** · [8_paint.sc](examples/ui/console/8_paint.sc) |
| ![10. A gallery](docs/ui/10_gallery_chosen.png)<br>**10. Pictures and a list** · [10_gallery.sc](examples/ui/10_gallery.sc) | ![The compact look](docs/ui/k_8_paint_list.png)<br>**The compact look** (`uiTheme(2)`) |

| | |
|---|---|
| `uiTheme(int theme)` | the look of the next `uiBegin()`: 0 classic, 1 console (a black panel in a frame of flat coloured bars joined by rounded elbows, pill buttons, tall capitals), with its colour scheme's defaults |
| `uiBegin(char *title)` | starts an application: graphic mode, the screen cleared, a title bar (none for `""`) |
| `int uiButton(x, y, w, h, char *text)`, `uiLabel(...)`, `uiCheckbox(...)` | a widget; its number |
| `int uiSlider(x, y, w, h, int min, int max)` | a slider |
| `int uiTextBox(x, y, w, h, char *text)` | a line to type in (63 characters); `uiText(widget)` or `widget.text` is what was typed |
| `int uiDropdown(x, y, w, h, char *options)` | a list of options (`"Pen\|Line\|Box"`) to choose one from; its value is the number of the one chosen |
| `int uiMenu(char *title)`, `int uiMenuItem(int menu, char *text)` | a menu in the bar under the title, and a line of it (a widget: `uiOnPress()`, `uiKey()`, properties) |
| `int uiCanvas(x, y, w, h)` | a picture to draw in: `uiPen(colour, size)`, `uiDraw(canvas, shape, x0, y0, x1, y1)` (1 line, 2 rectangle, 3 ellipse, 4 and 5 filled), `uiPreview(...)`, `uiCanvasClear(canvas, colour)`; in its function `uiPointerX()`, `uiPointerY()`, `uiPointerDown()` |
| `int uiCanvasSave(int canvas, char *name)`, `int uiCanvasLoad(...)` | the picture in a file next to the script (`name.lsp`) and back; 0, or -1 |
| `char *uiInput(char *title, char *label, char *initial)` | a window with a line to type in, OK and Cancel |
| `int uiMessage(char *title, char *text, char *buttons)` | a window over the application with up to three buttons (`"Yes\|No"`); waits and returns the one pressed, from 0 |
| `uiOnPress(int widget, f)` | `f`, a function of the script, `void f(int widget)`, by name: called when the button is pressed, the checkbox toggled, the slider moved |
| `uiKey(int widget, int key)` | a key that presses it |
| `uiSetText(int widget, char *text)`, `uiSetNumber(int widget, int n)` | its text |
| `uiSetFloat(int widget, float value, int decimals)` | a number with decimals as its text (`decimals` < 0: at most that many, end zeros dropped) |
| `int uiValue(int widget)`, `uiSetValue(int widget, int value)` | a checkbox's (0 or 1) or a slider's value |
| `uiRun()`, `uiQuit()` | draws, waits and calls the functions until `uiQuit()` |
| `int uiUpdate()` | one round, for a script with a loop of its own: the widget pressed, or -1 |
| `int uiTop()`, `int uiWidth()`, `int uiHeight()` | the room for the widgets: its first row (under the title bar, or the console's top bar), how far it goes right and down. A widget's `x` counts from its left |
| `int uiSideButton(char *text)` | a button in the console's side bar (up to 4; a row at the bottom in the classic look); create them first |
| `int uiColor(int role)`, `uiSetColor(int role, int colour)` | a colour of the look's scheme (0 background, 1 text, 2 button, 3 accent, 4 second, 5 third, 6 alert, 7 quiet, 8 highlight); `uiSetColor()` changes one for the whole application |

- A button is pressed by a touch released on it, by its key, or from the keyboard: the arrows or Tab move a dotted frame from widget to widget, Enter or the space bar presses the one it is on; left and right move a slider. A text box takes what is typed once it is touched or the frame is on it; Enter calls its function.
- Only what changed is redrawn. At most 48 widgets. Ctrl+C stops `uiRun()`.
- **A chirp when a widget is pressed**, in the console look: two short rising notes through SolarOS's tone queue (dropped while the music or a sound file has the audio output). The frame's top left block is its switch: it says SOUND ON or SOUND OFF, and a touch on it turns the chirp off and on. From a script, `uiChime(0)` turns it off, `uiChime(1)` gives it to the classic look too, `uiChime(-1)` is the default.
- **Properties**, as in Visual Basic, on the `int` that holds a widget: `plus.text = "Add";`, `plus.textColor = 0xFFFFFF;`, `plus.backColor = 0x2E7D32;`, `plus.borderColor`, `quit.enabled = 0;` (greyed), `hint.visible = 0;`, `box.value`, and `x`, `y`, `width`, `height`, and `align` (where its text sits: 1 left, 2 centre, 3 right; a console button's label at its bottom right). Colours are 0xRRGGBB. On an array element too: `keys[i].backColor = c;`.

The console look's texts are in Antonio (SIL Open Font License; its licence is in the compiler's `src/script_ui_font_console.h`).

**Pictures.** `uiImage()` shows a BMP file by itself, and any other picture (a JPEG, a PNG, a GIF, a WebP) through SolarOS's `image` service, brought down to the widget's size. [photos.sc](examples/ui/photos.sc) shows four photographs of real places (in the public domain: [CREDITS.txt](examples/ui/CREDITS.txt)) chosen from a list, at a size chosen in a dropdown list; [console/photos.sc](examples/ui/console/photos.sc) is the same in the console look, with the files of the folder above (`"../fuji.jpg"`); [picture.sc](examples/ui/picture.sc) shows one picture at three sizes.

![Three photographs in uiImage() widgets, on SolarOS 4.19.8](docs/ui/solaros_pictures.png)

(SolarOS 4.19.8 on a MaTouch 5": three `uiImage()` widgets of 400 x 266, 240 x 160 and 120 x 180.)

**The settings.** [settings.sc](examples/ui/settings.sc) is SolarOS's settings as an application, in the console look: the screen (brightness, the keyboard's light, the terminal's colours, the sleep, the power profile), sound and the clock (volume, mute, the output, the time zone, the clock set from the network), Wi-Fi (on or off, now and at the start, the networks around in a window, Connect, Disconnect, Forget) and the Bluetooth keyboard (at the start, its layout, key repeat, pairing). Every control is one of SolarOS's own services: see [The board's settings](#the-boards-settings). Its layout comes from the screen's size.

| | |
|---|---|
| ![The settings: the screen](docs/ui/c800_settings_screen.png) | ![The settings: the networks found](docs/ui/c800_settings_networks.png) |
| ![The settings: sound and the clock](docs/ui/c800_settings_sound.png) | ![The settings: the keyboard](docs/ui/c800_settings_keyboard.png) |

(These four pictures show the application's pages with sample values, drawn by the same toolkit on an 800 x 480 screen; they are not readings of a board. On a board without a speaker or a keyboard light, those controls are greyed.)

[examples/ui/console](examples/ui/console): every example below in the console look, and `9_panel.sc`, a home-control panel whose night mode changes the scheme's accent. [examples/ui](examples/ui): `1_hello.sc` (a button and a message), `2_quit.sc` (a question, a key), `3_textbox.sc`, `4_counter.sc`, `5_options.sc` (a checkbox and a slider), `6_colors.sc` (the properties). [paint.sc](examples/paint.sc): a paint application with File and Help menus, dropdown lists for the shape, the brush's size and the colour, and drawings saved and opened. [calculator.sc](examples/calculator.sc): a calculator of 22 buttons placed from the screen's size, with decimals, the square root, %, sine and cosine, one function for its keys, coloured through their properties.

### Sound files

On SolarOS's audio file player (the `media.audio` service).

| | |
|---|---|
| `int playSound(char *file, int volume)` | starts a WAV or MP3 file (MP3 when the firmware has the codecs) in the background. A bare name is next to the script, as with `loadFile()`. Volume 0 to 100, or -1 for the board's own volume. Returns 0 on start, -1 if the file is missing or unplayable or the output is busy |
| `int soundVolume(int volume)` | changes the volume of the file playing, at once (0 to 100), on the output device it opened; when the script ends that device goes back to the board's own volume. Returns 0, or -1 when no file plays or the firmware cannot change it |
| `stopSound()`, `int soundPlaying()` | stops it; 1 while it plays |

- One file at a time: `playSound()` stops the one playing. It plays on a worker of the thread service, pinned to core 0, pauses while another app is in front, and stops when the script ends. `playSound()` waits up to 2 s for the first successful write to the audio output. `playSound()` and `stopSound()` can be called from the script's tasks: they are serialized.
- The board has one audio output: while the synthesizer plays (`playMusic()`, a held `noteOn()`), a file cannot, and `playSound()` returns -1. Stop the music first. A short tone of the tone queue (an application's press chirp) is waited for: `playSound()` starts the file once it is over.

[sounds.sc](examples/sounds.sc) plays [chime.wav](examples/chime.wav) at a tap or `s` while a ball bounces; `m` starts and stops the music.

[examples/player](examples/player): a WAV player with a playlist (`uiList()`), a cover for each track (`uiImage()`, BMP files), Back, Play, Stop and Next, and a volume slider that changes the track playing (`soundVolume()`); the tracks follow one another. In the three looks: [player.sc](examples/player/player.sc) (console), [player_classic.sc](examples/player/player_classic.sc) and [player_compact.sc](examples/player/player_compact.sc) (laid out from `uiRowHeight()`). The music is CC0 ([CREDITS.txt](examples/player/CREDITS.txt)). Copy the folder to the board and run `livescript run player/player.sc`.

| | | |
|---|---|---|
| ![The player, console look](docs/ui/c_player.png) | ![The player, classic look](docs/ui/player.png) | ![The player, compact look](docs/ui/k_player.png) |

### The board's settings

What a settings application shows and changes, on SolarOS's own services (`parameters`, `backlight`, `display`, `media.audio.routes`, `power`, `battery`, `wifi`, `clock`, `ble.keyboard`, `board`). A change goes through SolarOS, which keeps it as its commands do (`setterm`, `volume`, `wifi`, `power`): the script stores nothing. On a firmware or a board without one of them, the functions that read give -1 (or `""`), and those that change do nothing and give -1; the others give 0 when SolarOS took the change.

| | |
|---|---|
| `int brightness()`, `setBrightness(int percent)` | the screen's brightness, 0 to 100 (SolarOS's `display.display0.brightness` parameter); -1 on a board that cannot dim its screen |
| `int backlight()`, `int backlightFollows()`, `setBacklight(int percent)` | the keyboard's light, on the boards that have one; `setBacklight(-1)`: it follows the screen's brightness |
| `int termColor(int role)`, `setTermColor(int role, int rgb)` | the terminal's colours, 0xRRGGBB: role 0 the text, 1 the background |
| `int volume()`, `setVolume(int percent)`, `int muteVolume()`, `beep()` | the shared volume, 0 to 100; `muteVolume()` turns the sound off, or back to the level it had, and returns the level now; `beep()` plays two short notes at that volume |
| `int audioOutputs()`, `char *audioOutputName(int i)`, `int audioOutput()`, `setAudioOutput(int i)` | the outputs (the speaker, a Bluetooth one...), the one chosen, -1 when SolarOS chooses by itself; `setAudioOutput(-1)` gives the choice back to it |
| `int powerProfile()`, `setPowerProfile(int n)` | 0 performance, 1 balanced, 2 battery, 3 low power |
| `int idleSleep()`, `setIdleSleep(int seconds)` | how long without a key before the board sleeps; 0: never |
| `int batteryPercent()`, `int batteryCharging()` | the battery, on a board with a gauge |
| `int wifiOn()`, `setWifi(int on)`, `int wifiAtStart()`, `setWifiAtStart(int on)` | the radio, now and at the board's start |
| `int wifiState()`, `char *wifiName()`, `int wifiSignal()`, `char *wifiAddress()` | 2 connected (it has an address), 1 joining, 0 no network; the network's name, its signal in dBm, the board's address |
| `int wifiScan()`, `char *wifiFound(int i)`, `int wifiFoundSignal(int i)`, `int wifiFoundLocked(int i)`, `int wifiFoundSaved(int i)` | the networks around, the strongest first, a name once (a few seconds; at most 24): how many, then each one's name, signal, whether it asks for a password, and whether it is the one SolarOS joins by itself |
| `int wifiConnect(char *name, char *password)`, `wifiDisconnect()`, `wifiForget()` | joins and waits up to 15 s for an address: 0 connected, -1 not (SolarOS goes on trying). SolarOS keeps the network and its password. With `""` as the password: an open network, or the one SolarOS joins by itself, with the password it has (another network SolarOS knows is refused rather than have its password replaced by none). `wifiForget()` forgets the network kept |
| `char *timeNow()`, `char *timeZone()`, `int setTimeZone(char *zone)`, `int setTimeServer(char *server)` | the local time (`2026-12-24 18:05:09`); the zone as SolarOS keeps it: `UTC`, `UTC+1`, `Europe/Berlin` (the only city SolarOS 4.19.8 knows by name) or a POSIX rule such as `GMT0BST,M3.5.0/1,M10.5.0`; `setTimeZone()` gives -1 for anything else; `setTimeServer()` sets the clock from that server now (up to 10 s), `""`: SolarOS's own |
| `int bleState()`, `char *bleKeyboard()` | the Bluetooth keyboard: 0 off since the start, 1 on, 2 pairing, 3 connected; and SolarOS's own words for it |
| `int bleAtStart()`, `setBleAtStart(int n)`, `blePair()`, `bleForget()` | at the board's start: 0 as the board is made, 1 on, 2 off (it applies at the next start); pairing; the keyboard paired forgotten |
| `int keyboardLayout()`, `setKeyboardLayout(int n)`, `char *keyboardLayoutName(int n)` | the layout's number; its name (`us`, `de`, `fr`...), `""` after the last one: the list is SolarOS's |
| `int keyRate()`, `int keyDelay()`, `setKeyRepeat(int rate, int delay)` | a key held repeats `rate` times a second (0: it does not) after `delay` ms |
| `char *boardName()`, `char *osVersion()` | the board, and the firmware's version |

A function that gives a text gives it until the next one is called: copy it to keep it.

See the [language reference](https://github.com/hpwit/new-parser#readme) and
[shader guide](https://github.com/hpwit/new-parser/blob/main/docs/shaders.md)
for ESPLiveScript 2 syntax and shader intrinsics.

## Layout

| | |
|---|---|
| `compiler/` | the compiler, a pinned git submodule of [hpwit/new-parser](https://github.com/hpwit/new-parser) |
| `patches/compiler/` | SolarOS changes applied to a staged copy of the compiler source during the build (none at the moment: the compiler has them) |
| `adapter/` | the SolarOS side: `main.cpp` (the command), `platform.cpp` (heap, stdio, C++ lifetimes on the services), `images.cpp` (pictures on the `image` service), `settings.cpp` (the board's settings), `sound.cpp`, `clips.cpp`, `ports.cpp`, `sscanf.cpp`, `idf/` (the ESP-IDF names the compiler uses) |
| `tools/check.sh`, `tools/hostcheck/` | every example compiled on this computer with the names the adapter gives the scripts, as `livescript check` does on the board |
| `module.toml` | the package manifest |
| `build.py`, `CMakeLists.txt` | the build, after SolarOS's Lua module |

## Building

With Espressif's `xtensa-esp32s3-elf-gcc` and a SolarOS checkout:

```sh
git clone --recurse-submodules https://github.com/nilseuropa/solaros-livescript
cd solaros-livescript
python3 build.py --firmware ../solar_os --cc /path/to/xtensa-esp32s3-elf-gcc
```

The build also supports CMake.

```sh
cmake -S . -B /tmp/livescript -DSOLAROS_FIRMWARE_PROJECT_DIR=../solar_os
cmake --build /tmp/livescript --target elf
```

The build checks `build/livescript.app.elf` with SolarOS's own validator
(`modules/espdl/verify.py`, `scripts/native_component_check.c`): it imports
only `solar_os_native_host_v1`. The [host ABI notes](docs/host-hooks.md) describe the services the adapter
uses.

To follow the compiler: `git submodule update --remote compiler`.

`tools/check.sh` builds `tools/hostcheck/lscheck` (the compiler, for this computer, with the adapter's names) and compiles every script of `examples/` with it: a script that no longer compiles, or uses a name the adapter does not give, is found without a board.
