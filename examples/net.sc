// net.sc: the network from a script: the board's address, a ping, a web
// page over HTTP and over HTTPS. Turn Wi-Fi on first (wifi on).
uint8_t buf[257];

// GET / on socket s: the first bytes of the answer, then how many in all.
// "\n" in a string is already a carriage return and a line feed, the end of
// an HTTP line: "\r\n" would send a carriage return too many.
int get(int s, char *host)
{
   if (s < 0)
      return -1;
   netPrint(s, "GET / HTTP/1.1\nHost: ");
   netPrint(s, host);
   netPrint(s, "\nConnection: close\n\n");
   int total = 0;
   int n = netRecv(s, buf, 256, 5000);
   while (n > 0)
   {
      if (total == 0)
      {
         buf[n] = 0;
         printfln("%s", buf);
      }
      total = total + n;
      n = netRecv(s, buf, 256, 5000);
   }
   netClose(s);
   return total;
}

int main()
{
   if (netReady() == 0)
   {
      printfln("no network: wifi on, then try again");
      return 1;
   }
   printfln("address %s", netLocalIP());
   printfln("ping 8.8.8.8: %d ms", netPing("8.8.8.8", 2000));
   printfln("http: %d bytes", get(netConnect("one.one.one.one", 80), "one.one.one.one"));
   printfln("https: %d bytes", get(netConnectTLS("one.one.one.one", 443), "one.one.one.one"));
   return 0;
}
