// webpage.sc: a web page as text in the terminal. It connects to the site,
// asks for the page and prints what a reader sees: the HTTP headers are
// skipped, the HTML tags dropped (scripts and styles with their contents),
// the common &...; codes decoded, the lines wrapped at 72 characters.
//
// Turn Wi-Fi on first (wifi on). Arguments: the site, then the page:
//   livescript run webpage.sc
//   livescript run webpage.sc example.com
//   livescript run webpage.sc info.cern.ch /hypertext/WWW/TheProject.html
// HTTPS (port 443) by default; a third argument 80 asks over plain HTTP.

#define WIDTH 72

uint8_t buf[512];
char line[WIDTH + 2];
int lineLength;
char tag[12];             // the start of the tag being read, lower case
int tagLength;
int tagNameDone;          // past the tag's name: the rest is ignored
char keep[WIDTH + 2];     // the end of a line being wrapped
char entity[10];          // the &...; being read
int entityLength;

int inHeaders = 1;        // before the blank line that ends the headers
int headerEnd;            // how many of \r \n \r \n have come in a row
int inTag;
int inEntity;
int skipping;             // inside <script> or <style>
int lastWasSpace = 1;
int blankLines;
int printed;

// a equals the literal b
int same(char *a, char *b)
{
   int i = 0;
   while (a[i] != 0 && a[i] == b[i])
      i++;
   if (a[i] == b[i])
      return 1;
   return 0;
}

// the line so far to the terminal
void endLine()
{
   line[lineLength] = 0;
   if (lineLength == 0)
   {
      // at most one empty line in a row
      blankLines++;
      if (blankLines > 1 || printed == 0)
         return;
   }
   else
      blankLines = 0;
   printfln("%s", line);
   printed++;
   lineLength = 0;
   lastWasSpace = 1;
}

// a character of text: spaces collapsed, the line wrapped at a space
void put(int c)
{
   if (skipping == 1)
      return;
   if (c == ' ' || c == 9 || c == 10 || c == 13)
   {
      if (lastWasSpace == 1)
         return;
      c = ' ';
      lastWasSpace = 1;
   }
   else
      lastWasSpace = 0;
   if (lineLength >= WIDTH)
   {
      // break at the last space; the word after it goes to the next line
      int cut = lineLength - 1;
      while (cut > 0 && line[cut] != ' ')
         cut--;
      int rest = 0;
      if (cut > 0)
      {
         rest = lineLength - cut - 1;
         for (int i = 0; i < rest; i++)
            keep[i] = line[cut + 1 + i];
         lineLength = cut;
      }
      endLine();
      for (int i = 0; i < rest; i++)
         line[i] = keep[i];
      lineLength = rest;
      lastWasSpace = 0;
   }
   if (c == ' ' && lineLength == 0)
      return;
   line[lineLength] = c;
   lineLength++;
}

// a tag has ended: some start a new line, script and style hide their text
void endTag()
{
   tag[tagLength] = 0;
   if (same(tag, "script") == 1 || same(tag, "style") == 1)
      skipping = 1;
   if (same(tag, "/script") == 1 || same(tag, "/style") == 1)
      skipping = 0;
   if (skipping == 1)
      return;
   if (same(tag, "br") == 1 || same(tag, "br/") == 1 || same(tag, "li") == 1 || same(tag, "tr") == 1)
      endLine();
   if (same(tag, "p") == 1 || same(tag, "/p") == 1 || same(tag, "div") == 1 || same(tag, "/div") == 1 ||
       same(tag, "h1") == 1 || same(tag, "h2") == 1 || same(tag, "h3") == 1 || same(tag, "/h1") == 1 ||
       same(tag, "/h2") == 1 || same(tag, "/h3") == 1 || same(tag, "title") == 1 || same(tag, "/title") == 1 ||
       same(tag, "/ul") == 1 || same(tag, "/table") == 1 || same(tag, "hr") == 1)
   {
      if (lineLength > 0)
         endLine();
      endLine();
   }
   if (same(tag, "li") == 1)
   {
      put('-');
      put(' ');
   }
}

