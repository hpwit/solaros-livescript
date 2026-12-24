// settings.sc: SolarOS's settings, as an application in the console look.
//
//   1 Screen     brightness, the keyboard's light, the terminal's colours,
//                the sleep when nothing is typed, the power profile
//   2 Sound      volume, mute, the output; the clock: its zone, set from
//                the network
//   3 Wi-Fi      on or off, now and at the start; Scan lists the networks
//                around in a window: choose one, Connect
//   4 Keyboard   the Bluetooth keyboard: at the start, its layout, how fast
//                a key held repeats, pairing
//
// Keys: 1 2 3 4 choose a page, s scans, q closes.
//
// Every control is one of SolarOS's own, and what is changed is kept by
// SolarOS as its commands keep it (setterm brightness, backlight,
// foreground, timezone, keyboard, keyrate, ble; volume; wifi; power): the
// script stores nothing. A control this board has not (a screen that
// cannot be dimmed, no keyboard light, no battery) is greyed.
//
// Nothing here is a fixed size: the rows and the columns come from
// uiWidth(), uiHeight() and uiRowHeight(), for a screen of 320 x 240 as
// for one of 800 x 480.

#define MOST 48

// the colour scheme's roles, for uiColor()
#define ACCENT 3
#define SECOND 4
#define THIRD 5
#define QUIET 7

int widgets[MOST];
int pageOf[MOST];
int count = 0;
int page = 0;
int running = 1;

int status;          // the line at the bottom

// page 0: the screen
int brightBar;
int lightBar;
int lightBox;
int colorList;
int sleepList;
int powerList;
int boardShown;
int colorFirst = 0;      // 1: the list's first line is "As set"
int sleepFirst = 0;
int inks[4];             // the terminal's colours: text, background
int papers[4];
int sleepSeconds[5];

// page 1: sound and the clock
int volumeBar;
int muteButton;
int testButton;
int outputList;
char outputs[96];
int clockShown;
int zoneList;
char zones[96];
int zoneFirst = 0;
// SolarOS takes UTC, UTC+2, Europe/Berlin or a POSIX rule: each name here
// with what is given to it
char *zoneNames = "UTC|Paris, Berlin|London|New York|Tokyo|Other...";
char *zoneRules = "UTC|Europe/Berlin|GMT0BST,M3.5.0/1,M10.5.0|EST5EDT,M3.2.0,M11.1.0|JST-9";
#define ZONES 5          // (the one after them: Other...)

// page 2: Wi-Fi
int netShown;
int wifiBox;
int wifiStartBox;
int foundTitle;
int foundList;
int foundConnect;
int foundCancel;
int foundCount = 0;
int foundShown = 0;

// page 3: the Bluetooth keyboard
int keyboardShown;
int bleList;
int layoutList;
char layouts[96];
int repeatList;
int rates[4];
int delays[4];

char line[96];
char part[64];
int narrow = 0;          // a screen under 560 wide: short texts

// ---- texts ----

// src at line[at]: the place after it
int put(int at, char *src)
{
   int i = 0;
   while (src[i] != 0 && at < 94)
   {
      line[at] = src[i];
      at++;
      i++;
   }
   line[at] = 0;
   return at;
}

int putNumber(int at, int n)
{
   char digits[12];
   int k = 0;
   int negative = 0;
   if (n < 0)
   {
      negative = 1;
      n = -n;
   }
   if (n == 0)
   {
      digits[0] = '0';
      k = 1;
   }
   while (n > 0 && k < 11)
   {
      digits[k] = '0' + n % 10;
      n = n / 10;
      k++;
   }
   if (negative == 1 && at < 94)
   {
      line[at] = '-';
      at++;
   }
   while (k > 0 && at < 94)
   {
      k--;
      line[at] = digits[k];
      at++;
   }
   line[at] = 0;
   return at;
}

// spaces up to column `to`
int padTo(int at, int to)
{
   while (at < to && at < 94)
   {
      line[at] = ' ';
      at++;
   }
   line[at] = 0;
   return at;
}

