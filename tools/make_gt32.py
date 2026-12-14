#!/usr/bin/env python3
"""Writes examples/gt32.sc and examples/gt32.wad: GT 32 for livescript.

The game is the compiler's examples/matouch/CitySandbox (tools/city.sc and
data/city.wad, in the compiler submodule), as solarOSmatouch's
tools/make_solaros.py makes gt32.sc for asm. Only its bindings change:
CitySandbox.ino gives the script fb[] with frameOffset(), present(),
keyDown(), wadLoad() and setWindow(). The LiveScript bindings fit the game's
400x240 drawing area to the current display and read controls and assets
through keyHeld() and loadFile().

  tools/make_gt32.py
"""
import os, re, shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAME = os.path.join(ROOT, "compiler", "examples", "matouch", "CitySandbox")
src = open(os.path.join(GAME, "tools", "city.sc")).read()

BINDINGS = '''// ===== BINDINGS: livescript =====
// Generated from the compiler's examples/matouch/CitySandbox/tools/city.sc by
// tools/make_gt32.py: the same game, with livescript's display,
// updateDisplay(), setPixelSize(), keyHeld() and loadFile() (gt32.wad, next
// to the script) in place of CitySandbox.ino's functions.
//
//   livescript run gt32.sc          (from a display shell, with a keyboard)
//
// Q or Left, D or Right, Z or Up, S or Down to drive and walk, Enter or E,
// Space to brake, V the view, W wanted, T the time of day, Escape back.
// On a touch screen, one finger (the zones scale with the screen; here in
// 800 x 480):
//   +-------+---------------------------+-------+
//   | Esc   |            up             | view  |   corners 120 x 100
//   +-------+                           +-------+
//   | left  |---------------------------| right |   the upper half of a
//   | + up  |   brake     |    enter    | + up  |   side band also goes
//   |-------|---------------------------|-------|   (steer while driving)
//   | left  |           down            | right |
//   +-------+                           +-------+
//   | time  |                           |wanted |
//   +-------+---------------------------+-------+
//    0..199           200..599           600..799
// Ctrl+C ends it. The game centers its 400x240 canvas and scales down to
// fit a smaller display. Full-screen mode doubles pixels where supported.
'''

HELPERS = '''// ===== livescript versions of CitySandbox.ino's functions =====
uint16_t *scene;
uint32_t smallCanvas = 0;
int sceneStride;
int viewWidth;
int viewHeight;
int frameOrigin = 0;
int fullPixelSize = 1;

int frameOffset() {
  if (smallCanvas != 0) return 0;
  return frameOrigin;
}

void present() {
  if (smallCanvas != 0) {
    for (int y = 0; y < viewHeight; y++) {
      int src = (y * SCR_H / viewHeight) * SCR_W;
      int dst = frameOrigin + y * stride;
      for (int x = 0; x < viewWidth; x++)
        display[dst + x] = scene[src + x * SCR_W / viewWidth];
    }
  }
  updateDisplay();
  if (smallCanvas == 0) scene = display;
}

// Use 2x pixels in full-screen mode when the native panel can fit them.
void setWindow(int on) {
  if (on == 1) {
    setPixelSize(1);
  } else {
    setPixelSize(fullPixelSize);
  }
  scene = display;
  sceneStride = stride;
  viewWidth = SCR_W;
  viewHeight = SCR_H;
  if (smallCanvas != 0) {
    scene = smallCanvas;
    sceneStride = SCR_W;
    viewWidth = width;
    viewHeight = width * SCR_H / SCR_W;
    if (viewHeight > height) {
      viewHeight = height;
      viewWidth = height * SCR_W / SCR_H;
    }
    if (viewWidth < 1) viewWidth = 1;
    if (viewHeight < 1) viewHeight = 1;
  }
  frameOrigin = ((height - viewHeight) / 2) * stride + (width - viewWidth) / 2;
  swapColorBytes(1);
  clear();
}

// KEY_LEFT 1, KEY_RIGHT 2, KEY_UP 3, KEY_DOWN 4, KEY_QUIT 5, KEY_ENTER 6,
// KEY_VIEW 7, KEY_BRAKE 8, KEY_WANTED 9, KEY_TIME 10: the letters of the
// MaTouch sketch, and the arrows (livescript's 128..131)
// the touch screen as those keys (the drawing above), one finger
int touchKey(int key) {
  if (touched() == 0) return 0;
  // in an 800 x 480 frame, whatever the screen's size
  int x = touchX() * 800 / touchWidth();
  int y = touchY() * 480 / touchHeight();
  int corner = 0;
  if (y < 100) {
    if (x < 120) corner = 5;
    if (x >= 680) corner = 7;
  }
  if (y >= 380) {
    if (x < 120) corner = 10;
    if (x >= 680) corner = 9;
  }
  if (corner != 0) {
    if (corner == key) return 1;
    return 0;
  }
  if (x < 200) {
    if (key == 1) return 1;
    if (key == 3) {
      if (y < 240) return 1;
    }
    return 0;
  }
  if (x >= 600) {
    if (key == 2) return 1;
    if (key == 3) {
      if (y < 240) return 1;
    }
    return 0;
  }
  if (y < 160) {
    if (key == 3) return 1;
    return 0;
  }
  if (y >= 320) {
    if (key == 4) return 1;
    return 0;
  }
  if (x < 400) {
    if (key == 8) return 1;
    return 0;
  }
  if (key == 6) return 1;
  return 0;
}

int keyDown(int key) {
  if (touchKey(key) == 1) return 1;
  if (key == 1) return keyHeld(113) | keyHeld(81) | keyHeld(130);
  if (key == 2) return keyHeld(100) | keyHeld(68) | keyHeld(131);
  if (key == 3) return keyHeld(122) | keyHeld(90) | keyHeld(128);
  if (key == 4) return keyHeld(115) | keyHeld(83) | keyHeld(129);
  if (key == 5) return keyHeld(27);
  if (key == 6) return keyHeld(10) | keyHeld(13) | keyHeld(101) | keyHeld(69);
  if (key == 7) return keyHeld(118) | keyHeld(86);
  if (key == 8) return keyHeld(32);
  if (key == 9) return keyHeld(119) | keyHeld(87);
  if (key == 10) return keyHeld(116) | keyHeld(84);
  return 0;
}

// gt32.wad, next to the script, into dst
int wadLoad(uint8_t *dst, int maxlen) {
  return loadFile("gt32.wad", dst, maxlen);
}

'''


