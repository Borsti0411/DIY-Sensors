// Limits: crossing, hysteresis, missing readings, messages and JSON.
#include "../src/setup_portal.cpp"
#include "../src/outputs.cpp"
#include "../src/settings.cpp"
#include "../src/alarms.cpp"
#include "../src/wake_cycle.cpp"
#include <iostream>
const uint8_t fakeStart[4] asm("_binary_x509_crt_bundle_start") = {0};
const uint8_t fakeEnd[1] asm("_binary_x509_crt_bundle_end") = {0};
unsigned long fakeMillis = 0; SerialT Serial; EspT ESP; WiFiT WiFi; int fakeMqttState = 0;
int fakeHttpStatus = 200; std::string lastUrl, lastBody, lastMethod; std::vector<std::string> lastHeaders;
Hardware fakeHw; Hardware detectHardware() { return fakeHw; } Hardware& currentHardware() { return fakeHw; }
bool readContactOpen(const Hardware&) { return false; }
int fails = 0;
#define CHECK(c) do { if (!(c)) { std::cout << "FAIL line " << __LINE__ << ": " #c "\n"; fails++; } } while (0)
Report climate(float t, float h = 45, float p = -1, int co2 = -1) {
  Report r; r.wake = "measure"; r.hasClimate = true; r.temperature = t; r.humidity = h; r.pressure = p; r.co2 = co2; r.sensor = "X"; r.batteryMv = 3980;
  return r;
}
int main() {
  Settings s; s.portalLanguage = "de"; s.tempMin = "5"; s.tempMax = "26,5"; s.co2Max = "1200";
  float v;
  CHECK(parseLimit("26,5", v) && v == 26.5f); CHECK(!parseLimit("", v)); CHECK(!parseLimit("abc", v)); CHECK(parseLimit("-3", v) && v == -3);
  CHECK(!parseLimit("1-2", v)); CHECK(hasAnyLimit(s)); CHECK(!hasAnyLimit(Settings()));

  Alarms a = evaluateAlarms(climate(21), s, 0);
  CHECK(a.enabled && a.state == 0 && !a.changed && a.eventCount == 0);
  a = evaluateAlarms(climate(27), s, 0);                       // above 26.5
  CHECK(a.changed && a.eventCount == 1 && a.events[0].level == Level::High && a.events[0].limit == 26.5f);
  uint8_t st = a.state;
  a = evaluateAlarms(climate(26.3f), s, st);                  // inside the hysteresis: still high
  CHECK(!a.changed && levelOf(a.state, Quantity::Temperature) == Level::High);
  a = evaluateAlarms(climate(25.9f), s, st);                  // back below 26.0
  CHECK(a.changed && a.eventCount == 1 && a.events[0].level == Level::Ok);
  a = evaluateAlarms(climate(4), s, 0);
  CHECK(levelOf(a.state, Quantity::Temperature) == Level::Low);
  // CO2 limit without a CO2 reading: no alarm, no event; with reading: alarm
  a = evaluateAlarms(climate(21, 45, -1, -1), s, 0); CHECK(a.state == 0);
  a = evaluateAlarms(climate(21, 45, -1, 1500), s, 0); CHECK(levelOf(a.state, Quantity::Co2) == Level::High);
  // a missing reading keeps the previous state
  Report none; none.wake = "measure";
  a = evaluateAlarms(none, s, st); CHECK(a.state == st && !a.changed && a.eventCount == 0);
  // two events at once
  a = evaluateAlarms(climate(30, 45, -1, 2000), s, 0); CHECK(a.eventCount == 2);

  // messages
  Report r = climate(27.04f, 48, 1013.2f, 900); r.alarms = evaluateAlarms(r, s, 0);
  Message m = buildMessage(s, r);
  std::cout << "de: " << (m.icon + " " + m.text).s << "\n";
  CHECK(m.icon.s == "⚠️" && m.text.indexOf("Temperatur über 26,5 °C") == 0 && m.text.indexOf("1013 hPa") > 0);
  s.tempUnit = "f"; s.portalLanguage = "en";
  m = buildMessage(s, r); std::cout << "en/F: " << (m.icon + " " + m.text).s << "\n";
  CHECK(m.text.indexOf("Temperature above 79.7 °F") == 0 && m.text.indexOf("80.7 °F") > 0);
  Report back = climate(24); back.alarms = evaluateAlarms(back, s, r.alarms.state);
  m = buildMessage(s, back); std::cout << "back: " << (m.icon + " " + m.text).s << "\n";
  CHECK(m.icon.s == "🟢" && m.text.indexOf("Temperature back to normal") == 0);
  // JSON
  std::string j = reportJson(s, r).s; std::cout << j << "\n";
  CHECK(j.find("\"alarms\":[\"temp_high\"]") != std::string::npos && j.find("\"alarm_changed\":true") != std::string::npos);
  CHECK(j.find("\"temp_c\":27.04") != std::string::npos && j.find("\"temp_f\":80.67") != std::string::npos && j.find("\"pressure_hpa\":1013.2") != std::string::npos);
  Report plain = climate(27); plain.alarms = evaluateAlarms(plain, Settings(), 0);
  CHECK(reportJson(Settings(), plain).s.find("alarms") == std::string::npos);   // no limits, no alarm fields

  // webhooks with limits only notify on changes; MQTT always
  Hardware hw; hw.climate = ClimateSensor::SHT4x;
  WakeCycle measure{WakeReason::Measure, true}, retry{WakeReason::Retry, true};
  Settings hook = s; hook.output = "webhook"; Settings mq = s; mq.output = "mqtt";
  CHECK(!worthSending(measure, hw, hook, false) && worthSending(measure, hw, hook, true));
  CHECK(worthSending(measure, hw, mq, false) && worthSending(retry, hw, hook, false));
  Settings noLimits; noLimits.output = "webhook"; CHECK(worthSending(measure, hw, noLimits, false));
  Hardware batt; batt.battery = true; CHECK(worthSending(measure, batt, hook, false));   // battery monitor unaffected

  // portal validation
  settings = Settings(); apName = "X";
  server.args = {{"ssid","W"},{"output","mqtt"},{"mqhost","b"},{"mqport","1883"},{"topic","t"},{"name","N"},{"hb","6"},
                 {"tmin","30"},{"tmax","20"},{"hmax","120"},{"cmax","1200"},{"pmin","abc"}};
  Settings f; std::string err = readForm(f).s; std::cout << "errors: " << err << "\n";
  CHECK(err.find("lim_temp") != std::string::npos && err.find("lim_hum") != std::string::npos &&
        err.find("lim_press") != std::string::npos && err.find("lim_co2") == std::string::npos);
  server.args["tmin"] = "4,5"; server.args["tmax"] = "26"; server.args["hmax"] = ""; server.args["pmin"] = "";
  err = readForm(f).s; CHECK(err.empty() && f.tempMin.s == "4.5" && f.co2Max.s == "1200");

  std::cout << (fails ? "FAILED " : "all passed ") << fails << "\n";
  return fails;
}
