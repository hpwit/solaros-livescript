// jpeg.sc: a picture file on the screen from a script, without the UI toolkit.
//
//   livescript run jpeg.sc              fuji.jpg, next to the script (Mount
//                                       Fuji: a photograph in the public
//                                       domain, see CREDITS.txt)
//   livescript run jpeg.sc /sd/a.jpg    another file: a name that starts with
//                                       / is a path of its own, any other is
//                                       from the script's folder
//                                       ("pictures/a.jpg", "../a.jpg")
//
// loadJpeg(file) reads the file and gives its pixels, no larger than the
// screen: a larger picture is brought down to it, its proportions kept.
// imageWidth() and imageHeight() are the size it has. The pixels are a plain
// array, one 16-bit colour each, row after row: the script copies them where
// it wants into display[], here in the middle of the screen.
// (presentCanvas(pixels, w, h, 0) does that copy by itself.) freeImage()
// gives the memory back.
//
// SolarOS reads the file: a JPEG, but also a PNG, a GIF or a WebP picture
// (loadPicture() is the same function), up to 2 million pixels and 4 MB;
// another file is refused, and the terminal says why when the script ends.
// A key or a touch ends it.

int main()
{
   char *file = "fuji.jpg";
   if (argc > 0)
      file = argstr(0);
   enableGraphicMode();
   uint16_t *pixels = loadJpeg(file);
   if (pixels == 0)
      return 1;
   int w = imageWidth();
   int h = imageHeight();
   int left = (width - w) / 2;
   int top = (height - h) / 2;
   // (two frames are shown in turn: the picture goes into both)
   for (int frame = 0; frame < 2; frame++)
   {
      clear();
      for (int y = 0; y < h; y++)
         for (int x = 0; x < w; x++)
            display[(top + y) * stride + left + x] = pixels[y * w + x];
      updateDisplay();
   }
   freeImage(pixels);
   while (readKey() == 0 && touched() == 0)
      delay(20);
   return 0;
}
