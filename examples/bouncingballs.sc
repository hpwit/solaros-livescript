// Bouncing balls: livescript run bouncingballs.sc.
// 20 balls of random colours and sizes bouncing off the edges of the whole
// screen. Ctrl+C stops it. After SolarOS's asm example of the same name.
#define nb_balls 20
#define rmax 30
#define rmin 12

struct ball
{
   float vx, vy, xc, yc;
   int r;
   uint16_t color;
   void drawBall()
   {
      int centerX = xc;
      int centerY = yc;
      int startx = centerX - r;
      int starty = centerY - r;
      int r2 = r * r;
      for (int j = starty; j <= centerY; j++)
         for (int i = startx; i <= centerX; i++)
         {
            int dx = i - centerX;
            int dy = j - centerY;
            if (dx * dx + dy * dy <= r2)
            {
               int i2 = centerX - dx;
               int j2 = centerY - dy;
               display[j * stride + i] = color;
               display[j * stride + i2] = color;
               display[j2 * stride + i] = color;
               display[j2 * stride + i2] = color;
            }
         }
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
      if (xc < r)
      {
         xc = r;
         vx = -vx;
      }
      if (yc >= height - r - 1)
      {
         yc = height - r - 1;
         vy = -vy;
      }
      if (yc < r)
      {
         yc = r;
         vy = -vy;
      }
      drawBall();
   }
   void start(int minRadius, int maxRadius)
   {
      vx = (rand(300) / 255.0 + 0.7) * 4;
      vy = (rand(280) / 255.0 + 0.5) * 4;
      r = minRadius + rand(maxRadius - minRadius + 1);
      xc = r + rand(width - 2 * r);
      yc = r + rand(height - 2 * r);
      uint16_t nativeColor = hsv2(rand(255), 255, 255);
      // The frame presenter takes RGB565 in high-byte-first order.
      color = ((nativeColor & 255) << 8) | (nativeColor >> 8);
   }
};

ball Balls[nb_balls];

int main()
{
   enableDirectGraphicMode();
   int shorter = width;
   if (height < width) shorter = height;
   int maxRadius = (shorter - 1) / 2;
   if (maxRadius > rmax) maxRadius = rmax;
   int minRadius = rmin;
   if (maxRadius < minRadius) minRadius = maxRadius;
   for (int i = 0; i < nb_balls; i++)
      Balls[i].start(minRadius, maxRadius);
   printfln("number of balls: %d", nb_balls);
   while (true)
   {
      clear();
      for (int i = 0; i < nb_balls; i++)
         Balls[i].updateBall();
      updateDisplay();
   }
}
