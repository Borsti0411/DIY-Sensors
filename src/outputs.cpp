// SPDX-License-Identifier: CC-BY-NC-SA-4.0
// Copyright (c) 2027 Borsti0411 – https://github.com/Borsti0411/DIY-Sensors
#include "outputs.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <PubSubClient.h>

// Root certificates (Mozilla list) built into the ESP-IDF mbedTLS library.
// Used to verify HTTPS servers such as api.telegram.org or discord.com.
extern const uint8_t certBundleStart[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t certBundleEnd[]   asm("_binary_x509_crt_bundle_end");

namespace {

const int HTTP_TIMEOUT_MS = 8000;

// ---------- Text building blocks ----------

struct Message {
  String icon;    // emoji
  String text;    // without the device name, e.g. "opened · 🔋 3.98 V"
};

bool isWake(const Report& r, const char* reason) { return strcmp(r.wake, reason) == 0; }

String batteryVolts(const Report& r, bool decimalComma) {
  if (r.batteryMv <= 0) return "";
  char buf[12];
  snprintf(buf, sizeof(buf), "%.2f", r.batteryMv / 1000.0);
  String v = buf;
  if (decimalComma) v.replace(".", ",");
  return v;
}

String stateText(const Settings& s, const Report& r) {
  const bool de = s.portalLanguage == "de";
  if (!r.hasContact) return "";
  return r.open ? (de ? "geöffnet" : "opened") : (de ? "geschlossen" : "closed");
}

String number(float value, int decimals, bool decimalComma) {
  String v = String(value, decimals);
  if (decimalComma) v.replace(".", ",");
  return v;
}

bool fahrenheit(const Settings& s) { return s.tempUnit == "f"; }
float toUnit(const Settings& s, float celsius) { return fahrenheit(s) ? celsius * 9.0f / 5.0f + 32.0f : celsius; }
const char* unitText(const Settings& s) { return fahrenheit(s) ? "°F" : "°C"; }

// A value with its unit, as shown in messages: "21,5 °C", "45 %", "1013 hPa", "850 ppm"
String valueText(const Settings& s, Quantity q, float v, bool de) {
  switch (q) {
    case Quantity::Temperature: return number(toUnit(s, v), 1, de) + " " + unitText(s);
    case Quantity::Humidity:    return number(v, 0, de) + " %";
    case Quantity::Pressure:    return number(v, 0, de) + " hPa";
    default:                    return String((int)v) + " ppm";
  }
}

// "🌡 21,5 °C · 💧 45 % · 1013 hPa · CO₂ 850 ppm", values the sensor cannot measure are left out
String climateText(const Settings& s, const Report& r, bool de) {
  if (!r.hasClimate) return "";
  String text = "🌡 " + valueText(s, Quantity::Temperature, r.temperature, de);
  if (r.humidity >= 0) text += " · 💧 " + valueText(s, Quantity::Humidity, r.humidity, de);
  if (r.pressure >= 0) text += " · " + valueText(s, Quantity::Pressure, r.pressure, de);
  if (r.co2 >= 0) text += " · CO₂ " + valueText(s, Quantity::Co2, r.co2, de);
  return text;
}

// "Temperatur über 26 °C", "CO₂ wieder normal"
String alarmText(const Settings& s, const AlarmEvent& e, bool de) {
  const char* names[2][QUANTITY_COUNT] = {{"Temperature", "Humidity", "Pressure", "CO₂"},
                                          {"Temperatur", "Luftfeuchte", "Luftdruck", "CO₂"}};
  String name = names[de ? 1 : 0][(int)e.quantity];
  if (e.level == Level::Ok) return name + (de ? " wieder normal" : " back to normal");
  return name + (e.level == Level::High ? (de ? " über " : " above ") : (de ? " unter " : " below ")) +
         valueText(s, e.quantity, e.limit, de);
}

String alarmsText(const Settings& s, const Report& r, bool de) {
  String text;
  for (int i = 0; i < r.alarms.eventCount; i++) text += (text.length() ? " · " : "") + alarmText(s, r.alarms.events[i], de);
  return text;
}

// Active alarms as keys, e.g. "temp_high,co2_high"
String activeAlarms(const Report& r) {
  String keys;
  for (int i = 0; i < QUANTITY_COUNT; i++) {
    Level l = levelOf(r.alarms.state, (Quantity)i);
    if (l == Level::Ok) continue;
    keys += String(keys.length() ? "," : "") + quantityKey((Quantity)i) + (l == Level::High ? "_high" : "_low");
  }
  return keys;
}

// Human-readable message in the language chosen in setup.
Message buildMessage(const Settings& s, const Report& r) {
  const bool de = s.portalLanguage == "de";
  Message m;
  auto add = [&](const String& part) { if (part.length()) m.text += (m.text.length() ? " · " : "") + part; };
  const bool contactEvent = r.hasContact && (isWake(r, "reed") || isWake(r, "reset") || isWake(r, "retry"));
  if (isWake(r, "test")) {
    m.icon = "✅";
    add(de ? "Testnachricht – dein DIY-Sensor ist eingerichtet" : "Test message – your DIY-Sensor is set up");
    if (r.hasContact) add(stateText(s, r));
  } else if (contactEvent) {
    m.icon = r.open ? "🔓" : "🔒";
    add(stateText(s, r));
    add(alarmsText(s, r, de));
  } else if (r.alarms.eventCount) {                 // a limit was crossed (or is fine again)
    bool alarm = false;
    for (int i = 0; i < r.alarms.eventCount; i++) alarm |= r.alarms.events[i].level != Level::Ok;
    m.icon = alarm ? "⚠️" : "🟢";
    add(alarmsText(s, r, de));
  } else if (r.hasClimate) {                         // measurement, contact state goes after the values
    m.icon = "🌡";
  } else if (isWake(r, "measure") && r.batteryMv >= 0) {   // battery monitor on its own
    m.icon = "🔋";
  } else {                                           // heartbeat
    m.icon = "💚";
    add(String(de ? "aktiv" : "active") +
        (r.hasContact ? (r.open ? (de ? ", aktuell offen" : ", currently open") : (de ? ", aktuell geschlossen" : ", currently closed")) : ""));
  }
  String climate = climateText(s, r, de);
  if (m.icon == "🌡" && climate.startsWith("🌡 ")) climate = climate.substring(strlen("🌡 "));   // icon already in front
  add(climate);
  if (m.icon == "🌡" && r.hasContact)
    add(r.open ? (de ? "🔓 offen" : "🔓 open") : (de ? "🔒 geschlossen" : "🔒 closed"));
  String volts = batteryVolts(r, de);
  if (volts.length()) add((m.icon == "🔋" ? "" : "🔋 ") + volts + " V");
  return m;
}

String fullText(const Settings& s, const Report& r) {       // "🔓 Haustür: geöffnet · 🔋 3,98 V"
  Message m = buildMessage(s, r);
  return m.icon + " " + s.deviceName + ": " + m.text;
}

String htmlEscape(const String& text) {
  String out;
  for (char c : text) {
    if (c == '&') out += "&amp;"; else if (c == '<') out += "&lt;"; else if (c == '>') out += "&gt;"; else out += c;
  }
  return out;
}

String urlEncode(const String& text) {
  String out;
  const char* hex = "0123456789ABCDEF";
  for (char ch : text) {
    unsigned char c = ch;
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += (char)c;
    } else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 15];
    }
  }
  return out;
}

