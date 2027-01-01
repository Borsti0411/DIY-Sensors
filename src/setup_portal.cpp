// SPDX-License-Identifier: CC-BY-NC-SA-4.0
// Copyright (c) 2027 Borsti0411 – https://github.com/Borsti0411/DIY-Sensors
//
// The setup wizard itself (page, texts in English and German, step logic) lives in
// portal/index.html and is embedded by tools/embed_portal.py. This file serves it
// and offers a small JSON API:
//
//   GET  /api/state      current settings (passwords only as "is set")
//   GET  /api/networks   Wi-Fi networks nearby (?rescan=1 scans again)
//   GET  /api/contact    current reed contact state, polled by the page for a live view
//   POST /api/test       validate the form and start a connection test (Wi-Fi, then MQTT
//                        login or a webhook test message)
//   GET  /api/result     result of the running test
//   POST /api/preview    the universal webhook request the form would send, rendered by
//                        the firmware itself with the current readings (saved secrets masked)
//   POST /api/save       validate and save, then restart
//
// Validation errors are returned as codes ("ssid", "ip", ...); the page shows the text.
#include "setup_portal.h"
#include "portal_page.h"
#include "outputs.h"
#include "hardware.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>

namespace {

WebServer server(80);
DNSServer dns;
Settings  settings;            // saved values, updated with what was last submitted
Report  (*readSensors)(const Hardware&) = nullptr;
Hardware  hardware;            // what was detected, shown on the page and used for the test
String    apName;
String    networksJson = "[]";
unsigned long lastActivity = 0;

enum class TestState { Idle, Pending, Done };
TestState testState = TestState::Idle;
String    testResultJson;


// ---------- JSON helpers ----------

void sendJson(const String& json) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}


// ---------- Pages and API ----------

void handlePage() {
  server.sendHeader("Content-Encoding", "gzip");
  server.send_P(200, "text/html", (const char*)PORTAL_PAGE_GZ, PORTAL_PAGE_GZ_LEN);
}

// What is connected, with current readings
// The SCD41 needs about 10 s per reading, so the page shows one taken when setup
// mode starts; the test message still measures again.
Report cachedReading;
bool   haveCachedReading = false;

Report pageReading() {
  if (!readSensors) return Report();
  if (!hardware.hasCo2()) return readSensors(hardware);
  if (!haveCachedReading) { cachedReading = readSensors(hardware); haveCachedReading = true; }
  return cachedReading;
}

String hardwareJson() {
  Report r = pageReading();
  return String("{\"reed\":") + (hardware.reed ? "true" : "false") +
         ",\"periodic\":" + (hardware.measuresPeriodically() ? "true" : "false") +
         ",\"open\":" + (r.open ? "true" : "false") +
         ",\"climate\":" + jsonEscape(climateSensorName(hardware.climate)) +
         ",\"temp\":" + (r.hasClimate ? String(r.temperature, 1) : String("null")) +
         ",\"humidity\":" + (r.hasClimate && r.humidity >= 0 ? String(r.humidity, 0) : String("-1")) +
         ",\"co2\":" + (r.hasClimate && r.co2 >= 0 ? String(r.co2) : String("-1")) +
         ",\"pressure\":" + (r.hasClimate && r.pressure >= 0 ? String(r.pressure, 0) : String("-1")) +
         // what the climate sensor can measure, for the limit fields
         ",\"hasHumidity\":" + (hardware.hasHumidity() ? "true" : "false") +
         ",\"hasPressure\":" + (hardware.hasPressure() ? "true" : "false") +
         ",\"hasCo2\":" + (hardware.hasCo2() ? "true" : "false") +
         ",\"battery\":" + (hardware.battery ? String(r.batteryMv) : String("-1")) + "}";
}

void handleContact() {
  if (!hardware.reed) { sendJson("{\"reed\":false}"); return; }
  sendJson(String("{\"reed\":true,\"open\":") + (readContactOpen(hardware) ? "true" : "false") + "}");
}

