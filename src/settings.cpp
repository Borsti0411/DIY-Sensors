// SPDX-License-Identifier: CC-BY-NC-SA-4.0
// Copyright (c) 2027 Borsti0411 – https://github.com/Borsti0411/DIY-Sensors
#include "settings.h"
#include <Preferences.h>

static const char* NAMESPACE = "sensor";

namespace {
using K = FieldKind;
using G = FieldGroup;
const char* const LANGUAGES[] = {"en", "de", nullptr};
const char* const OUTPUTS[]   = {"mqtt", "webhook", nullptr};
const char* const SERVICES[]  = {"telegram", "discord", "pushover", "ntfy", "custom", nullptr};
const char* const METHODS[]   = {"POST", "PUT", "GET", nullptr};
const char* const TYPES[]     = {"json", "form", "text", nullptr};
const char* const UNITS[]     = {"c", "f", nullptr};
}

//                  NVS          form          state                kind         group
const SettingField SETTING_FIELDS[] = {
  {"lang",      "lang",      "lang",             K::Choice,   G::Common,   &Settings::portalLanguage, LANGUAGES},
  {"ssid",      "ssid",      "ssid",             K::Text,     G::Common,   &Settings::wifiSsid},
  {"pass",      "pass",      "wifiPasswordSet",  K::Password, G::Common,   &Settings::wifiPassword, nullptr, "clearpass"},
  {"ip",        "ip",        "ip",               K::Text,     G::Common,   &Settings::staticIp},
  {"gw",        "gw",        "gateway",          K::Text,     G::Common,   &Settings::gateway},
  {"mask",      "mask",      "subnet",           K::Text,     G::Common,   &Settings::subnet},
  {"output",    "output",    "output",           K::Choice,   G::Common,   &Settings::output, OUTPUTS},
  {"whsvc",     "service",   "service",          K::Choice,   G::Webhook,  &Settings::webhookService, SERVICES},
  {"tgchat",    "tgchat",    "telegramChatId",   K::Text,     G::Telegram, &Settings::telegramChatId},
  {"tgtoken",   "tgtoken",   "telegramTokenSet", K::Secret,   G::Telegram, &Settings::telegramToken},
  {"dcurl",     "dcurl",     "discordUrlSet",    K::Secret,   G::Discord,  &Settings::discordUrl},
  {"potoken",   "potoken",   "pushoverTokenSet", K::Secret,   G::Pushover, &Settings::pushoverToken},
  {"pouser",    "pouser",    "pushoverUserSet",  K::Secret,   G::Pushover, &Settings::pushoverUser},
  {"ntfysrv",   "ntfysrv",   "ntfyServer",       K::Text,     G::Ntfy,     &Settings::ntfyServer},
  {"ntfytopic", "ntfytopic", "ntfyTopicSet",     K::Secret,   G::Ntfy,     &Settings::ntfyTopic},
  {"ntfytoken", "ntfytoken", "ntfyTokenSet",     K::Secret,   G::Ntfy,     &Settings::ntfyToken, nullptr, "clearntfytoken"},
  {"whurl",     "whurl",     "customUrlSet",     K::Secret,   G::Custom,   &Settings::customUrl},
  {"whmethod",  "whmethod",  "customMethod",     K::Choice,   G::Custom,   &Settings::customMethod, METHODS},
  {"whtype",    "whtype",    "customType",       K::Choice,   G::Custom,   &Settings::customType, TYPES},
  {"whheader",  "whheader",  "customHeaderSet",  K::Secret,   G::Custom,   &Settings::customHeader, nullptr, "clearwhheader"},
  {"whbody",    "whbody",    "customBody",       K::Raw,      G::Custom,   &Settings::customBody},
  {"whheart",   "whheart",   "notifyHeartbeat",               G::Webhook,  &Settings::notifyHeartbeat},
  {"mqhost",    "mqhost",    "mqttServer",       K::Text,     G::Mqtt,     &Settings::mqttServer},
  {"mqport",    "mqport",    "mqttPort",                      G::Mqtt,     &Settings::mqttPort, 1, 65535},
  {"mquser",    "mquser",    "mqttUser",         K::Text,     G::Mqtt,     &Settings::mqttUser},
  {"mqpass",    "mqpass",    "mqttPasswordSet",  K::Password, G::Mqtt,     &Settings::mqttPassword, nullptr, "clearmqpass"},
  {"name",      "name",      "name",             K::Text,     G::Common,   &Settings::deviceName},
  {"topic",     "topic",     "topic",            K::Text,     G::Mqtt,     &Settings::mqttTopic},
  {"hb",        "hb",        "heartbeat",                     G::Common,   &Settings::heartbeatHours, 1, 168},
  {"measmin",   "measmin",   "measureMinutes",                G::Common,   &Settings::measureMinutes, 5, 1440},
  {"unit",      "unit",      "tempUnit",         K::Choice,   G::Common,   &Settings::tempUnit, UNITS},
  {"tmin",      "tmin",      "tempMin",          K::Text,     G::Common,   &Settings::tempMin},    // °C
  {"tmax",      "tmax",      "tempMax",          K::Text,     G::Common,   &Settings::tempMax},
  {"hmin",      "hmin",      "humMin",           K::Text,     G::Common,   &Settings::humMin},     // %
  {"hmax",      "hmax",      "humMax",           K::Text,     G::Common,   &Settings::humMax},
  {"pmin",      "pmin",      "pressMin",         K::Text,     G::Common,   &Settings::pressMin},   // hPa
  {"pmax",      "pmax",      "pressMax",         K::Text,     G::Common,   &Settings::pressMax},
  {"cmin",      "cmin",      "co2Min",           K::Text,     G::Common,   &Settings::co2Min},     // ppm
  {"cmax",      "cmax",      "co2Max",           K::Text,     G::Common,   &Settings::co2Max},
  // the setup Wi-Fi password is checked separately in the portal
  {"appass",    nullptr,     nullptr,            K::Password, G::Internal, &Settings::portalPassword},
};
const size_t SETTING_FIELD_COUNT = sizeof(SETTING_FIELDS) / sizeof(SETTING_FIELDS[0]);

Settings loadSettings() {
  Settings s;
  Preferences prefs;
  if (!prefs.begin(NAMESPACE, true)) return s;   // nothing saved yet
  for (size_t i = 0; i < SETTING_FIELD_COUNT; i++) {
    const SettingField& f = SETTING_FIELDS[i];
    if (f.text)   s.*f.text   = prefs.getString(f.nvsKey, s.*f.text);
    if (f.number) s.*f.number = prefs.getUShort(f.nvsKey, s.*f.number);
    if (f.flag)   s.*f.flag   = prefs.getBool(f.nvsKey, s.*f.flag);
  }
  prefs.end();

  // older firmware kept the Discord URL in the universal webhook URL
  if (s.webhookService == "discord" && s.discordUrl.isEmpty()) s.discordUrl = s.customUrl;
  return s;
}

void saveSettings(const Settings& s) {
  Preferences prefs;
  prefs.begin(NAMESPACE, false);
  for (size_t i = 0; i < SETTING_FIELD_COUNT; i++) {
    const SettingField& f = SETTING_FIELDS[i];
    if (f.text)   prefs.putString(f.nvsKey, s.*f.text);
    if (f.number) prefs.putUShort(f.nvsKey, s.*f.number);
    if (f.flag)   prefs.putBool(f.nvsKey, s.*f.flag);
  }
  prefs.end();
}
