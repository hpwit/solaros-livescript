// livescript run blink.sc -- runs until Ctrl+C
int main()
{
   int n = 0;
   while (true)
   {
      printfln("tick %d at %d ms", n, millis());
      n = n + 1;
      delay(500);
   }
}