String reportJson(const Settings& s, const Report& r) {
  String json = "{";
  json += "\"device\":"   + jsonEscape(s.deviceName) + ",";
  if (r.hasContact) {
    json += "\"state\":\""  + String(r.open ? "open" : "closed") + "\",";
    json += "\"open\":"     + String(r.open ? "true" : "false") + ",";
  }
  if (r.hasClimate) {
    json += "\"temp_c\":"   + String(r.temperature, 2) + ",";
    json += "\"humidity\":" + (r.humidity >= 0 ? String(r.humidity, 1) : String("-1")) + ",";
    if (fahrenheit(s)) json += "\"temp_f\":" + String(toUnit(s, r.temperature), 2) + ",";
    if (r.pressure >= 0) json += "\"pressure_hpa\":" + String(r.pressure, 1) + ",";
    if (r.co2 >= 0) json += "\"co2_ppm\":" + String(r.co2) + ",";
    json += "\"sensor\":\"" + String(r.sensor) + "\",";
  }
  if (r.alarms.enabled) {
    String keys = activeAlarms(r), list;
    int start = 0;
    while (start < (int)keys.length()) {
      int comma = keys.indexOf(',', start);
      if (comma < 0) comma = keys.length();
      list += String(list.length() ? "," : "") + "\"" + keys.substring(start, comma) + "\"";
      start = comma + 1;
    }
    json += "\"alarms\":[" + list + "],";
    json += "\"alarm_changed\":" + String(r.alarms.changed ? "true" : "false") + ",";
  }
  json += "\"bat_mv\":"   + String(r.batteryMv) + ",";
  json += "\"rssi\":"     + String(WiFi.RSSI()) + ",";
  json += "\"wake\":\""   + String(r.wake) + "\",";
  json += "\"boot\":"     + String(r.boot) + ",";
  json += "\"awake_ms\":" + String(millis());
  json += "}";
  return json;
}


