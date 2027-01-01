#pragma once
#include <string>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <cstdint>
#include <algorithm>
#include <cstdio>
class String {
 public:
  std::string s;
  String() {}
  String(const char* c) : s(c ? c : "") {}
  String(const std::string& x) : s(x) {}
  String(char c) : s(1, c) {}
  String(int v) : s(std::to_string(v)) {}
  String(long v) : s(std::to_string(v)) {}
  String(unsigned v) : s(std::to_string(v)) {}
  String(unsigned long v) : s(std::to_string(v)) {}
  String(uint16_t v) : s(std::to_string(v)) {}
  String(double v, int d) { char b[32]; snprintf(b, sizeof b, "%.*f", d, v); s = b; }
  unsigned length() const { return s.size(); }
  bool isEmpty() const { return s.empty(); }
  const char* c_str() const { return s.c_str(); }
  void reserve(unsigned n) { s.reserve(n); }
  void trim() { auto b = s.find_first_not_of(" \t\r\n"); auto e = s.find_last_not_of(" \t\r\n");
                s = b == std::string::npos ? "" : s.substr(b, e - b + 1); }
  long toInt() const { return atol(s.c_str()); }
  float toFloat() const { return (float)atof(s.c_str()); }
  int indexOf(char c, int from) const { auto p = s.find(c, from); return p == std::string::npos ? -1 : (int)p; }
  int indexOf(char c) const { auto p = s.find(c); return p == std::string::npos ? -1 : (int)p; }
  int indexOf(const String& x) const { auto p = s.find(x.s); return p == std::string::npos ? -1 : (int)p; }
  void replace(const char* a, const char* b) { size_t p = 0, la = strlen(a);
    while ((p = s.find(a, p)) != std::string::npos) { s.replace(p, la, b); p += strlen(b); } }
  String substring(unsigned from) const { return String(s.substr(std::min<size_t>(from, s.size()))); }
  String& operator+=(const String& o) { s += o.s; return *this; }
  String& operator+=(const char* o) { s += o; return *this; }
  String& operator+=(char c) { s += c; return *this; }
  bool operator==(const char* o) const { return s == o; }
  bool operator==(const String& o) const { return s == o.s; }
  bool startsWith(const char* p) const { return s.rfind(p, 0) == 0; }
  bool endsWith(const char* p) const { size_t n = strlen(p); return s.size() >= n && s.compare(s.size() - n, n, p) == 0; }
  void toLowerCase() { for (auto& c : s) c = tolower((unsigned char)c); }
  String substring(unsigned from, unsigned to) const { return String(s.substr(from, to > from ? to - from : 0)); }
  bool operator==(const std::string& o) const { return s == o; }
  char operator[](int i) const { return s[i]; }
  bool operator!=(const char* o) const { return s != o; }
  std::string::const_iterator begin() const { return s.begin(); }
  std::string::const_iterator end() const { return s.end(); }
};
inline String operator+(const String& a, const String& b) { return String(a.s + b.s); }
inline String operator+(const String& a, const char* b) { return String(a.s + b); }
inline String operator+(const char* a, const String& b) { return String(std::string(a) + b.s); }
#define constrain(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))
#define LED_BUILTIN 15
#define LOW 0
#define HIGH 1
#define OUTPUT 1
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
extern unsigned long fakeMillis;
inline unsigned long millis() { return fakeMillis += 50; }
inline void delay(unsigned long ms) { fakeMillis += ms; }
struct SerialT { void println(const String&) {} } ;
extern SerialT Serial;
struct EspT { bool restarted = false; void restart() { restarted = true; } };
extern EspT ESP;