void handleState() {
  const Settings& s = settings;
  String json = "{";
  for (size_t i = 0; i < SETTING_FIELD_COUNT; i++) {
    const SettingField& f = SETTING_FIELDS[i];
    if (!f.stateKey) continue;
    json += jsonEscape(f.stateKey) + ":";
    switch (f.kind) {
      case FieldKind::Secret:
      case FieldKind::Password: json += (s.*f.text).length() ? "true" : "false"; break;   // secrets only as "set"
      case FieldKind::Number:   json += String(s.*f.number); break;
      case FieldKind::Flag:     json += s.*f.flag ? "true" : "false"; break;
      default:                  json += jsonEscape(s.*f.text); break;
    }
    json += ",";
  }
  json += "\"apName\":"          + jsonEscape(apName) + ",";
  json += "\"hardware\":"        + hardwareJson() + ",";
  json += "\"configured\":"      + String(s.isComplete() ? "true" : "false");
  json += "}";
  sendJson(json);
}

void scanNetworks() {
  int count = WiFi.scanNetworks();
  // strongest first, each name once
  String json = "[";
  String seen = "\n";
  for (int pass = 0; pass < count; pass++) {
    int best = -1;
    for (int i = 0; i < count; i++) {
      String ssid = WiFi.SSID(i);
      if (ssid.isEmpty() || seen.indexOf("\n" + ssid + "\n") >= 0) continue;
      if (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best)) best = i;
    }
    if (best < 0) break;
    String ssid = WiFi.SSID(best);
    seen += ssid + "\n";
    if (json.length() > 1) json += ",";
    json += "{\"ssid\":" + jsonEscape(ssid) + ",\"rssi\":" + String(WiFi.RSSI(best)) +
            ",\"secure\":" + String(WiFi.encryptionType(best) == WIFI_AUTH_OPEN ? "false" : "true") + "}";
  }
  networksJson = json + "]";
  WiFi.scanDelete();
}

void handleNetworks() {
  if (server.hasArg("rescan")) scanNetworks();
  sendJson(networksJson);
}


// ---------- Validation ----------

bool isValidIp(const String& text) {
  IPAddress ip;
  return ip.fromString(text);
}

// MQTT client IDs: letters, digits, - and _. Webhooks: any text without control characters.
// Any text without control characters; up to 32 characters (64 bytes in UTF-8).
// For MQTT the client ID is derived from it (see mqttClientId()).
bool isValidName(const String& text) {
  if (text.isEmpty() || text.length() > 64) return false;
  for (char c : text) if ((unsigned char)c < 0x20) return false;
  return true;
}

bool isValidTelegramToken(const String& token) {      // e.g. 123456789:AAH...
  int colon = token.indexOf(':');
  if (colon < 1 || token.length() - colon - 1 < 30) return false;
  for (int i = 0; i < colon; i++) if (!isdigit((unsigned char)token[i])) return false;
  return true;
}

bool isHttpUrl(const String& url) {
  return (url.startsWith("http://") || url.startsWith("https://")) && url.length() > 10 && url.length() <= 300;
}

bool isAlnum(const String& text, unsigned length) {   // Pushover tokens and keys: 30 letters/digits
  if (text.length() != length) return false;
  for (char c : text) if (!isalnum((unsigned char)c)) return false;
  return true;
}

bool isValidNtfyTopic(const String& topic) {
  if (topic.isEmpty() || topic.length() > 64) return false;
  for (char c : topic) if (!isalnum((unsigned char)c) && c != '-' && c != '_') return false;
  return true;
}

bool isValidHeader(const String& header) {           // "Name: value"
  int colon = header.indexOf(':');
  if (colon < 1 || header.length() > 300) return false;
  for (int i = 0; i < colon; i++) {
    char c = header[i];
    if (!isalnum((unsigned char)c) && c != '-' && c != '_') return false;
  }
  for (char c : header) if ((unsigned char)c < 0x20) return false;
  return true;
}

bool isValidChatId(const String& id) {               // numeric ID, or @channelname
  if (id.isEmpty() || id.length() > 64) return false;
  if (id[0] == '@') return id.length() > 1;
  for (int i = 0; i < (int)id.length(); i++) {
    if (!isdigit((unsigned char)id[i]) && !(i == 0 && id[i] == '-')) return false;
  }
  return true;
}

String trimmedArg(const char* name) {
  String value = server.arg(name);
  value.trim();
  return value;
}