// part k of a list "A|B|C" into part[]
void pick(char *all, int k)
{
   int i = 0;
   int n = 0;
   while (all[i] != 0 && k > 0)
   {
      if (all[i] == '|')
         k--;
      i++;
   }
   while (all[i] != 0 && all[i] != '|' && n < 63)
   {
      part[n] = all[i];
      n++;
      i++;
   }
   part[n] = 0;
}

int same(char *a, char *b)
{
   int i = 0;
   while (a[i] != 0 && a[i] == b[i])
      i++;
   if (a[i] == b[i])
      return 1;
   return 0;
}

// line[] into a text kept (a list's options)
void keep(char *to)
{
   int i = 0;
   while (line[i] != 0 && i < 95)
   {
      to[i] = line[i];
      i++;
   }
   to[i] = 0;
}

void say(char *text)
{
   status.text = text;
}

// "BRIGHTNESS 60" in the line at the bottom
void sayValue(char *what, int value)
{
   int at = put(0, what);
   at = put(at, " ");
   putNumber(at, value);
   say(line);
}

// what a change gave: said when SolarOS refused it
void done(int result, char *text)
{
   if (result == 0)
      say(text);
   else
      say("SOLAROS DID NOT TAKE IT");
}

// a text for the wide screen, or a shorter one for the narrow
char *wide(char *text, char *small)
{
   if (narrow == 1)
      return small;
   return text;
}

// ---- pages ----

// a widget of page p
int on(int p, int w)
{
   if (count < MOST)
   {
      widgets[count] = w;
      pageOf[count] = p;
      count++;
   }
   return w;
}

// a caption at the left of a row (in a row higher than 32 dots, its box is
// 32 high: a console label takes the largest text that fits its box)
int caption(int p, int y, int w, int r, char *text)
{
   if (r > 32)
      return on(p, uiLabel(0, y + (r - 32) / 2, w, 32, text));
   return on(p, uiLabel(0, y, w, r, text));
}

void showFound(int shown)
{
   foundShown = shown;
   foundTitle.visible = shown;
   foundList.visible = shown;
   foundConnect.visible = shown;
   foundCancel.visible = shown;
}

void showPage(int p)
{
   page = p;
   showFound(0);
   for (int i = 0; i < count; i++)
   {
      int w = widgets[i];
      if (pageOf[i] == p)
         w.visible = 1;
      else
         w.visible = 0;
   }
}

// what changes by itself: the battery, the clock, the network, the keyboard
void refresh()
{
   int at;
   if (page == 0)
   {
      at = put(0, boardName());
      at = put(at, "   SolarOS ");
      at = put(at, osVersion());
      int percent = batteryPercent();
      if (percent >= 0)
      {
         at = put(at, wide("   battery ", "  "));
         at = putNumber(at, percent);
         at = put(at, "%");
         if (batteryCharging() == 1)
            at = put(at, wide(" charging", "+"));
      }
      boardShown.text = line;
   }
   if (page == 1)
      clockShown.text = timeNow();
   if (page == 2 && foundShown == 0)
   {
      int state = wifiState();
      if (state == 2)
      {
         at = put(0, wifiName());
         at = put(at, "   ");
         at = putNumber(at, wifiSignal());
         at = put(at, " dBm   ");
         at = put(at, wifiAddress());
      }
      else if (state == 1)
      {
         at = put(0, "Joining ");
         at = put(at, wifiName());
         at = put(at, "...");
      }
      else if (state < 0)
         at = put(0, "No Wi-Fi on this board");
      else if (wifiOn() == 1)
         at = put(0, "No network: Scan to choose one");
      else
         at = put(0, "Wi-Fi is off");
      netShown.text = line;
   }
   if (page == 3)
   {
      int state = bleState();
      if (state < 0)
         at = put(0, "No Bluetooth keyboard on this board");
      else if (state == 0)
         at = put(0, wide("Bluetooth is off: On at the start, then restart", "Bluetooth is off"));
      else if (state == 2)
         at = put(0, "Pairing: put the keyboard in its pairing mode");
      else
      {
         at = put(0, "Keyboard: ");
         at = put(at, bleKeyboard());
      }
      keyboardShown.text = line;
   }
}

