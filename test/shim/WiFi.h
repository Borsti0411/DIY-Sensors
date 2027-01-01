#pragma once
#include "IPAddress.h"
typedef enum { WL_IDLE_STATUS=0, WL_NO_SSID_AVAIL=1, WL_CONNECTED=3, WL_CONNECT_FAILED=4, WL_DISCONNECTED=6 } wl_status_t;
#define WIFI_AP_STA 3
#define WIFI_AUTH_OPEN 0
struct WiFiT {
  wl_status_t nextStatus = WL_CONNECTED;
  int scanNetworks() { return 4; }
  String SSID(int i) { const char* n[] = {"FRITZ!Box 7590 XY", "Home-WiFi", "Nachbar's \"WLAN\"", "Home-WiFi"}; return String(n[i]); }
  int RSSI(int i) { int r[] = {-80, -52, -70, -60}; return r[i]; }
  int encryptionType(int i) { return i == 2 ? 0 : 3; }
  void scanDelete() {}
  String macAddress() { return String("AA:BB:CC:DD:7F:3A"); }
  void mode(int) {}
  void softAP(const char*, const char*) {}
  IPAddress softAPIP() { return IPAddress(192,168,4,1); }
  void config(IPAddress, IPAddress, IPAddress, IPAddress = IPAddress()) {}
  void begin(const char*, const char*) {}
  wl_status_t status() { return nextStatus; }
  IPAddress localIP() { return IPAddress(192,168,1,50); }
  int RSSI() { return -58; }
  void disconnect(bool) {}
  void softAPdisconnect(bool) {}
};
extern WiFiT WiFi;
struct WiFiClient {};