// ---------- Templates for the universal webhook ----------

enum class Escape { None, Json, Url };

String escapeFor(const String& value, Escape mode) {
  if (mode == Escape::Url) return urlEncode(value);
  if (mode == Escape::Json) {
    String quoted = jsonEscape(value);
    return quoted.substring(1, quoted.length() - 1);          // without the surrounding quotes
  }
  return value;
}

// Replaces {device}, {state}, ... in `tpl`. See the README for the list.
String fillTemplate(const String& tpl, const Settings& s, const Report& r, Escape mode) {
  struct Var { const char* name; String value; };
  const Var vars[] = {
    {"device",     s.deviceName},
    {"state",      r.hasContact ? (r.open ? "open" : "closed") : "none"},
    {"state_text", stateText(s, r)},
    {"open",       r.hasContact ? (r.open ? "true" : "false") : "null"},
    {"temp_c",     r.hasClimate ? String(r.temperature, 2) : String("null")},
    {"humidity",   r.hasClimate && r.humidity >= 0 ? String(r.humidity, 1) : String("-1")},
    {"co2",        r.hasClimate && r.co2 >= 0 ? String(r.co2) : String("-1")},
    {"temp_f",     r.hasClimate ? String(r.temperature * 9.0f / 5.0f + 32.0f, 2) : String("null")},
    {"temp",       r.hasClimate ? String(toUnit(s, r.temperature), 2) : String("null")},
    {"unit",       unitText(s)},
    {"pressure",   r.hasClimate && r.pressure >= 0 ? String(r.pressure, 1) : String("-1")},
    {"alarms",     activeAlarms(r)},
    {"alarm_text", alarmsText(s, r, s.portalLanguage == "de")},
    {"sensor",     r.sensor},
    {"message",    fullText(s, r)},
    {"battery_mv", String(r.batteryMv)},
    {"battery_v",  r.batteryMv > 0 ? batteryVolts(r, false) : String("-1")},
    {"rssi",       String(WiFi.RSSI())},
    {"wake",       r.wake},
    {"boot",       String(r.boot)},
  };
  String out;
  int i = 0;
  while (i < (int)tpl.length()) {
    if (tpl[i] == '{') {
      int end = tpl.indexOf('}', i + 1);
      if (end > i) {
        String key = tpl.substring(i + 1, end);
        bool found = false;
        for (const Var& v : vars) {
          if (key == v.name) { out += escapeFor(v.value, mode); found = true; break; }
        }
        if (found) { i = end + 1; continue; }
      }
    }
    out += tpl[i++];
  }
  return out;
}

String defaultBody(const Settings& s, const Report& r) {
  if (s.customType == "form") {
    String body = "device=" + urlEncode(s.deviceName);
    if (r.hasContact) body += "&state=" + String(r.open ? "open" : "closed");
    if (r.hasClimate) body += "&temp_c=" + String(r.temperature, 2) + "&humidity=" + (r.humidity >= 0 ? String(r.humidity, 1) : String("-1"));
    if (r.hasClimate && r.pressure >= 0) body += "&pressure=" + String(r.pressure, 1);
    if (r.hasClimate && r.co2 >= 0) body += "&co2=" + String(r.co2);
    if (r.alarms.enabled) body += "&alarms=" + urlEncode(activeAlarms(r));
    return body + "&battery_mv=" + String(r.batteryMv) + "&wake=" + String(r.wake) + "&boot=" + String(r.boot);
  }
  if (s.customType == "text") return fullText(s, r);
  return reportJson(s, r);
}


