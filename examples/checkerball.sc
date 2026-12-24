// checkerball.sc: a red and white checkered ball that turns and bounces in a
// room drawn with lines, in the manner of the computer demonstrations of the
// 1980s. q or Esc quits (and the terminal then says how many frames a second
// it drew).
//
//   livescript run checkerball.sc      at the screen's own size
//   livescript run checkerball.sc 2    with pixels 2 x 2 (1 to 5): a smaller
//                                      picture, on a panel with its own frame
//                                      buffers (the MaTouch)
//   livescript run checkerball.sc 7    400 x 240 pixels shown one for one in
//                                      the middle of the screen
//                                      (setResolution(W400x240): the MaTouch)
//
// Nothing here is a fixed size: the room, the ball and its speed come from
// width and height, so it is the same picture on 800 x 480 and on 320 x 240.
// Its movement follows the clock (millis()), not the frames: as fast on a
// slow screen as on a quick one.
//
// How it is drawn:
// - The room is lines: a back wall of square cells, a floor and two side
//   walls whose lines come toward the viewer, the ones across nearer and
//   nearer as they come (the spacing of a perspective).
// - The ball is worked out once: for each of its pixels, where that point of
//   the sphere is, in turns around it (longitude) and in bands from top to
//   bottom (latitude), kept in a table. A frame then only adds the turn made
//   so far to the longitude and takes red or white by the cell it falls in.
// - The room is drawn whole twice (a screen may have two pictures, shown in
//   turn). After that a frame wipes only what the ball and its shadow covered
//   in the last two frames, draws again the parts of the lines that cross
//   those rectangles, then the shadow and the ball: no whole screen to
//   clear, no whole room to draw at each frame.

#define OUTSIDE 65535          // a pixel of the table that is not the ball's
#define RMAX 110               // the largest ball: 221 pixels across

uint16_t ball[48841];          // 221 x 221: where each pixel is on the sphere
int rowFrom[221];              // each row of the ball: its first pixel, its last
int rowTo[221];

int W;                         // the screen
int H;
int S;
int thick;                     // the lines' thickness: 1, or 2 on a large screen
uint16_t ink;                  // their colour

// the room: its back wall and the opening toward the viewer, the cells
int bx0;
int by0;
int bx1;
int by1;
int fx0;
int fy0;
int fx1;
int fy1;
int cols;
int rows;
#define DEEP 5                 // the cells from the back wall to the viewer
int depth[6];                  // how far each line across has come, in 1024ths

// what is drawn: the whole screen, or only a rectangle of it
int cx0;
int cy0;
int cx1;
int cy1;

// what each of the two pictures has to wipe: where the ball and its shadow were
int wx0[2];
int wy0[2];
int wx1[2];
int wy1[2];

// (no square root in the language: Newton's, from a guess not far)
float root(float x)
{
   if (x <= 0)
      return 0;
   float r = x;
   if (r < 1)
      r = 1;
   for (int i = 0; i < 14; i++)
      r = (r + x / r) / 2;
   return r;
}

// ---- the ball's table ----

void buildBall(int r)
{
   // the axis it turns around leans a little, as a globe's
   float lean = 0.30;
   float cl = sin(lean + 1.5707963);
   float sl = sin(lean);
   int side = 2 * r + 1;
   float edge = (r + 0.5) * (r + 0.5);
   for (int j = 0; j < side; j++)
   {
      rowFrom[j] = side;
      rowTo[j] = -1;
      for (int i = 0; i < side; i++)
      {
         float dx = i - r;
         float dy = j - r;
         float d2 = edge - dx * dx - dy * dy;
         int v = OUTSIDE;
         if (d2 > 0)
         {
            // the point of the sphere under this pixel, the axis upright
            float dz = root(d2);
            float px = dx * cl + dy * sl;
            float py = dy * cl - dx * sl;
            // around the axis: 0 to 4095 for a whole turn
            float lon = atan2(px, dz);
            int around = (int)((lon + 3.1415927) * 651.8986);
            // from the top to the bottom: 8 bands
            float lat = atan2(py, hypot(px, dz));
            int band = (int)((lat + 1.5707963) * 2.5464790);
            if (band > 7)
               band = 7;
            if (band < 0)
               band = 0;
            // one number for both: a cell around is 256, and a band shifts
            // the cells by one, so that its red is over the next band's white
            v = ((around & 4095) + band * 256) & 8191;
            if (i < rowFrom[j])
               rowFrom[j] = i;
            rowTo[j] = i;
         }
         ball[j * side + i] = v;
      }
      if ((j & 15) == 15)
         delay(1);             // (Ctrl+C is seen, the other tasks have their turn)
   }
}