// Takes one field of the form over into `s`, as its table entry says (settings.h).
void takeField(const SettingField& f, Settings& s) {
  const String raw = server.arg(f.formKey);
  String trimmed = raw;
  trimmed.trim();
  switch (f.kind) {
    case FieldKind::Text:   s.*f.text = trimmed; break;
    case FieldKind::Raw:    s.*f.text = raw; break;
    case FieldKind::Secret:
    case FieldKind::Password: {
      const String& v = f.kind == FieldKind::Secret ? trimmed : raw;
      if (f.clearKey && server.hasArg(f.clearKey)) s.*f.text = "";
      else if (v.length()) s.*f.text = v;           // empty = keep the saved value
      break;
    }
    case FieldKind::Choice:
      s.*f.text = f.choices[0];
      for (const char* const* c = f.choices; *c; c++) if (raw == *c) s.*f.text = *c;
      break;
    case FieldKind::Number: {
      long v = trimmed.toInt();
      if (trimmed.length() && v >= f.min && v <= f.max) s.*f.number = v;   // invalid = keep
      break;
    }
    case FieldKind::Flag:   s.*f.flag = server.hasArg(f.formKey); break;
  }
}

// Does this submission set fields of `group`? Only the chosen destination and
// service are taken over, so stray input for another one is not saved unchecked.
bool groupTakesPart(FieldGroup group, const Settings& s) {
  switch (group) {
    case FieldGroup::Common:   return true;
    case FieldGroup::Mqtt:     return s.usesMqtt();
    case FieldGroup::Webhook:  return !s.usesMqtt();
    case FieldGroup::Telegram: return !s.usesMqtt() && s.webhookService == "telegram";
    case FieldGroup::Discord:  return !s.usesMqtt() && s.webhookService == "discord";
    case FieldGroup::Pushover: return !s.usesMqtt() && s.webhookService == "pushover";
    case FieldGroup::Ntfy:     return !s.usesMqtt() && s.webhookService == "ntfy";
    case FieldGroup::Custom:   return !s.usesMqtt() && s.webhookService == "custom";
    default:                   return false;
  }
}

// Reads the submitted form into `s` (starting from the saved values) and
// returns the error codes as a JSON array, or "" if everything is valid.
String readForm(Settings& s) {
  s = settings;
  // three passes: common fields (incl. destination), destination, then the chosen service
  auto pass = [](FieldGroup g) { return g == FieldGroup::Common ? 0 : (g == FieldGroup::Mqtt || g == FieldGroup::Webhook) ? 1 : 2; };
  for (int p = 0; p < 3; p++)
    for (size_t i = 0; i < SETTING_FIELD_COUNT; i++) {
      const SettingField& f = SETTING_FIELDS[i];
      if (f.formKey && pass(f.group) == p && groupTakesPart(f.group, s)) takeField(f, s);
    }
  long hours = server.arg("hb").toInt();
  long minutes = server.hasArg("measmin") ? server.arg("measmin").toInt() : s.measureMinutes;
  long port = server.arg("mqport").toInt();
  String newApPassword = server.arg("appass");

  String errors;
  auto fail = [&](const char* code) { errors += String(errors.length() ? "," : "") + "\"" + code + "\""; };
  if (s.wifiSsid.isEmpty() || s.wifiSsid.length() > 32)               fail("ssid");
  if (s.wifiPassword.length() > 0 && s.wifiPassword.length() < 8)      fail("wifi_password");
  if (s.usesStaticIp()) {
    if (!isValidIp(s.staticIp)) fail("ip");
    if (!isValidIp(s.gateway))  fail("gateway");
    if (!isValidIp(s.subnet))   fail("subnet");
  }
  if (s.usesMqtt()) {
    if (s.mqttServer.isEmpty())                                        fail("server");
    if (port < 1 || port > 65535)                                      fail("port");
    if (s.mqttTopic.isEmpty() || s.mqttTopic.length() > 100 ||
        s.mqttTopic.indexOf('#') >= 0 || s.mqttTopic.indexOf('+') >= 0) fail("topic");
  } else if (s.webhookService == "telegram") {
    if (!isValidTelegramToken(s.telegramToken))                        fail("tg_token");
    if (!isValidChatId(s.telegramChatId))                              fail("tg_chat");
  } else if (s.webhookService == "discord") {
    if (!(s.discordUrl.startsWith("https://discord.com/api/webhooks/") ||
          s.discordUrl.startsWith("https://discordapp.com/api/webhooks/")))  fail("dc_url");
  } else if (s.webhookService == "pushover") {
    if (!isAlnum(s.pushoverToken, 30))                                 fail("po_token");
    if (!isAlnum(s.pushoverUser, 30))                                  fail("po_user");
  } else if (s.webhookService == "ntfy") {
    if (!isHttpUrl(s.ntfyServer))                                      fail("ntfy_server");
    if (!isValidNtfyTopic(s.ntfyTopic))                                fail("ntfy_topic");
  } else {
    if (!isHttpUrl(s.customUrl))                                       fail("wh_url");
    if (s.customHeader.length() && !isValidHeader(s.customHeader))     fail("wh_header");
    if (s.customBody.length() > 1000)                                  fail("wh_body");
  }
  if (!isValidName(s.deviceName))                                      fail("name");
  if (hours < 1 || hours > 168)                                        fail("heartbeat");
  if (minutes < 5 || minutes > 1440)                                   fail("measure");
  // limits: empty or a number in the sensor's range, lower below upper; stored with "." as decimal point
  struct LimitCheck { String* min; String* max; float lo, hi; const char* code; };
  LimitCheck checks[] = {{&s.tempMin, &s.tempMax, -40, 125, "lim_temp"}, {&s.humMin, &s.humMax, 0, 100, "lim_hum"},
                         {&s.pressMin, &s.pressMax, 300, 1100, "lim_press"}, {&s.co2Min, &s.co2Max, 0, 40000, "lim_co2"}};
  for (LimitCheck& c : checks) {
    float lo = 0, hi = 0;
    c.min->trim(); c.max->trim();
    c.min->replace(",", "."); c.max->replace(",", ".");
    bool hasLo = parseLimit(*c.min, lo), hasHi = parseLimit(*c.max, hi);
    bool ok = (c.min->isEmpty() || (hasLo && lo >= c.lo && lo <= c.hi)) &&
              (c.max->isEmpty() || (hasHi && hi >= c.lo && hi <= c.hi)) && !(hasLo && hasHi && lo >= hi);
    if (!ok) fail(c.code);
  }
  if (newApPassword.length()) {
    if (newApPassword.length() < 8 || newApPassword.length() > 63)     fail("ap_password");
    else s.portalPassword = newApPassword;
  }
  return errors.length() ? "[" + errors + "]" : "";
}

