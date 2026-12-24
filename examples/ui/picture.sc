// picture.sc: a JPEG picture in the UI, at the sizes chosen (Mount Fuji: a
// photograph in the public domain, see CREDITS.txt).
//
// uiImage(x, y, w, h, "fuji.jpg") shows a JPEG file (next to the script;
// "../a.jpg" or "/sd/photos/a.jpg" for one elsewhere)
// in an image w wide and h high: fitted whole, its proportions kept, centred
// on the image's backColor. Here the same picture three times: large, medium
// and small. image.text = "other.jpg"; shows another file in the same image.
// Close (or q, or a touch on the large one) leaves.
//
// SolarOS reads the file: a JPEG, a PNG, a GIF or a WebP picture of up to
// 2 million pixels and 4 MB (a larger one is refused: the terminal says why
// when the script ends). A picture larger than the image is brought down to
// its size, each pixel the average of those it covers.

int large;
int medium;
int small;

void onQuit(int id)
{
   uiQuit();
}

int main()
{
   uiBegin("Picture");
   int w = uiWidth();
   int h = uiHeight();
   int top = uiTop();
   int m = 8;                           // the margin between them
   int bh = 36;                         // the button's height
   int lw = w * 2 / 3 - m * 2;          // the large one: two thirds of the width
   int rw = w - lw - m * 3;             // the other two and the button share the rest
   int rh = (h - top - m * 4 - bh) / 2;
   large = uiImage(m, top + m, lw, h - top - m * 2, "fuji.jpg");
   medium = uiImage(lw + m * 2, top + m, rw, rh, "fuji.jpg");
   small = uiImage(lw + m * 2 + rw / 4, top + rh + m * 2 + rh / 4, rw / 2, rh / 2, "fuji.jpg");
   int close = uiButton(lw + m * 2, h - bh - m, rw, bh, "Close");
   uiOnPress(close, onQuit);
   uiKey(close, 'q');
   uiOnPress(large, onQuit);
   uiRun();
   return 0;
}
