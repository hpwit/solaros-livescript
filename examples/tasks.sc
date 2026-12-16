// tasks.sc: two of the script's functions on tasks of their own, one per
// core, adding to a counter under a lock; then a task that runs until
// stopTask(). Tasks may print and use the network; the screen, the keys and
// the touch screen are main()'s.
int counter;
int ticks;

void adder(int n)
{
   for (int i = 0; i < n; i++)
   {
      lock(0);
      counter = counter + 1;
      unlock(0);
   }
}

void ticker(int period)
{
   while (true)
   {
      ticks = ticks + 1;
      delay(period);
   }
}

int main()
{
   uint32_t t0 = millis();
   int a = startTaskOn(adder, 20000, 0, 1, 4096);   // core 0, priority 1, 4 KB of stack
   int b = startTaskOn(adder, 20000, 1, 1, 4096);   // core 1
   waitTask(a);
   waitTask(b);
   printfln("counter %d (40000) in %d ms", counter, millis() - t0);

   int t = startTask(ticker, 10);
   delay(500);
   stopTask(t);   // it ends at its next call of the host (here delay())
   printfln("the ticker ticked %d times in half a second", ticks);
   return 0;
}
