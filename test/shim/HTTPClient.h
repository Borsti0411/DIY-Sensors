#pragma once
#include "WiFi.h"
#include <vector>
extern int fakeHttpStatus; extern std::string lastUrl, lastBody, lastMethod; extern std::vector<std::string> lastHeaders;
struct HTTPClient {
  void setTimeout(int) {} void setConnectTimeout(int) {}
  bool begin(WiFiClient&, const String& url) { lastUrl = url.s; lastHeaders.clear(); return true; }
  void addHeader(const String& n, const String& v) { lastHeaders.push_back(n.s + ": " + v.s); }
  int GET() { lastMethod = "GET"; lastBody = ""; return fakeHttpStatus; }
  int sendRequest(const char* m, const String& body) { lastMethod = m; lastBody = body.s; return fakeHttpStatus; }
  void end() {}
};
