// SPDX-License-Identifier: CC-BY-NC-SA-4.0
// Copyright (c) 2027 Borsti0411 – https://github.com/Borsti0411/DIY-Sensors
//
// Device settings, stored in the ESP's flash (NVS) and edited in the setup portal.
#pragma once
#include <Arduino.h>

struct Settings {
  // Wi-Fi and network
  String   wifiSsid;
  String   wifiPassword;
  String   staticIp;          // empty = use DHCP
  String   gateway;
  String   subnet = "255.255.255.0";

  // Destination: "mqtt" or "webhook"
  String   output = "mqtt";

  // MQTT
  String   mqttServer;
  uint16_t mqttPort = 1883;
  String   mqttUser;          // empty = broker without login
  String   mqttPassword;
  String   mqttTopic;

  // Webhooks: "telegram", "discord", "pushover", "ntfy" or "custom"
  String   webhookService = "telegram";
  String   telegramToken;     // bot token from @BotFather
  String   telegramChatId;
  String   discordUrl;
  String   pushoverToken;     // application API token
  String   pushoverUser;      // user or group key
  String   ntfyServer = "https://ntfy.sh";
  String   ntfyTopic;
  String   ntfyToken;         // optional access token
  String   customUrl;         // may contain {variables}
  String   customMethod = "POST";   // POST, PUT or GET
  String   customType = "json";     // json, form or text
  String   customHeader;      // optional "Name: value"
  String   customBody;        // optional template with {variables}; empty = default
  bool     notifyHeartbeat = false; // webhooks: also send heartbeat messages

  // Device
  String   deviceName;        // MQTT client ID / sender name in messages
  uint16_t heartbeatHours = 6;
  uint16_t measureMinutes = 60;      // climate sensor or battery only: measurement interval

  // Climate sensor
  String   tempUnit = "c";           // "c" or "f": messages and setup page
  // Limits for notifications, as text, "" = no limit. Temperatures always in °C.
  String   tempMin, tempMax, humMin, humMax, pressMin, pressMax, co2Min, co2Max;


  // Setup portal
  String   portalPassword = "diysensor";   // WPA2 password of the setup access point (min. 8 chars)
  String   portalLanguage = "en";          // "en" or "de", also used for message texts

  bool usesMqtt() const { return output != "webhook"; }
  bool webhookComplete() const {
    if (webhookService == "telegram") return telegramToken.length() && telegramChatId.length();
    if (webhookService == "discord")  return discordUrl.length() > 0;
    if (webhookService == "pushover") return pushoverToken.length() && pushoverUser.length();
    if (webhookService == "ntfy")     return ntfyServer.length() && ntfyTopic.length();
    return customUrl.length() > 0;
  }
  bool isComplete() const {
    if (!wifiSsid.length() || !deviceName.length()) return false;
    return usesMqtt() ? mqttServer.length() && mqttTopic.length() : webhookComplete();
  }
  bool usesStaticIp() const { return staticIp.length() > 0; }
};

// ---------- Field table ----------
// Every setting is described once: where it is stored in flash, how the setup
// page names it, and how a submitted form sets it. Loading, saving, the setup
// page's state and the form all go through this table (settings.cpp,
// setup_portal.cpp). Checks that depend on other fields stay in the portal.

enum class FieldKind : uint8_t {
  Text,       // trimmed text
  Raw,        // text taken exactly as typed (templates)
  Secret,     // trimmed; empty input keeps the saved value; the page only learns "is set"
  Password,   // like Secret, but taken exactly as typed
  Choice,     // one of `choices`, anything else becomes the first one
  Number,     // min..max; invalid input keeps the saved value
  Flag,       // checkbox: set when the form field is present
};

// Which form submissions take the field over: Common always, Mqtt / Webhook
// only for that destination, the service groups only for the chosen webhook service.
enum class FieldGroup : uint8_t { Common, Mqtt, Webhook, Telegram, Discord, Pushover, Ntfy, Custom, Internal };

struct SettingField {
  const char* nvsKey;
  const char* formKey;             // form field / page element, nullptr = not in the generic form
  const char* stateKey;            // key in /api/state, nullptr = not reported
  FieldKind   kind;
  FieldGroup  group;
  String   Settings::* text = nullptr;
  uint16_t Settings::* number = nullptr;
  bool     Settings::* flag = nullptr;
  const char* const* choices = nullptr;   // nullptr-terminated, for Choice
  const char* clearKey = nullptr;         // checkbox that empties a Secret / Password
  uint16_t min = 0, max = 0;              // for Number

  SettingField(const char* nvs, const char* form, const char* state, FieldKind k, FieldGroup g,
               String Settings::* m, const char* const* options = nullptr, const char* clear = nullptr)
    : nvsKey(nvs), formKey(form), stateKey(state), kind(k), group(g), text(m), choices(options), clearKey(clear) {}
  SettingField(const char* nvs, const char* form, const char* state, FieldGroup g,
               uint16_t Settings::* m, uint16_t lo, uint16_t hi)
    : nvsKey(nvs), formKey(form), stateKey(state), kind(FieldKind::Number), group(g), number(m), min(lo), max(hi) {}
  SettingField(const char* nvs, const char* form, const char* state, FieldGroup g, bool Settings::* m)
    : nvsKey(nvs), formKey(form), stateKey(state), kind(FieldKind::Flag), group(g), flag(m) {}
};

extern const SettingField SETTING_FIELDS[];
extern const size_t SETTING_FIELD_COUNT;

Settings loadSettings();
void saveSettings(const Settings& settings);
