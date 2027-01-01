// SPDX-License-Identifier: CC-BY-NC-SA-4.0
// Copyright (c) 2027 Borsti0411 – https://github.com/Borsti0411/DIY-Sensors
//
// Delivers a report to the configured output: MQTT broker, or a webhook
// (Telegram, Discord, Pushover, ntfy, or any http(s) URL with a template).
// Wi-Fi must be connected.
#pragma once
#include "alarms.h"
#include "settings.h"

struct Report {
  const char* wake = "reset";    // "reed", "measure", "heartbeat", "retry", "reset" or "test"
  int         boot = 0;
  int         batteryMv = -1;    // -1 = not measured
  bool        hasContact = false;
  bool        open = false;
  bool        hasClimate = false;
  float       temperature = 0;   // °C
  float       humidity = -1;     // %, -1 = the sensor cannot measure humidity
  int         co2 = -1;          // ppm, -1 = the sensor cannot measure CO2
  float       pressure = -1;     // hPa, -1 = the sensor cannot measure pressure
  Alarms      alarms;            // limit crossings, see alarms.h
  const char* sensor = "";       // climate sensor type, e.g. "SHT4x"
};

// Outcome of a delivery. `code` is the MQTT state or the HTTP status
// (negative = no connection), `problem` a short code for the setup page.
struct Delivery {
  bool   ok;
  int    code;
  String problem;          // "", "unreachable", "login", "token", "chat", "credentials", "url", "auth", "other"
};

Delivery deliver(const Settings& settings, const Report& report);

// Sends `sample` as a test message (webhooks) or only checks the connection and login (MQTT).
Delivery deliverTest(const Settings& settings, const Report& sample);

// The HTTP request a webhook delivery sends, exactly as rendered from the
// settings and the report (message texts, template variables, default bodies).
struct Request {
  String method = "POST";
  String url;
  String contentType = "application/json";
  String body;                         // empty for GET
  String headerName, headerValue;      // optional extra header
};
Request renderRequest(const Settings& settings, const Report& report);   // also the setup page's preview

String jsonEscape(const String& text);   // returns a quoted JSON string