// the ball at (cx, cy), turned by `turn` (0 to 4095)
void drawBall(int cx, int cy, int r, int turn)
{
   int side = 2 * r + 1;
   int x0 = cx - r;
   int y0 = cy - r;
   uint16_t paint[2];
   paint[0] = color565(255, 255, 255);
   paint[1] = color565(232, 26, 26);
   for (int j = 0; j < side; j++)
   {
      int y = y0 + j;
      if (y < 0 || y >= H)
         continue;
      int a = rowFrom[j];
      int b = rowTo[j];
      if (x0 + a < 0)
         a = 0 - x0;
      if (x0 + b >= W)
         b = W - 1 - x0;
      int row = y * S + x0;
      int at = j * side;
      // 16 cells around: red where the pixel's number, turned, is in an odd one
      for (int i = a; i <= b; i++)
         display[row + i] = paint[((ball[at + i] + turn) >> 8) & 1];
   }
}

// its shadow on the back wall: what is there, half as bright
void drawShadow(int cx, int cy, int r)
{
   int side = 2 * r + 1;
   int x0 = cx - r;
   int y0 = cy - r;
   for (int j = 0; j < side; j++)
   {
      int y = y0 + j;
      if (y <= by0 || y >= by1)
         continue;
      int a = rowFrom[j];
      int b = rowTo[j];
      if (x0 + a <= bx0)
         a = bx0 + 1 - x0;
      if (x0 + b >= bx1)
         b = bx1 - 1 - x0;
      int row = y * S + x0;
      for (int i = a; i <= b; i++)
      {
         int c = display[row + i];
         display[row + i] = (c >> 1) & 31727;
      }
   }
}

// ---- lines ----

// (all of them write only inside the rectangle being drawn: cx0..cx1, cy0..cy1)
void rowFill(int x0, int x1, int y, uint16_t c)
{
   if (y < cy0 || y > cy1)
      return;
   if (x0 > x1)
   {
      int swap = x0;
      x0 = x1;
      x1 = swap;
   }
   if (x0 < cx0)
      x0 = cx0;
   if (x1 > cx1)
      x1 = cx1;
   if (x1 >= x0)
      vfill16(&display[y * S + x0], c, x1 - x0 + 1);
}

void columnFill(int x, int y0, int y1, uint16_t c)
{
   if (x < cx0 || x > cx1)
      return;
   if (y0 > y1)
   {
      int swap = y0;
      y0 = y1;
      y1 = swap;
   }
   if (y0 < cy0)
      y0 = cy0;
   if (y1 > cy1)
      y1 = cy1;
   int at = y0 * S + x;
   for (int y = y0; y <= y1; y++)
   {
      display[at] = c;
      at += S;
   }
}

void segment(int x0, int y0, int x1, int y1, uint16_t c)
{
   if (y0 == y1)
   {
      rowFill(x0, x1, y0, c);
      return;
   }
   if (x0 == x1)
   {
      columnFill(x0, y0, y1, c);
      return;
   }
   // a slanted line that does not cross the rectangle: nothing of it
   if ((x0 < cx0 && x1 < cx0) || (x0 > cx1 && x1 > cx1))
      return;
   if ((y0 < cy0 && y1 < cy0) || (y0 > cy1 && y1 > cy1))
      return;
   int dx = abs(x1 - x0);
   int dy = abs(y1 - y0);
   int sx = 1;
   int sy = 1;
   if (x0 > x1)
      sx = -1;
   if (y0 > y1)
      sy = -1;
   int err = dx - dy;
   while (true)
   {
      if (x0 >= cx0 && x0 <= cx1 && y0 >= cy0 && y0 <= cy1)
         display[y0 * S + x0] = c;
      if (x0 == x1 && y0 == y1)
         break;
      int e2 = 2 * err;
      if (e2 + dy > 0)
      {
         err -= dy;
         x0 += sx;
      }
      if (e2 < dx)
      {
         err += dx;
         y0 += sy;
      }
   }
}

