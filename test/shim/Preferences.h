#pragma once
#include "Arduino.h"
#include <map>
#include <string>
// In-memory stand-in for the ESP's NVS, shared by all Preferences objects.
inline std::map<std::string, std::string>& nvsStore() { static std::map<std::string, std::string> m; return m; }
class Preferences {
  std::string ns;
  std::string key(const char* k) const { return ns + "/" + k; }
  bool has(const char* k) const { return nvsStore().count(key(k)) > 0; }
 public:
  bool begin(const char* name, bool) { ns = name; return true; }
  void end() {}
  String getString(const char* k, const String& d) { return has(k) ? String(nvsStore()[key(k)]) : d; }
  uint16_t getUShort(const char* k, uint16_t d) { return has(k) ? (uint16_t)std::stoi(nvsStore()[key(k)]) : d; }
  bool getBool(const char* k, bool d) { return has(k) ? nvsStore()[key(k)] == "1" : d; }
  void putString(const char* k, const String& v) { nvsStore()[key(k)] = v.s; }
  void putUShort(const char* k, uint16_t v) { nvsStore()[key(k)] = std::to_string(v); }
  void putBool(const char* k, bool v) { nvsStore()[key(k)] = v ? "1" : "0"; }
};