void handleSave() {
  Settings s;
  String errors = readForm(s);
  if (errors.length()) { sendJson("{\"errors\":" + errors + "}"); return; }
  saveSettings(s);
  sendJson("{\"saved\":true}");
  delay(1000);                               // let the answer reach the phone
  ESP.restart();
}

void handlePreview() {
  Settings s;
  readForm(s);                               // errors do not matter for a preview
  if (s.usesMqtt() || s.webhookService != "custom") { sendJson("{}"); return; }   // only the universal webhook
  // saved secrets stay hidden: the page only learns that they are set
  const String masked = "\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2";   // •••
  if (trimmedArg("whurl").isEmpty()) s.customUrl = s.customUrl.length() ? masked : String("https://example.com/hook");
  if (trimmedArg("whheader").isEmpty() && s.customHeader.length()) {
    int colon = s.customHeader.indexOf(':');
    s.customHeader = (colon > 0 ? s.customHeader.substring(0, colon) : String("Header")) + ": " + masked;
  }
  Report sample = pageReading();
  sample.wake = hardware.reed ? "reed" : hardware.measuresPeriodically() ? "measure" : "heartbeat";
  sample.alarms = evaluateAlarms(sample, s, 0);   // shows a limit event if the current values are outside
  Request req = renderRequest(s, sample);
  bool get = req.method == "GET";
  sendJson("{\"method\":" + jsonEscape(req.method) + ",\"url\":" + jsonEscape(req.url) +
           ",\"contentType\":" + jsonEscape(get ? String("") : req.contentType) +
           ",\"header\":" + jsonEscape(req.headerName.length() ? req.headerName + ": " + req.headerValue : String("")) +
           ",\"body\":" + jsonEscape(get ? String("") : req.body) + "}");
}

void handleTest() {
  Settings s;
  String errors = readForm(s);
  if (errors.length()) { sendJson("{\"errors\":" + errors + "}"); return; }
  settings = s;                              // test exactly what was submitted
  testState = TestState::Pending;            // runs in the main loop, see runPendingTest()
  sendJson("{\"started\":true}");
}

void handleResult() {
  if (testState == TestState::Done) sendJson(testResultJson);
  else sendJson(testState == TestState::Pending ? "{\"state\":\"pending\"}" : "{\"state\":\"idle\"}");
}


// ---------- Connection test ----------

