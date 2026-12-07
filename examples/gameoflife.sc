// Conway's Game of Life, on the whole screen.
//
//   livescript run gameoflife.sc
//
// Cells start at 4x4 pixels and grow to fit the grid in memory. A cell's colour
// is its age, yellow when it is born,
// through red, to blue for the ones that have stayed alive a long time. The
// edges wrap around. Every 1000 generations a new random world is seeded.
// The terminal gets the speed every 100 generations. Ctrl+C stops it. On a
// black-and-white display (monochrome is 1), black cells on white.

uint8_t world[40000];   // a cell's age: 0 dead, 1..255 alive
uint8_t next[40000];
uint16_t palette[256];  // the colour of each age
int cols;
int rows;
int cell;

void makePalette()
{
   if (monochrome)
   {
      // black and white: black cells on white
      palette[0] = color565(255, 255, 255);
      for (int a = 1; a < 256; a++)
      {
         palette[a] = color565(0, 0, 0);
      }
      return;
   }
   uint16_t background = color565(8, 8, 16);
   palette[0] = ((background & 255) << 8) | (background >> 8);
   for (int a = 1; a < 256; a++)
   {
      int r = 255;
      int g = 255 - a * 8;
      int b = 0;
      if (g < 0)
      {
         g = 0;
         r = 255 - (a - 32) * 2;
         b = (a - 32) * 2;
         if (r < 40)
         {
            r = 40;
            b = 255;
         }
      }
      uint16_t color = color565(r, g, b);
      palette[a] = ((color & 255) << 8) | (color >> 8);
   }
}

void seed()
{
   for (int i = 0; i < cols * rows; i++)
   {
      if (rand(100) < 28)
      {
         world[i] = 1;
      }
      else
      {
         world[i] = 0;
      }
   }
}

void step()
{
   for (int y = 0; y < rows; y++)
   {
      int up = ((y + rows - 1) % rows) * cols;
      int here = y * cols;
      int down = ((y + 1) % rows) * cols;
      for (int x = 0; x < cols; x++)
      {
         int left = (x + cols - 1) % cols;
         int right = (x + 1) % cols;
         int n = 0;
         if (world[up + left] > 0) n++;
         if (world[up + x] > 0) n++;
         if (world[up + right] > 0) n++;
         if (world[here + left] > 0) n++;
         if (world[here + right] > 0) n++;
         if (world[down + left] > 0) n++;
         if (world[down + x] > 0) n++;
         if (world[down + right] > 0) n++;
         int age = world[here + x];
         if (age > 0)
         {
            if (n == 2 || n == 3)
            {
               if (age < 255)
               {
                  age++;
               }
               next[here + x] = age;
            }
            else
            {
               next[here + x] = 0;
            }
         }
         else
         {
            if (n == 3)
            {
               next[here + x] = 1;
            }
            else
            {
               next[here + x] = 0;
            }
         }
      }
   }
   for (int i = 0; i < cols * rows; i++)
   {
      world[i] = next[i];
   }
}

void draw()
{
   // Each leased buffer gets the cell gaps and margins as well.
   for (int y = 0; y < height; y++)
      for (int x = 0; x < width; x++)
         display[y * stride + x] = palette[0];
   for (int y = 0; y < rows; y++)
   {
      for (int x = 0; x < cols; x++)
      {
         uint16_t c = palette[world[y * cols + x]];
         int p = y * cell * stride + x * cell;
         for (int dy = 0; dy < cell - 1; dy++)
         {
            for (int dx = 0; dx < cell - 1; dx++)
            {
               display[p + dx] = c;
            }
            p = p + stride;
         }
      }
   }
}

int main()
{
   enableDirectGraphicMode();
   cell = 4;
   if (width < cell) cell = width;
   if (height < cell) cell = height;
   while ((width / cell) * (height / cell) > 40000)
   {
      cell++;
   }
   cols = width / cell;
   rows = height / cell;
   printfln("Game of Life: %d x %d cells", cols, rows);
   makePalette();
   seed();
   int generation = 0;
   uint32_t t0 = millis();
   while (true)
   {
      draw();
      drawText(4, 14, "generation");
      drawNumber(100, 14, generation);
      updateDisplay();
      step();
      generation++;
      if (generation % 100 == 0)
      {
         uint32_t t = millis();
         printfln("generation %d: %d ms a generation", generation, (t - t0) / 100);
         t0 = t;
      }
      if (generation % 1000 == 0)
      {
         seed();
      }
   }
}
