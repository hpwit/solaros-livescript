// Bouncing balls: livescript run bouncingballs.sc (from a display shell).
// 20 balls of random colours and sizes bouncing off the edges of the whole
// screen. Ctrl+C stops it. After SolarOS's asm example of the same name.
#define max_nb_balls 100
#define nb_balls 20
#define rmax 30
#define rmin 12

struct ball
{
   float vx, vy, xc, yc, r;
   // where it was drawn last: livescript keeps one frame, the ball is erased
   // there before it moves
   float ox1, oy1;
   uint16_t color;
   void drawBall(float cx, float cy, uint16_t c)
   {
      int startx = cx - r;
      int r2 = r * r;
      int starty = cy - r;
      int _xc = cx;
      int _yc = cy;
      for (int i = startx; i <= _xc; i++)
         for (int j = starty; j <= _yc; j++)
         {
            int distance = (i - cx) ^ 2 + (j - cy) ^ 2;
            if (distance <= r2)
            {
               int i2 = 2 * _xc - i;
               int j2 = 2 * _yc - j;
               display[j * stride + i] = c;
               display[j * stride + i2] = c;
               display[j2 * stride + i] = c;
               display[j2 * stride + i2] = c;
            }
         }
   }
   void eraseBall()
   {
      drawBall(ox1, oy1, 0);
   }
   void updateBall()
   {
      xc += vx;
      yc += vy;
      if (xc >= (width - r - 1))
      {
         xc = width - r - 1;
         vx = -vx;
      }
      if (xc < (r + 1))
      {
         xc = r + 1;
         vx = -vx;
      }
      if (yc >= height - r - 1)
      {
         yc = height - r - 1;
         vy = -vy;
      }
      if (yc < r + 1)
      {
         yc = r + 1;
         vy = -vy;
      }
      ox1 = xc;
      oy1 = yc;
      drawBall(xc, yc, color);
   }
   ball()
   {
      vx = (rand(300) / 255 + 0.7) * 4;
      vy = (rand(280) / 255 + 0.5) * 4;
      r = (rmax - rmin) * (rand(280) / 180) + rmin;
      xc = width / 2 * (rand(280) / 255 + 0.3) + 15;
      yc = height / 2 * (rand(280) / 255 + 0.3) + 15;
      color = hsv2(rand(255), 255, 255);
      ox1 = xc;
      oy1 = yc;
   }
   // the balls are made before main() runs, when the screen's size is not
   // known yet: placed again once it is
   void start()
   {
      xc = width / 2 * (rand(280) / 255 + 0.3) + 15;
      yc = height / 2 * (rand(280) / 255 + 0.3) + 15;
      ox1 = xc;
      oy1 = yc;
   }
};

ball Balls[max_nb_balls];

int main()
{
   // take the whole screen: the terminal comes back when main() ends
   enableGraphicMode();
   // each ball is erased where it was drawn last: the next frame starts as
   // a copy of this one (on a panel with two frame buffers)
   keepFrame(1);
   int num = nb_balls;
   for (int i = 0; i < num; i++)
      Balls[i].start();
   printfln("number of balls:%d", num);
   while (true)
   {
      for (int i = 0; i < num; i++)
         Balls[i].eraseBall();
      for (int i = 0; i < num; i++)
         Balls[i].updateBall();
      updateDisplay();
   }
}