// a line of the room, in its thickness
void gridLine(int x0, int y0, int x1, int y1)
{
   segment(x0, y0, x1, y1, ink);
   if (thick > 1)
   {
      if (abs(x1 - x0) >= abs(y1 - y0))
         segment(x0, y0 + 1, x1, y1 + 1, ink);
      else
         segment(x0 + 1, y0, x1 + 1, y1, ink);
   }
}

// ---- the room ----

void layout()
{
   // the back wall: about the middle 56 % of the width and 66 % of the
   // height, made of whole square cells
   rows = 12;
   int cell = (H * 66) / (100 * rows);
   if (cell < 3)
      cell = 3;
   by0 = (H * 6) / 100;
   by1 = by0 + cell * rows;
   cols = ((W * 56) / 100 + cell / 2) / cell;
   if (cols < 4)
      cols = 4;
   bx0 = (W - cols * cell) / 2;
   bx1 = bx0 + cols * cell;
   // the opening toward the viewer: the screen
   fx0 = 0;
   fy0 = 0;
   fx1 = W - 1 - (thick - 1);
   fy1 = H - 1 - (thick - 1);
   // the lines across, from the back wall (0) to the viewer (1024): equal
   // steps in depth are smaller and smaller on the screen toward the back
   float back = bx1 - bx0;
   float front = fx1 - fx0;
   float small = back / front;               // how small the back wall looks
   for (int k = 0; k <= DEEP; k++)
   {
      float d = k;
      d = d / DEEP;
      float z = 1 / small + (1 - 1 / small) * d;
      float t = (1 / z - small) / (1 - small);
      depth[k] = (int)(t * 1024);
   }
   depth[DEEP] = 1024;
}

void drawRoom()
{
   int bw = bx1 - bx0;
   int bh = by1 - by0;
   // the back wall
   for (int i = 0; i <= cols; i++)
   {
      int x = bx0 + (i * bw) / cols;
      gridLine(x, by0, x, by1);
   }
   for (int j = 0; j <= rows; j++)
   {
      int y = by0 + (j * bh) / rows;
      gridLine(bx0, y, bx1, y);
   }
   // the floor's lines toward the viewer
   for (int i = 0; i <= cols; i++)
      gridLine(bx0 + (i * bw) / cols, by1, fx0 + (i * (fx1 - fx0)) / cols, fy1);
   // the side walls' lines toward the viewer
   for (int j = 0; j <= rows; j++)
   {
      int yb = by0 + (j * bh) / rows;
      int yf = fy0 + (j * (fy1 - fy0)) / rows;
      gridLine(bx0, yb, fx0, yf);
      gridLine(bx1, yb, fx1, yf);
   }
   // the lines across: on the floor, up the two walls
   for (int k = 1; k <= DEEP; k++)
   {
      int t = depth[k];
      int xl = bx0 + ((fx0 - bx0) * t) / 1024;
      int xr = bx1 + ((fx1 - bx1) * t) / 1024;
      int yt = by0 + ((fy0 - by0) * t) / 1024;
      int yb = by1 + ((fy1 - by1) * t) / 1024;
      gridLine(xl, yb, xr, yb);
      gridLine(xl, yt, xl, yb);
      gridLine(xr, yt, xr, yb);
   }
}

// the rectangle that is drawn from now on (cut to the screen)
void drawIn(int x0, int y0, int x1, int y1)
{
   if (x0 < 0)
      x0 = 0;
   if (y0 < 0)
      y0 = 0;
   if (x1 >= W)
      x1 = W - 1;
   if (y1 >= H)
      y1 = H - 1;
   cx0 = x0;
   cy0 = y0;
   cx1 = x1;
   cy1 = y1;
}

// that rectangle black
void wipe()
{
   if (cx1 < cx0)
      return;
   for (int y = cy0; y <= cy1; y++)
      vfill16(&display[y * S + cx0], 0, cx1 - cx0 + 1);
}

