#!/usr/bin/env python3
"""Writes examples/gt32.sc and examples/gt32.wad: GT 32 for livescript.

The game is the compiler's examples/matouch/CitySandbox (tools/city.sc and
data/city.wad, in the compiler submodule), as solarOSmatouch's
tools/make_solaros.py makes gt32.sc for asm. Only its bindings change:
CitySandbox.ino gives the script fb[] with frameOffset(), present(),
keyDown(), wadLoad() and setWindow(); livescript has display (the panel's
back buffer, rows `stride` apart), updateDisplay(), setPixelSize(),
keyHeld(), loadFile() and swapColorBytes() (the game's colours are RGB565
with the two bytes swapped, as the panel's sketches keep them).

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
// Ctrl+C ends it. 400x240, each pixel 2x2 on a panel with its own frame
// buffers (the MaTouch's 800x480), or once in the middle (the title's
// window choice).
'''

HELPERS = '''// ===== livescript versions of CitySandbox.ino's functions =====
// where pixel (0, 0) of this frame goes in display: 0 at 2x2 (400x240 is the
// whole picture), the middle of the screen at 1x1
int frameOrigin = 0;
int frameOffset() {
  return frameOrigin;
}

// the frame is already in the back buffer: show it, the other one is next
void present() {
  updateDisplay();
}

// full screen (each pixel 2x2) or a window in the middle (each pixel once,
// black around it); both clear the two frame buffers
void setWindow(int on) {
  if (on == 1) {
    setPixelSize(1);
    frameOrigin = ((height - 240) / 2) * stride + (width - 400) / 2;
  } else {
    setPixelSize(2);
    frameOrigin = 0;
  }
  swapColorBytes(1);
}

// KEY_LEFT 1, KEY_RIGHT 2, KEY_UP 3, KEY_DOWN 4, KEY_QUIT 5, KEY_ENTER 6,
// KEY_VIEW 7, KEY_BRAKE 8, KEY_WANTED 9, KEY_TIME 10: the letters of the
// MaTouch sketch, and the arrows (livescript's 128..131)
int keyDown(int key) {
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
# drawn straight into livescript's back buffer (read again at every swap)
out, n = re.subn(r"(?<![.\w])fb\[", "display[", out)
assert n > 3, n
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
           '  enableGraphicMode();\n'
           '  setPixelSize(2);\n'
           '  if (width < 400 || height < 240) {\n'
           '    printfln("gt32 needs a screen of 400 x 240 at least");\n'
           '    return 1;\n'
           '  }\n'
           '  swapColorBytes(1);\n', out)
assert "external" not in re.sub(r"//[^\n]*", "", out)

examples = os.path.join(ROOT, "examples")
open(os.path.join(examples, "gt32.sc"), "w").write(out)
shutil.copyfile(os.path.join(GAME, "data", "city.wad"), os.path.join(examples, "gt32.wad"))
print("wrote examples/gt32.sc (%d bytes) and examples/gt32.wad" % len(out))