// ---------- HTTP ----------

// Sorts HTTP failures into codes the setup page explains.
String problemFor(const Settings& s, int status) {
  const String& svc = s.webhookService;
  if (status < 0) return "unreachable";
  if (svc == "telegram" && (status == 401 || status == 404)) return "token";
  if (svc == "telegram" && (status == 400 || status == 403)) return "chat";
  if (svc == "pushover" && (status == 400 || status == 401)) return "credentials";
  if (status == 404) return "url";
  if (status == 401 || status == 403) return "auth";
  return "other";
}

Delivery send(const Settings& s, const Request& req) {
  WiFiClientSecure secureClient;
  WiFiClient plainClient;
  HTTPClient http;
  http.setTimeout(HTTP_TIMEOUT_MS);
  http.setConnectTimeout(HTTP_TIMEOUT_MS);

  bool started;
  if (req.url.startsWith("https://")) {
    secureClient.setCACertBundle(certBundleStart, certBundleEnd - certBundleStart);
    started = http.begin(secureClient, req.url);
  } else {
    started = http.begin(plainClient, req.url);
  }
  if (!started) return {false, -1, "url"};

  if (req.method != "GET") http.addHeader("Content-Type", req.contentType);
  if (req.headerName.length()) http.addHeader(req.headerName, req.headerValue);
  int status = req.method == "GET" ? http.GET() : http.sendRequest(req.method.c_str(), req.body);
  http.end();

  bool ok = status >= 200 && status < 300;
  return {ok, status, ok ? "" : problemFor(s, status)};
}

Request buildRequest(const Settings& s, const Report& r) {
  Request req;
  const String& svc = s.webhookService;
  Message m = buildMessage(s, r);

  if (svc == "telegram") {
    // A bot cannot change its sender name per message, so the device name leads in bold.
    req.url = "https://api.telegram.org/bot" + s.telegramToken + "/sendMessage";
    String text = m.icon + " <b>" + htmlEscape(s.deviceName) + "</b>: " + htmlEscape(m.text);
    req.body = "{\"chat_id\":" + jsonEscape(s.telegramChatId) + ",\"text\":" + jsonEscape(text) +
               ",\"parse_mode\":\"HTML\"}";
  } else if (svc == "discord") {
    // The device name is the sender. Discord refuses names containing "discord" or "clyde".
    req.url = s.discordUrl;
    String lower = s.deviceName;
    lower.toLowerCase();
    bool nameAllowed = lower.indexOf("discord") < 0 && lower.indexOf("clyde") < 0;
    req.body = "{\"content\":" + jsonEscape(nameAllowed ? m.icon + " " + m.text : fullText(s, r)) +
               (nameAllowed ? ",\"username\":" + jsonEscape(s.deviceName) : String("")) + "}";
  } else if (svc == "pushover") {
    req.url = "https://api.pushover.net/1/messages.json";
    req.body = "{\"token\":" + jsonEscape(s.pushoverToken) + ",\"user\":" + jsonEscape(s.pushoverUser) +
               ",\"title\":" + jsonEscape(s.deviceName) + ",\"message\":" + jsonEscape(m.icon + " " + m.text) + "}";
  } else if (svc == "ntfy") {
    // JSON publishing to the server root handles any characters in title and message.
    req.url = s.ntfyServer;
    if (!req.url.endsWith("/")) req.url += "/";
    req.body = "{\"topic\":" + jsonEscape(s.ntfyTopic) + ",\"title\":" + jsonEscape(s.deviceName) +
               ",\"message\":" + jsonEscape(m.icon + " " + m.text) + "}";
    if (s.ntfyToken.length()) { req.headerName = "Authorization"; req.headerValue = "Bearer " + s.ntfyToken; }
  } else {
    req.method = s.customMethod;
    req.url = fillTemplate(s.customUrl, s, r, Escape::Url);
    req.contentType = s.customType == "form" ? "application/x-www-form-urlencoded"
                    : s.customType == "text" ? "text/plain; charset=utf-8" : "application/json";
    if (req.method != "GET") {
      Escape mode = s.customType == "json" ? Escape::Json : s.customType == "form" ? Escape::Url : Escape::None;
      req.body = s.customBody.length() ? fillTemplate(s.customBody, s, r, mode) : defaultBody(s, r);
    }
    int colon = s.customHeader.indexOf(':');
    if (colon > 0) {
      req.headerName = s.customHeader.substring(0, colon);
      req.headerValue = s.customHeader.substring(colon + 1);
      req.headerName.trim();
      req.headerValue.trim();
    }
  }
  return req;
}


