#pragma once
#include "Arduino.h"
#include <cstdio>
struct IPAddress {
  int b[4] = {0,0,0,0};
  IPAddress() {}
  IPAddress(int a, int c, int d, int e) { b[0]=a; b[1]=c; b[2]=d; b[3]=e; }
  bool fromString(const String& t) { int n = sscanf(t.c_str(), "%d.%d.%d.%d", &b[0],&b[1],&b[2],&b[3]);
    char rest[8]; int k = 0; if (n != 4) return false;
    if (sscanf(t.c_str(), "%*d.%*d.%*d.%*d%n", &k), k != (int)t.length()) return false;
    for (int v : b) if (v < 0 || v > 255) return false; (void)rest; return true; }
  String toString() const { char o[20]; snprintf(o, 20, "%d.%d.%d.%d", b[0],b[1],b[2],b[3]); return String(o); }
};
#define INADDR_NONE IPAddress()