// an &...; code to its character
void endEntity()
{
   entity[entityLength] = 0;
   if (same(entity, "amp") == 1)
      put('&');
   else if (same(entity, "lt") == 1)
      put('<');
   else if (same(entity, "gt") == 1)
      put('>');
   else if (same(entity, "quot") == 1)
      put('"');
   else if (same(entity, "#39") == 1 || same(entity, "apos") == 1 || same(entity, "rsquo") == 1)
      put(39);
   else if (same(entity, "nbsp") == 1)
      put(' ');
   else if (entity[0] == '#')
   {
      // a number: the ASCII ones as they are, the others as '?'
      int n = 0;
      for (int i = 1; i < entityLength; i++)
         n = n * 10 + entity[i] - '0';
      if (n >= 32 && n < 127)
         put(n);
      else
         put('?');
   }
   else
      put('?');
}

// one byte of the answer
void take(int c)
{
   if (inHeaders == 1)
   {
      // the headers end at \r\n\r\n (or \n\n)
      if (c == 13)
         return;
      if (c == 10)
      {
         headerEnd++;
         if (headerEnd == 2)
            inHeaders = 0;
      }
      else
         headerEnd = 0;
      return;
   }
   if (inEntity == 1)
   {
      if (c == ';' || entityLength >= 8)
      {
         inEntity = 0;
         endEntity();
      }
      else
      {
         entity[entityLength] = c;
         entityLength++;
      }
      return;
   }
   if (inTag == 1)
   {
      if (c == '>')
      {
         inTag = 0;
         endTag();
      }
      else if (c == ' ' || c == 10 || c == 13 || c == 9)
      {
         // the name ends at the first space
         if (tagLength > 0)
            tagNameDone = 1;
      }
      else if (tagNameDone == 0 && tagLength < 10)
      {
         if (c >= 'A' && c <= 'Z')
            c = c + 32;
         tag[tagLength] = c;
         tagLength++;
      }
      return;
   }
   if (c == '<')
   {
      inTag = 1;
      tagLength = 0;
      tagNameDone = 0;
      return;
   }
   if (c == '&' && skipping == 0)
   {
      inEntity = 1;
      entityLength = 0;
      return;
   }
   if (c >= 128)
      return;   // UTF-8: the terminal shows ASCII only
   put(c);
}

int main()
{
   if (netReady() == 0)
   {
      printfln("no network: wifi on, then try again");
      return 1;
   }
   char *host = "example.com";
   char *path = "/";
   int port = 443;
   if (argc > 0)
      host = argstr(0);
   if (argc > 1)
      path = argstr(1);
   if (argc > 2)
      port = arg(2);
   int s;
   if (port == 443)
      s = netConnectTLS(host, 443);
   else
      s = netConnect(host, port);
   if (s < 0)
   {
      printfln("cannot connect to %s", host);
      return 1;
   }
   // HTTP/1.0: the server sends the page as it is (no chunks) and closes.
   // "\n" in a string is already the \r\n that ends an HTTP line.
   netPrint(s, "GET ");
   netPrint(s, path);
   netPrint(s, " HTTP/1.0\nHost: ");
   netPrint(s, host);
   netPrint(s, "\nUser-Agent: LiveScript\nConnection: close\n\n");
   int total = 0;
   int n = netRecv(s, buf, 512, 8000);
   while (n > 0)
   {
      for (int i = 0; i < n; i++)
         take(buf[i]);
      total = total + n;
      n = netRecv(s, buf, 512, 8000);
   }
   netClose(s);
   if (lineLength > 0)
      endLine();
   printfln("");
   printfln("(%d bytes from %s%s)", total, host, path);
   return 0;
}