// ---------- MQTT ----------

// MQTT client IDs should be plain ASCII: "Haustür oben" -> "Haustuer-oben".
String mqttClientId(const String& name) {
  String id;
  for (unsigned i = 0; i < name.length(); i++) {
    unsigned char c = name[i];
    if (isalnum(c) || c == '-' || c == '_') { id += (char)c; continue; }
    if (c == ' ') { id += '-'; continue; }
    if (c == 0xC3 && i + 1 < name.length()) {          // German umlauts and ß in UTF-8
      switch ((unsigned char)name[i + 1]) {
        case 0xA4: id += "ae"; break;  case 0x84: id += "Ae"; break;
        case 0xB6: id += "oe"; break;  case 0x96: id += "Oe"; break;
        case 0xBC: id += "ue"; break;  case 0x9C: id += "Ue"; break;
        case 0x9F: id += "ss"; break;
        default: break;
      }
      i++;
    }
    // everything else (other non-ASCII characters, punctuation) is left out
  }
  return id.length() ? id : String("DIY-Sensor");
}

Delivery deliverMqtt(const Settings& s, const Report* r, const String& clientId) {
  WiFiClient network;
  PubSubClient mqtt(network);
  mqtt.setServer(s.mqttServer.c_str(), s.mqttPort);
  mqtt.setBufferSize(512);          // default 256 bytes is tight for topic + JSON

  bool connected = s.mqttUser.length()
    ? mqtt.connect(clientId.c_str(), s.mqttUser.c_str(), s.mqttPassword.c_str())
    : mqtt.connect(clientId.c_str());
  int code = mqtt.state();
  if (!connected) {
    String problem = (code == MQTT_CONNECT_BAD_CREDENTIALS || code == MQTT_CONNECT_UNAUTHORIZED) ? "login"
                   : (code == MQTT_CONNECT_FAILED || code == MQTT_CONNECTION_TIMEOUT) ? "unreachable" : "other";
    return {false, code, problem};
  }
  bool ok = true;
  if (r) {
    ok = mqtt.publish(s.mqttTopic.c_str(), reportJson(s, *r).c_str(), true);   // retained
    mqtt.loop();
    delay(50);
  }
  mqtt.disconnect();
  return {ok, code, ok ? "" : "other"};
}

}  // namespace

Request renderRequest(const Settings& s, const Report& r) {
  return buildRequest(s, r);
}


String jsonEscape(const String& text) {
  String out = "\"";
  for (char c : text) {
    switch (c) {
      case '"':  out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n";  break;
      case '\r': out += "\\r";  break;
      case '\t': out += "\\t";  break;
      default:
        if ((unsigned char)c < 0x20) {
          char buf[8];
          snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out += c;
        }
    }
  }
  return out + "\"";
}

Delivery deliver(const Settings& s, const Report& r) {
  return s.usesMqtt() ? deliverMqtt(s, &r, mqttClientId(s.deviceName)) : send(s, buildRequest(s, r));
}

Delivery deliverTest(const Settings& s, const Report& sample) {
  // MQTT: connect and log in only, with a suffix so a running sensor of the same name is not kicked off
  if (s.usesMqtt()) return deliverMqtt(s, nullptr, mqttClientId(s.deviceName) + "-setup");
  Report test = sample;
  test.wake = "test";
  return send(s, buildRequest(s, test));
}