void onScreen(int id) { showPage(0); refresh(); say("THE SCREEN AND POWER"); }
void onSound(int id) { showPage(1); refresh(); say("SOUND AND THE CLOCK"); }
void onNetwork(int id) { showPage(2); refresh(); say("WI-FI"); }
void onKeyboard(int id) { showPage(3); refresh(); say("THE BLUETOOTH KEYBOARD"); }
void onClose(int id) { running = 0; }

// ---- page 0: the screen ----

void onBright(int id)
{
   setBrightness(brightBar.value);
   sayValue("BRIGHTNESS", brightBar.value);
}

void onLight(int id)
{
   setBacklight(lightBar.value);
   lightBox.value = 0;
   sayValue("KEYBOARD LIGHT", lightBar.value);
}

void onLightFollow(int id)
{
   if (lightBox.value == 1)
   {
      done(setBacklight(-1), "THE KEYBOARD'S LIGHT FOLLOWS THE SCREEN");
      lightBar.value = backlight();
   }
   else
      done(setBacklight(lightBar.value), "THE KEYBOARD'S LIGHT ON ITS OWN");
}

void onColors(int id)
{
   int k = colorList.value - colorFirst;
   if (k < 0)
      return;
   int result = setTermColor(0, inks[k]);
   if (setTermColor(1, papers[k]) != 0)
      result = -1;
   done(result, "THE TERMINAL'S COLOURS CHANGED");
}

void onSleep(int id)
{
   int k = sleepList.value - sleepFirst;
   if (k < 0)
      return;
   done(setIdleSleep(sleepSeconds[k]), "SLEEP CHANGED");
}

void onPower(int id)
{
   done(setPowerProfile(powerList.value), "POWER PROFILE CHANGED");
}

// ---- page 1: sound and the clock ----

void onVolume(int id)
{
   setVolume(volumeBar.value);
   sayValue("VOLUME", volumeBar.value);
}

void onMute(int id)
{
   int v = muteVolume();
   if (v < 0)
   {
      say("NO SOUND ON THIS BOARD");
      return;
   }
   volumeBar.value = v;
   if (v == 0)
      say("MUTED");
   else
      sayValue("VOLUME", v);
}

void onTest(int id)
{
   beep();
   say("BEEP");
}

void onOutput(int id)
{
   // (the first line: SolarOS chooses)
   done(setAudioOutput(outputList.value - 1), "OUTPUT CHANGED");
}

// the zones' list: the zone set now first when it is not one of the names
void listZones()
{
   pick(timeZone(), 0);
   char now[64];
   int i = 0;
   while (part[i] != 0)
   {
      now[i] = part[i];
      i++;
   }
   now[i] = 0;
   int known = -1;
   for (int k = 0; k < ZONES; k++)
   {
      pick(zoneRules, k);
      if (same(part, now) == 1)
         known = k;
   }
   int at = 0;
   zoneFirst = 0;
   if (known < 0 && now[0] != 0)
   {
      // (its name cut so that the whole list fits a widget's text)
      now[12] = 0;
      at = put(0, now);
      at = put(at, "|");
      zoneFirst = 1;
   }
   put(at, zoneNames);
   keep(zones);
   zoneList.text = zones;
   if (known >= 0)
      zoneList.value = known;
   else
      zoneList.value = 0;
}

void onZone(int id)
{
   int k = zoneList.value - zoneFirst;
   if (k < 0)
      return;
   if (k < ZONES)
   {
      pick(zoneRules, k);
      done(setTimeZone(part), "TIME ZONE CHANGED");
   }
   else
   {
      char *typed = uiInput("Time zone", "UTC+2, or a POSIX rule (CET-1CEST,M3.5.0,M10.5.0/3):", "");
      if (typed[0] != 0)
      {
         if (setTimeZone(typed) == 0)
            say("TIME ZONE CHANGED");
         else
            say("SOLAROS DOES NOT KNOW THAT ZONE");
      }
      listZones();
   }
   refresh();
}

void onSync(int id)
{
   say("ASKING THE TIME SERVER...");
   uiUpdate();
   if (setTimeServer("") == 0)
      say("THE CLOCK IS SET");
   else
      say("NO ANSWER (IS WI-FI CONNECTED?)");
   refresh();
}

