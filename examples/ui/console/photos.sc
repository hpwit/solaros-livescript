// photos.sc (console look): an application that shows JPEG pictures with the
// uiImage() widget, at the size chosen. The same script as ../photos.sc with
// uiTheme(1) before uiBegin(): the layout comes from uiTop(), uiWidth(),
// uiHeight() and uiRowHeight(), so it fits both looks. Its photographs are
// the ones of the folder above: "../fuji.jpg" (a file's name is from the
// script's folder, unless it starts with /).
//
// A list of four photographs on the left; on the right the one chosen, in an
// image that is small, medium or large as the dropdown list says. Previous
// and Next (the keys p and n), a touch on the picture, or a line of the list
// show another one; Quit or q leaves.
//
// uiImage(x, y, w, h, "file.jpg") is a widget w wide and h high that shows
// the file (next to the script): fitted whole into that size, its
// proportions kept, centred on the widget's backColor. image.text =
// "other.jpg"; loads another file into it. A widget keeps the size it was
// made with, so there is one for each size here, and only the one chosen is
// visible (image.visible = 1;). Up to four images in an application.
//
// The photographs are real places, in the public domain (CREDITS.txt says
// whose they are). SolarOS reads the files (JPEG, PNG, GIF or WebP, up to
// 2 million pixels and 4 MB); a picture larger than the widget is brought
// down to it, each pixel the average of those it covers.

#define PICTURES 4
#define SIZES 3

char *titles = "Mount Fuji|Venice|Mont Saint-Michel|Eiffel Tower";
char *files = "../fuji.jpg|../venice.jpg|../montsaintmichel.jpg|../eiffel.jpg";
char part[40];

int list;                // the titles
int size;                // Small, Medium, Large
int image[SIZES];        // one image for each size
int current = 0;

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
   while (all[i] != 0 && all[i] != '|' && n < 39)
   {
      part[n] = all[i];
      n++;
      i++;
   }
   part[n] = 0;
}

// the picture chosen, in the image of the size chosen
void show()
{
   int chosen = size.value;
   for (int k = 0; k < SIZES; k++)
   {
      if (k == chosen)
         image[k].visible = 1;
      else
         image[k].visible = 0;
   }
   pick(files, current);
   image[chosen].text = part;    // the image loads this file
   list.value = current;         // its line chosen and in view
}

void onList(int id)
{
   current = list.value;
   show();
}

void onSize(int id)
{
   show();
}

void onPrevious(int id)
{
   current = (current + PICTURES - 1) % PICTURES;
   show();
}

void onNext(int id)
{
   current = (current + 1) % PICTURES;
   show();
}

void onQuit(int id)
{
   uiQuit();
}

int main()
{
   uiTheme(1);
   uiBegin("Photos");
   int quit = uiSideButton("Quit");
   uiOnPress(quit, onQuit);
   uiKey(quit, 'q');

   int w = uiWidth();
   int h = uiHeight();
   int top = uiTop();
   int m = 8;
   int bh = uiRowHeight();
   int lw = w * 36 / 100;               // the left column: the size, the list

   size = uiDropdown(0, top, lw, bh, "Small|Medium|Large");
   size.value = 2;
   uiOnPress(size, onSize);

   list = uiList(0, top + bh + m, lw, h - top - bh * 2 - m * 2);
   for (int k = 0; k < PICTURES; k++)
   {
      pick(titles, k);
      uiListAdd(list, part);
   }
   uiOnPress(list, onList);

   // the room for the picture: right of the list, above the buttons
   int ax = lw + m;
   int aw = w - ax;
   int ah = h - top - bh - m;
   // the three sizes: a third, two thirds and the whole of that room, each
   // in its middle
   for (int k = 0; k < SIZES; k++)
   {
      int iw = aw * (k + 1) / SIZES;
      int ih = ah * (k + 1) / SIZES;
      image[k] = uiImage(ax + (aw - iw) / 2, top + (ah - ih) / 2, iw, ih, "");
      image[k].visible = 0;
      uiOnPress(image[k], onNext);
   }

   int previous = uiButton(0, h - bh, lw, bh, "Previous");
   int next = uiButton(ax, h - bh, aw, bh, "Next");
   uiOnPress(previous, onPrevious);
   uiOnPress(next, onNext);
   uiKey(previous, 'p');
   uiKey(next, 'n');

   show();
   uiRun();
   return 0;
}