def sub1(pattern, repl, s, flags=0):
    out, n = re.subn(pattern, repl, s, count=1, flags=flags)
    assert n == 1, pattern
    return out


out = src
# the sketch's declarations go, livescript binds its own names
out = sub1(r"// ===== BINDINGS[^\n]*\n(?:external [^\n]*\n)+", BINDINGS, out)
# Draw into the logical scene using the stride of its backing buffer.
out, n = re.subn(r"(?<![.\w])fb\[", "scene[", out)
assert n > 3, n
# Use the host frame stride instead of the MaTouch panel pitch.
out = sub1(r"// the panel's rows are[^\n]*\n#define FB_W 800\n", "", out)
out = re.sub(r"\bFB_W\b", "sceneStride", out)
# the game's own text routine: livescript has a drawText()
out, n = re.subn(r"(?<![.\w])drawText\(", "gtText(", out)
assert n > 3, n
out = sub1(r"(?=// Loads palette)", HELPERS, out)
# say why when the WAD is missing, then take the screen
out = sub1(r"  if \(loadAssets\(\) == 0\) return 1;\n",
           '  if (loadAssets() == 0) {\n'
           '    printfln("gt32: gt32.wad must be next to the script");\n'
           '    return 1;\n'
           '  }\n'
           '  swapColorBytes(1);\n'
           '  enableGraphicMode();\n'
           '  if (width < SCR_W || height < SCR_H) {\n'
           '    smallCanvas = alloc(SCR_W * SCR_H * 2);\n'
           '    if (smallCanvas == 0) {\n'
           '      printfln("gt32: no memory for the canvas");\n'
           '      return 1;\n'
           '    }\n'
           '  }\n'
           '  if (width >= 2 * SCR_W && height >= 2 * SCR_H) fullPixelSize = 2;\n'
           '  setWindow(0);\n', out)
assert "external" not in re.sub(r"//[^\n]*", "", out)

examples = os.path.join(ROOT, "examples")
open(os.path.join(examples, "gt32.sc"), "w").write(out)
shutil.copyfile(os.path.join(GAME, "data", "city.wad"), os.path.join(examples, "gt32.wad"))
print("wrote examples/gt32.sc (%d bytes) and examples/gt32.wad" % len(out))