// ---- page 2: Wi-Fi ----

void onWifi(int id)
{
   if (wifiBox.value == 1)
      done(setWifi(1), "WI-FI ON");
   else
      done(setWifi(0), "WI-FI OFF");
   refresh();
}

void onWifiStart(int id)
{
   if (wifiStartBox.value == 1)
      done(setWifiAtStart(1), "WI-FI ON AT THE START");
   else
      done(setWifiAtStart(0), "WI-FI OFF AT THE START");
}

void onScan(int id)
{
   int at;
   say("LOOKING FOR NETWORKS...");
   uiUpdate();
   foundCount = wifiScan();
   wifiBox.value = wifiOn();
   uiListClear(foundList);
   if (foundCount < 0)
   {
      foundCount = 0;
      say("WI-FI COULD NOT LOOK");
      return;
   }
   for (int i = 0; i < foundCount && i < 32; i++)
   {
      // (a list's line holds 39 characters: the name's first 22)
      at = put(0, wifiFound(i));
      if (at > 22)
         at = 22;
      at = padTo(at, 23);
      at = putNumber(at, wifiFoundSignal(i));
      at = put(at, " dBm ");
      if (wifiFoundSaved(i) == 1)
         at = put(at, "kept");
      else if (wifiFoundLocked(i) == 1)
         at = put(at, "locked");
      else
         at = put(at, "open");
      uiListAdd(foundList, line);
   }
   // the page's widgets away, the networks' window in their place
   for (int i = 0; i < count; i++)
   {
      int w = widgets[i];
      w.visible = 0;
   }
   if (foundCount > 0)
      foundList.value = 0;
   showFound(1);
   at = putNumber(0, foundCount);
   at = put(at, " NETWORKS FOUND");
   say(line);
}

void onFoundCancel(int id)
{
   showPage(2);
   refresh();
   say("WI-FI");
}

void onFoundConnect(int id)
{
   int i = foundList.value;
   if (i < 0 || i >= foundCount)
      return;
   char name[40];
   char *n = wifiFound(i);
   int k = 0;
   while (n[k] != 0 && k < 39)
   {
      name[k] = n[k];
      k++;
   }
   name[k] = 0;
   char *password = "";
   // (the one SolarOS joins by itself: it has its password)
   if (wifiFoundLocked(i) == 1 && wifiFoundSaved(i) == 0)
   {
      put(0, "Password for ");
      put(13, name);
      password = uiInput("Wi-Fi", line, "");
      if (password[0] == 0)
      {
         onFoundCancel(0);
         return;
      }
   }
   showPage(2);
   say("JOINING...");
   uiUpdate();
   if (wifiConnect(name, password) == 0)
      say("CONNECTED");
   else
      say("NOT CONNECTED (SOLAROS KEEPS TRYING)");
   wifiBox.value = wifiOn();
   refresh();
}

void onDisconnect(int id)
{
   done(wifiDisconnect(), "DISCONNECTED");
   refresh();
}

void onForget(int id)
{
   if (uiMessage("Wi-Fi", "Forget this network and its password?", "Forget|Keep") != 0)
      return;
   done(wifiForget(), "FORGOTTEN");
   refresh();
}

// ---- page 3: the Bluetooth keyboard ----

void onBleStart(int id)
{
   done(setBleAtStart(bleList.value), "KEPT FOR THE NEXT START");
}

void onLayout(int id)
{
   done(setKeyboardLayout(layoutList.value), "LAYOUT CHANGED");
}

void onRepeat(int id)
{
   int k = repeatList.value;
   done(setKeyRepeat(rates[k], delays[k]), "KEY REPEAT CHANGED");
}

void onPair(int id)
{
   if (blePair() == 0)
      say("LOOKING FOR A KEYBOARD");
   else
      say("BLUETOOTH IS OFF: ON AT THE START, THEN RESTART");
   refresh();
}

void onBleForget(int id)
{
   if (uiMessage("Bluetooth", "Forget the keyboard paired?", "Forget|Keep") != 0)
      return;
   done(bleForget(), "KEYBOARD FORGOTTEN");
   refresh();
}

