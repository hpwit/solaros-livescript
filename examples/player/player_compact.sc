// player_compact.sc: player.sc in the compact look (uiTheme(2)): the
// classic look with small texts and thin bars, for a 480 x 320 screen. The
// layout comes from uiRowHeight(), the look's height for a row.
//
// The four tracks of the list play one after the other, round and round;
// each shows its cover, a picture from a BMP file, in a uiImage(). Touch a
// line of the playlist (a uiList()) to play it, or use the buttons: back
// (to the start of the track, or the one before when it has just begun),
// play, stop, next. A touch on the cover plays or stops. The slider sets
// the volume, at once: soundVolume() on the track playing, and playSound()'s
// volume for the next ones.
//
// Keys: p play, s stop, n next, b back, q quit; the arrows and Enter move
// in the playlist and choose.
//
// The files sit next to this script: player/ on /flash. The music:
// "4 Chiptunes (Adventure)" by Juhani Junkala (SubspaceAudio), CC0, cut to
// short excerpts (CREDITS.txt). The covers were drawn for this example.

#define TRACKS 4

char *titles = "Stage 1|Stage 2|Boss Fight|Stage Select";
char *sounds = "stage1.wav|stage2.wav|boss.wav|select.wav";
char *covers = "stage1.bmp|stage2.bmp|boss.bmp|select.bmp";
char part[40];           // one of a list's parts
char line[40];           // the status line

int cover;               // the picture
int title;               // the track's name
int status;              // playing, stopped, and for how long
int volume;              // a slider: 0 to 100
int playlist;            // the list of the tracks

int current = 0;         // the track shown
int playing = 0;         // 1 while a track plays
int started = 0;         // millis() when it started
int shown = -1;          // the seconds shown on the status line
int quitting = 0;

// the colour scheme's roles, for uiColor()
#define ACCENT 3
#define THIRD 5
#define ALERT 6

// part k of a list "A|B|C" into part[]
void pick(char *list, int k)
{
   int i = 0;
   int n = 0;
   while (list[i] != 0 && k > 0)
   {
      if (list[i] == '|')
         k--;
      i++;
   }
   while (list[i] != 0 && list[i] != '|' && n < 39)
   {
      part[n] = list[i];
      n++;
      i++;
   }
   part[n] = 0;
}

// "PLAYING 0:07": a word and the seconds since the track started
void showTime(char *word, int seconds)
{
   int n = 0;
   while (word[n] != 0)
   {
      line[n] = word[n];
      n++;
   }
   line[n] = ' ';
   line[n + 1] = '0' + seconds / 60;
   line[n + 2] = ':';
   line[n + 3] = '0' + (seconds % 60) / 10;
   line[n + 4] = '0' + seconds % 10;
   line[n + 5] = 0;
   status.text = line;
}

// the current track's name, cover and line of the playlist
void showTrack()
{
   pick(titles, current);
   title.text = part;
   pick(covers, current);
   cover.text = part;            // the image loads this file
   playlist.value = current;
}

void play()
{
   pick(sounds, current);
   if (playSound(part, volume.value) == 0)
   {
      playing = 1;
      started = millis();
      shown = -1;
      status.textColor = uiColor(ACCENT);
   }
   else
   {
      playing = 0;
      status.text = "Cannot play it";
      status.textColor = uiColor(ALERT);
   }
}

void stop()
{
   stopSound();
   playing = 0;
   status.text = "Stopped";
   status.textColor = uiColor(THIRD);
}

void onPlay(int id)
{
   play();
}

void onStop(int id)
{
   stop();
}

// the slider moved: the track playing louder or softer now
void onVolume(int id)
{
   if (playing == 1)
      soundVolume(volume.value);
}

void onNext(int id)
{
   current = (current + 1) % TRACKS;
   showTrack();
   if (playing == 1)
      play();
}

// back: to the start of the track, or the one before when it has just begun
void onBack(int id)
{
   if (playing == 1 && millis() - started > 2000)
   {
      play();
      return;
   }
   current = (current + TRACKS - 1) % TRACKS;
   showTrack();
   if (playing == 1)
      play();
}

// a line of the playlist touched (or chosen with Enter): that track
void onList(int id)
{
   if (playlist.value < 0)
      return;
   current = playlist.value;
   showTrack();
   play();
}

// the cover touched: play or stop
void onCover(int id)
{
   if (playing == 1)
      stop();
   else
      play();
}

void onQuit(int id)
{
   stopSound();
   quitting = 1;
}

int main()
{
   uiTheme(2);
   uiBegin("WAV player");
   int quit = uiSideButton("Quit");
   uiOnPress(quit, onQuit);
   uiKey(quit, 'q');

   int w = uiWidth();
   int h = uiHeight();
   int top = uiTop();
   int r = uiRowHeight();                // a row of this look
   int m = 4;
   int bh = r + 4;                       // the buttons' row, at the bottom

   // the cover, and beside it the track, the status and the volume
   int s = (h - top) / 2 - m;
   if (s > 128)
      s = 128;
   cover = uiImage(0, top, s, s, "");
   uiOnPress(cover, onCover);
   int x = s + m * 2;
   int rw = w - x;
   title = uiLabel(x, top, rw, r, "");
   title.textColor = uiColor(ACCENT);
   status = uiLabel(x, top + r, rw, r, "Stopped");
   status.textColor = uiColor(THIRD);
   uiLabel(x, top + s - r * 2, rw, r, "Volume");
   volume = uiSlider(x, top + s - r, rw, r, 0, 100);
   volume.value = 60;
   uiOnPress(volume, onVolume);

   // the playlist under them, the buttons at the bottom
   int ly = top + s + m;
   playlist = uiList(0, ly, w, h - bh - m - ly);
   for (int k = 0; k < TRACKS; k++)
   {
      pick(titles, k);
      uiListAdd(playlist, part);
   }
   uiOnPress(playlist, onList);

   int bw = (w - m * 3) / 4;
   int back = uiButton(0, h - bh, bw, bh, "Back");
   int go = uiButton(bw + m, h - bh, bw, bh, "Play");
   int halt = uiButton((bw + m) * 2, h - bh, bw, bh, "Stop");
   int next = uiButton((bw + m) * 3, h - bh, bw, bh, "Next");
   uiOnPress(back, onBack);
   uiOnPress(go, onPlay);
   uiOnPress(halt, onStop);
   uiOnPress(next, onNext);
   uiKey(back, 'b');
   uiKey(go, 'p');
   uiKey(halt, 's');
   uiKey(next, 'n');
   go.backColor = uiColor(ACCENT);
   halt.backColor = uiColor(ALERT);

   showTrack();
   while (quitting == 0)
   {
      uiUpdate();
      if (playing == 1)
      {
         if (soundPlaying() == 0)
         {
            // the track is over: the next one, round and round
            current = (current + 1) % TRACKS;
            showTrack();
            play();
         }
         else
         {
            int seconds = (millis() - started) / 1000;
            if (seconds != shown)
            {
               shown = seconds;
               showTime("Playing", seconds);
            }
         }
      }
      delay(10);
   }
   return 0;
}
