// Run with livescript run blink.sc from any shell. Ctrl+C stops it.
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
