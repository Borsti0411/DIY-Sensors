#pragma once
#include "Arduino.h"
#include <map>
#include <functional>
enum { HTTP_GET, HTTP_POST };
struct WebServer {
  std::map<std::string, std::string> args; String lastBody; int lastCode = 0;
  WebServer(int) {}
  void on(const char*, int, std::function<void()>) {}
  void onNotFound(std::function<void()>) {}
  void begin() {} void stop() {} void handleClient() {}
  bool hasArg(const char* n) { return args.count(n); }
  String arg(const char* n) { return args.count(n) ? String(args[n]) : String(""); }
  void sendHeader(const char*, const String&, bool = false) {}
  void send(int code, const char*, const String& body) { lastCode = code; lastBody = body; }
  void send_P(int code, const char*, const char*, size_t) { lastCode = code; }
};