int main()
{
   enableGraphicMode();
   if (argc > 0)
   {
      int size = arg(0);
      if (size == 7)
         setResolution(W400x240);
      else if (size >= 1 && size <= 5)
         setPixelSize(size);
   }
   W = width;
   H = height;
   S = stride;
   thick = 1;
   if (H >= 400)
      thick = 2;
   ink = color565(255, 168, 0);
   layout();

   // the ball: a fifth of the smaller side for its radius
   int r = (H * 19) / 100;
   if (W < H)
      r = (W * 19) / 100;
   if (r > RMAX)
      r = RMAX;
   if (r < 4)
      r = 4;
   buildBall(r);

   // where it goes: from side to side a little past the back wall's edges,
   // from the floor (in front of the wall) up to near the wall's top
   int xMin = bx0 + (r * 6) / 10;
   int xMax = bx1 - (r * 6) / 10;
   if (xMin < r)
      xMin = r;
   if (xMax > W - 1 - r)
      xMax = W - 1 - r;
   int floorY = by1 + ((fy1 - by1) * 45) / 100;       // where its bottom lands
   if (floorY > H - 2)
      floorY = H - 2;
   float low = floorY - r;                            // its centre on the floor
   float high = by0 + r + r / 4;                      // and at the top of a bounce
   if (low - high < r / 2)
      high = low - r / 2;

   float cx = xMin;
   float vx = xMax - xMin;
   vx = vx / 2.6;                                     // pixels a second
   float way = 1;                                     // 1 to the right, -1 to the left
   float swing = 0;                                   // 0 to pi: one bounce
   float turn = 0;                                    // 0 to 4096: one turn
   int sx = (r * 45) / 100;                           // the shadow, to the right and below
   int sy = (r * 12) / 100;

   synthWave(1);
   synthEnvelope(2, 90, 0, 40);
   uint32_t thudUntil = 0;
   int frame = 0;
   int which = 0;                                     // which of the two pictures
   uint32_t start = millis();
   uint32_t last = start;
   while (true)
   {
      int k = readKey();
      if (k == 27 || k == 'q')
         break;
      // the time since the last frame (no more than a 20th of a second)
      uint32_t now = millis();
      uint32_t passed = now - last;
      last = now;
      float dt = passed;
      dt = dt * 0.001;
      if (dt > 0.05)
         dt = 0.05;

      bool thud = false;
      cx = cx + way * vx * dt;
      if (cx > xMax)
      {
         cx = xMax;
         way = -1;
         thud = true;
      }
      if (cx < xMin)
      {
         cx = xMin;
         way = 1;
         thud = true;
      }
      swing = swing + dt * 2.9;                       // a bounce in about 1.1 s
      if (swing >= 3.1415927)
      {
         swing = swing - 3.1415927;
         thud = true;
      }
      float cy = low - (low - high) * fabs(sin(swing));
      // it turns the way it goes, a turn in about 3 seconds
      turn = turn + way * dt * 1365;
      if (turn >= 4096)
         turn = turn - 4096;
      if (turn < 0)
         turn = turn + 4096;

      // (a soft knock where a board has a speaker)
      if (thud)
      {
         noteOn(40, 90);
         thudUntil = now + 70;
      }
      if (thudUntil != 0 && now >= thudUntil)
      {
         noteOff(40);
         thudUntil = 0;
      }

      // The whole room the first two times. Then only what the ball and its
      // shadow covered in the last two frames: on a screen of two pictures
      // shown in turn (the MaTouch's) this picture is the one of two frames
      // ago, on a screen of one picture it is the last one. Both places are
      // wiped and their lines drawn again: right on either.
      if (frame < 2)
      {
         clear();
         drawIn(0, 0, W - 1, H - 1);
         drawRoom();
      }
      else
      {
         for (int old = 0; old < 2; old++)
         {
            drawIn(wx0[old], wy0[old], wx1[old], wy1[old]);
            wipe();
            drawRoom();
         }
      }
      int bxc = (int)(cx);
      int byc = (int)(cy);
      drawShadow(bxc + sx, byc + sy, r);
      drawBall(bxc, byc, r, (int)(turn));
      wx0[which] = bxc - r - 1;
      wy0[which] = byc - r - 1;
      wx1[which] = bxc + r + sx + 1;
      wy1[which] = byc + r + sy + 1;
      updateDisplay();
      which = 1 - which;
      frame++;
   }
   noteOff(40);
   // (on the terminal, once the script has given the screen back)
   uint32_t ran = millis() - start;
   if (ran > 0)
      printf("checkerball: %d x %d, %d frames a second\n", W, H, (frame * 1000) / ran);
   return 0;
}
