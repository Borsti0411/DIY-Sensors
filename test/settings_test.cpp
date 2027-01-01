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
bool readContactOpen(const Hardware&) { return false; }
int fails = 0;
#define CHECK(c) do { if (!(c)) { std::cout << "FAIL line " << __LINE__ << ": " #c "\n"; fails++; } } while (0)
int main() {
  // every field survives save + load, with a distinct value
  Settings a; int n = 0;
  for (size_t i = 0; i < SETTING_FIELD_COUNT; i++) {
    const SettingField& f = SETTING_FIELDS[i];
    if (f.text) a.*f.text = f.choices ? f.choices[1] : String("v") + String(n++);
    if (f.number) a.*f.number = f.min + 3;
    if (f.flag) a.*f.flag = true;
  }
  saveSettings(a); Settings b = loadSettings();
  for (size_t i = 0; i < SETTING_FIELD_COUNT; i++) {
    const SettingField& f = SETTING_FIELDS[i];
    if (f.text) CHECK((a.*f.text).s == (b.*f.text).s);
    if (f.number) CHECK(a.*f.number == b.*f.number);
    if (f.flag) CHECK(a.*f.flag == b.*f.flag);
  }
  // unique NVS keys (max 15 characters) and state keys
  for (size_t i = 0; i < SETTING_FIELD_COUNT; i++) {
    CHECK(strlen(SETTING_FIELDS[i].nvsKey) <= 15);
    for (size_t j = i + 1; j < SETTING_FIELD_COUNT; j++) {
      CHECK(strcmp(SETTING_FIELDS[i].nvsKey, SETTING_FIELDS[j].nvsKey) != 0);
      if (SETTING_FIELDS[i].stateKey && SETTING_FIELDS[j].stateKey) CHECK(strcmp(SETTING_FIELDS[i].stateKey, SETTING_FIELDS[j].stateKey) != 0);
    }
  }
  // state never contains secrets
  settings = b; apName = "X"; handleState(); std::string st = server.lastBody.s;
  for (size_t i = 0; i < SETTING_FIELD_COUNT; i++) {
    const SettingField& f = SETTING_FIELDS[i];
    if (f.kind == FieldKind::Secret || f.kind == FieldKind::Password) CHECK(st.find("\"" + (b.*f.text).s + "\"") == std::string::npos);
  }
  // an MQTT submission does not take over webhook fields; secrets: empty keeps, clear empties
  settings = Settings(); settings.telegramToken = "saved-token"; settings.mqttPassword = "oldpass";
  server.args = {{"lang","xx"},{"ssid"," WLAN "},{"output","mqtt"},{"mqhost","b"},{"mqport","99999"},{"topic","t"},{"name","N"},{"hb","6"},
                 {"tgtoken","stray"},{"mqpass",""}};
  Settings s; readForm(s);
  CHECK(s.portalLanguage.s == "en" && s.wifiSsid.s == "WLAN" && s.telegramToken.s == "saved-token");
  CHECK(s.mqttPort == 1883);                       // invalid port keeps the saved one
  CHECK(s.mqttPassword.s == "oldpass");            // empty password keeps
  server.args["clearmqpass"] = "1"; readForm(s); CHECK(s.mqttPassword.s == "");
  // webhook custom: choices and raw body
  server.args = {{"output","webhook"},{"service","custom"},{"whmethod","DELETE"},{"whtype","form"},{"whbody","  a={device}  "},{"whheart","1"}};
  readForm(s);
  CHECK(s.webhookService.s == "custom" && s.customMethod.s == "POST" && s.customType.s == "form" && s.customBody.s == "  a={device}  " && s.notifyHeartbeat);
  server.args["service"] = "bogus"; readForm(s); CHECK(s.webhookService.s == "telegram");
  std::cout << (fails ? "FAILED " : "all passed ") << fails << "\n";
  return fails;
}