int main()
{
   inks[0] = 0xFFFFFF;
   papers[0] = 0x000000;       // white on black
   inks[1] = 0x33FF66;
   papers[1] = 0x000000;       // green
   inks[2] = 0xFFB000;
   papers[2] = 0x000000;       // amber
   inks[3] = 0x000000;
   papers[3] = 0xFFFFFF;       // black on white
   sleepSeconds[0] = 0;
   sleepSeconds[1] = 60;
   sleepSeconds[2] = 300;
   sleepSeconds[3] = 600;
   sleepSeconds[4] = 1800;
   rates[0] = 0;               // a key held: times a second, after ms
   delays[0] = 400;
   rates[1] = 8;
   delays[1] = 500;
   rates[2] = 15;
   delays[2] = 400;
   rates[3] = 30;
   delays[3] = 250;

   uiTheme(1);
   uiBegin("Settings");
   if (uiWidth() < 560)
      narrow = 1;
   int sides[4];
   int b = uiSideButton("Screen");
   sides[0] = b;
   uiOnPress(b, onScreen);
   uiKey(b, '1');
   b = uiSideButton("Sound");
   sides[1] = b;
   uiOnPress(b, onSound);
   uiKey(b, '2');
   b = uiSideButton("Wi-Fi");
   sides[2] = b;
   uiOnPress(b, onNetwork);
   uiKey(b, '3');
   b = uiSideButton(wide("Keyboard", "Keys"));
   sides[3] = b;
   uiOnPress(b, onKeyboard);
   uiKey(b, '4');
   // (thin blocks on a narrow screen: their labels in their middle)
   if (narrow == 1)
      for (int i = 0; i < 4; i++)
      {
         int side = sides[i];
         side.align = 2;
         side.valign = 2;
      }

   // the room: six rows to a page and the line at the bottom
   int w = uiWidth();
   int h = uiHeight();
   int top = uiTop();
   int r = uiRowHeight();
   int m = 8;
   if (top + 7 * r + 6 * m > h)
   {
      m = 3;
      r = (h - top - 6 * m) / 7;
      if (r < 14)
         r = 14;
   }
   int lw = (w * 24) / 100;      // the captions' column
   if (lw > 190)
      lw = 190;
   int cx = lw;                  // the controls'
   int cw = w - cx;
   int half = (w - m) / 2;       // two buttons side by side
   int third = (w - 2 * m) / 3;  // three
   int boxW = (w * 30) / 100;    // a switch after a slider
   int y = top;
   int v;
   int at;

   // ---- 0: the screen ----
   caption(0, y, lw, r, wide("Brightness", "Bright"));
   brightBar = on(0, uiSlider(cx, y, cw, r, 1, 100));
   uiOnPress(brightBar, onBright);
   y = y + r + m;
   caption(0, y, lw, r, wide("Key light", "Keys"));
   lightBar = on(0, uiSlider(cx, y, cw - boxW - m, r, 0, 100));
   uiOnPress(lightBar, onLight);
   lightBox = on(0, uiCheckbox(w - boxW, y, boxW, r, wide("As screen", "Auto")));
   uiOnPress(lightBox, onLightFollow);
   y = y + r + m;
   caption(0, y, lw, r, wide("Terminal", "Term"));
   colorList = on(0, uiDropdown(cx, y, cw, r, ""));
   uiOnPress(colorList, onColors);
   y = y + r + m;
   caption(0, y, lw, r, wide("Sleep after", "Sleep"));
   sleepList = on(0, uiDropdown(cx, y, cw, r, ""));
   uiOnPress(sleepList, onSleep);
   y = y + r + m;
   caption(0, y, lw, r, "Power");
   powerList = on(0, uiDropdown(cx, y, cw, r, "Performance|Balanced|Battery|Low power"));
   uiOnPress(powerList, onPower);
   y = y + r + m;
   boardShown = on(0, uiLabel(0, y, w, r, ""));
   boardShown.textColor = uiColor(QUIET);

   // ---- 1: sound and the clock ----
   y = top;
   caption(1, y, lw, r, "Volume");
   volumeBar = on(1, uiSlider(cx, y, cw, r, 0, 100));
   uiOnPress(volumeBar, onVolume);
   y = y + r + m;
   muteButton = on(1, uiButton(0, y, half, r, "Mute"));
   uiOnPress(muteButton, onMute);
   testButton = on(1, uiButton(half + m, y, half, r, wide("Test sound", "Test")));
   uiOnPress(testButton, onTest);
   y = y + r + m;
   caption(1, y, lw, r, "Output");
   outputList = on(1, uiDropdown(cx, y, cw, r, "Automatic"));
   uiOnPress(outputList, onOutput);
   y = y + r + m;
   clockShown = on(1, uiLabel(0, y, w, r, ""));
   clockShown.textColor = uiColor(ACCENT);
   y = y + r + m;
   caption(1, y, lw, r, wide("Time zone", "Zone"));
   zoneList = on(1, uiDropdown(cx, y, cw, r, zoneNames));
   uiOnPress(zoneList, onZone);
   y = y + r + m;
   b = on(1, uiButton(0, y, w, r, wide("Set the clock from the network", "Set from network")));
   uiOnPress(b, onSync);

   // ---- 2: Wi-Fi ----
   y = top;
   netShown = on(2, uiLabel(0, y, w, r, ""));
   netShown.textColor = uiColor(ACCENT);
   y = y + r + m;
   wifiBox = on(2, uiCheckbox(0, y, half, r, wide("Wi-Fi on", "On")));
   uiOnPress(wifiBox, onWifi);
   wifiStartBox = on(2, uiCheckbox(half + m, y, half, r, wide("On at the start", "At start")));
   uiOnPress(wifiStartBox, onWifiStart);
   y = y + r + m;
   b = on(2, uiButton(0, y, third, r, "Scan"));
   uiOnPress(b, onScan);
   uiKey(b, 's');
   b = on(2, uiButton(third + m, y, third, r, wide("Disconnect", "Leave")));
   uiOnPress(b, onDisconnect);
   b = on(2, uiButton(2 * (third + m), y, third, r, "Forget"));
   uiOnPress(b, onForget);

   // the networks found: a window in the page's place
   int fh = h - top - r - m;
   foundTitle = uiLabel(0, top, w, r, " NETWORKS FOUND");
   foundTitle.backColor = uiColor(SECOND);
   foundTitle.textColor = 0x000000;
   foundList = uiList(0, top + r + m, w, fh - 2 * r - 2 * m);
   foundConnect = uiButton(0, top + fh - r, half, r, "Connect");
   foundCancel = uiButton(half + m, top + fh - r, half, r, "Cancel");
   uiOnPress(foundConnect, onFoundConnect);
   uiOnPress(foundCancel, onFoundCancel);
   uiOnPress(foundList, onFoundConnect);

   // ---- 3: the Bluetooth keyboard ----
   y = top;
   keyboardShown = on(3, uiLabel(0, y, w, r, ""));
   keyboardShown.textColor = uiColor(ACCENT);
   y = y + r + m;
   caption(3, y, lw, r, wide("At the start", "Start"));
   bleList = on(3, uiDropdown(cx, y, cw, r, "As the board is made|On|Off"));
   uiOnPress(bleList, onBleStart);
   y = y + r + m;
   caption(3, y, lw, r, "Layout");
   layoutList = on(3, uiDropdown(cx, y, cw, r, ""));
   uiOnPress(layoutList, onLayout);
   y = y + r + m;
   caption(3, y, lw, r, wide("Key repeat", "Repeat"));
   repeatList = on(3, uiDropdown(cx, y, cw, r, "Off|Slow|Normal|Fast"));
   uiOnPress(repeatList, onRepeat);
   y = y + r + m;
   b = on(3, uiButton(0, y, half, r, wide("Pair a keyboard", "Pair")));
   uiOnPress(b, onPair);
   b = on(3, uiButton(half + m, y, half, r, wide("Forget it", "Forget")));
   uiOnPress(b, onBleForget);

   // the line at the bottom, and Close
   int closeW = (w * 22) / 100;
   status = uiLabel(0, h - r, w - closeW - m, r, "THE SCREEN AND POWER");
   status.backColor = uiColor(THIRD);
   status.textColor = 0x000000;
   b = uiButton(w - closeW, h - r, closeW, r, "Close");
   uiOnPress(b, onClose);
   uiKey(b, 'q');

   // ---- what SolarOS has now ----
   v = brightness();
   if (v < 0)
   {
      v = 100;
      brightBar.enabled = 0;
   }
   brightBar.value = v;
   v = backlight();
   if (v < 0)
   {
      v = 0;
      lightBar.enabled = 0;
      lightBox.enabled = 0;
   }
   else if (backlightFollows() == 1)
      lightBox.value = 1;
   lightBar.value = v;

   // the terminal's colours: one of the four, or "As set" first
   int ink = termColor(0);
   int paper = termColor(1);
   int known = -1;
   for (int i = 0; i < 4; i++)
      if (inks[i] == ink && papers[i] == paper)
         known = i;
   at = 0;
   if (known < 0)
   {
      at = put(0, "As set|");
      colorFirst = 1;
   }
   put(at, wide("White on black|Green on black|Amber on black|Black on white", "White|Green|Amber|Paper"));
   char colors[96];
   keep(colors);
   colorList.text = colors;
   if (known >= 0)
      colorList.value = known;
   if (ink < 0)
      colorList.enabled = 0;

   v = idleSleep();
   known = -1;
   for (int i = 0; i < 5; i++)
      if (sleepSeconds[i] == v)
         known = i;
   at = 0;
   if (known < 0)
   {
      at = put(0, "As set|");
      sleepFirst = 1;
   }
   put(at, "Never|1 minute|5 minutes|10 minutes|30 minutes");
   char sleeps[96];
   keep(sleeps);
   sleepList.text = sleeps;
   if (known >= 0)
      sleepList.value = known;
   v = powerProfile();
   if (v < 0)
   {
      sleepList.enabled = 0;
      powerList.enabled = 0;
   }
   else
      powerList.value = v;

   v = volume();
   if (v < 0)
   {
      // (a board without a speaker)
      v = 0;
      volumeBar.enabled = 0;
      muteButton.enabled = 0;
      testButton.enabled = 0;
      outputList.enabled = 0;
   }
   volumeBar.value = v;
   // the outputs: SolarOS's choice first, then each by its name (as many as
   // a widget's text holds)
   at = put(0, "Automatic");
   int listed = 0;
   int n = audioOutputs();
   for (int i = 0; i < n; i++)
   {
      pick(audioOutputName(i), 0);
      part[20] = 0;
      if (at < 70)
      {
         at = put(at, "|");
         at = put(at, part);
         listed++;
      }
   }
   keep(outputs);
   outputList.text = outputs;
   v = audioOutput();
   if (v >= 0 && v < listed)
      outputList.value = v + 1;
   listZones();

   v = wifiOn();
   if (v < 0)
   {
      wifiBox.enabled = 0;
      wifiStartBox.enabled = 0;
   }
   else
   {
      wifiBox.value = v;
      if (wifiAtStart() == 1)
         wifiStartBox.value = 1;
   }

   if (bleState() < 0)
   {
      bleList.enabled = 0;
      layoutList.enabled = 0;
      repeatList.enabled = 0;
   }
   else
   {
      v = bleAtStart();
      if (v >= 0)
         bleList.value = v;
      // the layouts SolarOS has, by their names
      at = 0;
      for (int i = 0; i < 16; i++)
      {
         pick(keyboardLayoutName(i), 0);
         if (part[0] == 0)
            break;
         if (i > 0)
            at = put(at, "|");
         at = put(at, part);
      }
      keep(layouts);
      layoutList.text = layouts;
      v = keyboardLayout();
      if (v >= 0)
         layoutList.value = v;
      // the nearest of the four speeds (nothing is changed until one is chosen)
      v = keyRate();
      if (v <= 0)
         repeatList.value = 0;
      else if (v <= 10)
         repeatList.value = 1;
      else if (v <= 20)
         repeatList.value = 2;
      else
         repeatList.value = 3;
   }

   showPage(0);
   refresh();
   int ticks = 0;
   while (running == 1)
   {
      uiUpdate();
      delay(10);
      ticks++;
      if (ticks % 100 == 0)
         refresh();
   }
   return 0;
}