// Connects to the entered Wi-Fi while the setup access point stays up, then
// checks the MQTT login (sends nothing) or sends a webhook test message.
void runPendingTest() {
  if (testState != TestState::Pending) return;

  if (settings.usesStaticIp()) {
    IPAddress ip, gateway, subnet;
    ip.fromString(settings.staticIp);
    gateway.fromString(settings.gateway);
    subnet.fromString(settings.subnet);
    WiFi.config(ip, gateway, subnet, gateway);
  } else {
    WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE);   // back to DHCP
  }
  WiFi.begin(settings.wifiSsid.c_str(), settings.wifiPassword.c_str());

  unsigned long start = millis();
  wl_status_t status = WiFi.status();
  while (millis() - start < 15000) {
    status = WiFi.status();
    if (status == WL_CONNECTED || status == WL_CONNECT_FAILED || status == WL_NO_SSID_AVAIL) break;
    delay(100);
    server.handleClient();                   // keep answering the page's polling
    dns.processNextRequest();
  }

  String wifi = status == WL_CONNECTED ? "ok"
              : status == WL_NO_SSID_AVAIL ? "not_found"
              : status == WL_CONNECT_FAILED ? "refused" : "timeout";
  String result = "skipped";
  int code = 0;
  String ip;
  int rssi = 0;

  if (status == WL_CONNECTED) {
    ip = WiFi.localIP().toString();
    rssi = WiFi.RSSI();
    Report sample = readSensors ? readSensors(hardware) : Report();
    sample.alarms = evaluateAlarms(sample, settings, 0);
    Delivery d = deliverTest(settings, sample);   // MQTT: login only; webhooks: send a test message
    result = d.ok ? "ok" : d.problem;
    code = d.code;
  }
  WiFi.disconnect(false);                    // leave the setup access point running

  testResultJson = "{\"state\":\"done\",\"wifi\":\"" + wifi + "\",\"ip\":" + jsonEscape(ip) +
                   ",\"rssi\":" + String(rssi) + ",\"output\":\"" + settings.output + "\",\"service\":\"" +
                   settings.webhookService + "\",\"result\":\"" + result + "\",\"code\":" + String(code) + "}";
  testState = TestState::Done;
  lastActivity = millis();
}


// ---------- Captive portal ----------

// Any unknown address (phones probe for internet access) leads to the wizard,
// so the setup page opens by itself after connecting.
void handleCaptive() {
  server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
  server.send(302, "text/plain", "");
}

}  // namespace


void runSetupPortal(const Settings& current, int timeoutMinutes, Report (*sensors)(const Hardware&)) {
  settings = current;
  readSensors = sensors;
  hardware = currentHardware();

  String mac = WiFi.macAddress();           // AA:BB:CC:DD:EE:FF
  mac.replace(":", "");
  apName = "DIY-Sensor-" + mac.substring(8);

  WiFi.mode(WIFI_AP_STA);
  scanNetworks();
  WiFi.softAP(apName.c_str(), settings.portalPassword.c_str());
  dns.start(53, "*", WiFi.softAPIP());

  auto touch = [](void (*handler)()) { return [handler]() { lastActivity = millis(); handler(); }; };
  server.on("/", HTTP_GET, touch(handlePage));
  server.on("/api/state", HTTP_GET, touch(handleState));
  server.on("/api/networks", HTTP_GET, touch(handleNetworks));
  server.on("/api/contact", HTTP_GET, handleContact);   // polled constantly, does not count as use
  server.on("/api/test", HTTP_POST, touch(handleTest));
  server.on("/api/result", HTTP_GET, touch(handleResult));
  server.on("/api/save", HTTP_POST, touch(handleSave));
  server.on("/api/preview", HTTP_POST, touch(handlePreview));
  server.onNotFound(touch(handleCaptive));
  server.begin();
  pageReading();                            // slow sensors: measure now, while the phone connects

  Serial.println("Setup mode: connect to Wi-Fi '" + apName + "' (password '" + settings.portalPassword +
                 "') and open http://" + WiFi.softAPIP().toString());

  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);           // LED on (active low) while in setup mode

  lastActivity = millis();
  while (millis() - lastActivity < (unsigned long)timeoutMinutes * 60000UL) {
    dns.processNextRequest();
    server.handleClient();
    runPendingTest();
    delay(2);
  }

  server.stop();
  dns.stop();
  WiFi.softAPdisconnect(true);
  digitalWrite(LED_BUILTIN, HIGH);          // LED off
}
