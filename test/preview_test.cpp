#include "../src/setup_portal.cpp"
#include "../src/outputs.cpp"
#include "../src/settings.cpp"
#include "../src/alarms.cpp"
#include <iostream>
const uint8_t fakeStart[4] asm("_binary_x509_crt_bundle_start") = {0};
const uint8_t fakeEnd[1] asm("_binary_x509_crt_bundle_end") = {0};
unsigned long fakeMillis = 0; SerialT Serial; EspT ESP; WiFiT WiFi; int fakeMqttState = 0;
int fakeHttpStatus = 200; std::string lastUrl, lastBody, lastMethod; std::vector<std::string> lastHeaders;
Hardware fakeHw; Hardware detectHardware() { return fakeHw; } Hardware& currentHardware() { return fakeHw; }
bool readContactOpen(const Hardware&) { return true; }
Report sensors(const Hardware& hw) { Report r; r.hasContact = hw.reed; r.open = true; r.batteryMv = 3981;
  if (hw.hasClimate()) { r.hasClimate = true; r.temperature = 21.5f; r.humidity = 45; r.sensor = "SHT4x"; } return r; }
int fails = 0;
#define CHECK(c) do { if (!(c)) { std::cout << "FAIL line " << __LINE__ << ": " #c "\n"; fails++; } } while (0)
int main() {
  readSensors = sensors; hardware.reed = true; hardware.battery = true;
  settings = Settings(); settings.deviceName = "Haustür"; settings.portalLanguage = "de";
  server.args = {{"lang","de"},{"output","webhook"},{"service","custom"},{"name","Haustür"},{"whmethod","POST"},{"whtype","json"},
                 {"whurl","https://x.de/h?d={device}&s={state}"},{"whheader","Authorization: Bearer abc"},
                 {"whbody","{\"t\":\"{message}\",\"v\":{battery_v},\"o\":{open}}"}};
  handlePreview(); std::string p = server.lastBody.s; std::cout << p << "\n";
  // the preview equals what deliver() really sends for the same form
  Settings s; readForm(s); Report r = sensors(hardware); r.wake = "reed"; deliver(s, r);
  CHECK(p.find("Haust\\u00fcr") == std::string::npos);          // UTF-8 passes through unescaped
  CHECK(p.find(jsonEscape(String(lastUrl)).s) != std::string::npos);
  CHECK(p.find(jsonEscape(String(lastBody)).s) != std::string::npos);
  CHECK(p.find("Bearer abc") != std::string::npos);                // typed header is shown
  // saved secrets are masked when the fields are left empty
  settings.customUrl = "https://secret.example/hook?key=SECRET1"; settings.customHeader = "X-Key: SECRET2";
  server.args["whurl"] = ""; server.args["whheader"] = "";
  handlePreview(); p = server.lastBody.s; std::cout << p << "\n";
  CHECK(p.find("SECRET1") == std::string::npos && p.find("SECRET2") == std::string::npos && p.find("X-Key") != std::string::npos);
  // GET has no body and no content type
  server.args["whmethod"] = "GET"; handlePreview(); p = server.lastBody.s;
  CHECK(p.find("\"body\":\"\"") != std::string::npos && p.find("\"contentType\":\"\"") != std::string::npos);
  // other services are never previewed (their URLs carry tokens)
  settings.telegramToken = "123:TOKEN"; server.args["service"] = "telegram"; handlePreview();
  CHECK(server.lastBody.s == "{}");
  server.args["output"] = "mqtt"; handlePreview(); CHECK(server.lastBody.s == "{}");
  std::cout << (fails ? "FAILED " : "all passed ") << fails << "\n";
  return fails;
}
