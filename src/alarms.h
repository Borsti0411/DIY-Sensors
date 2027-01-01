// SPDX-License-Identifier: CC-BY-NC-SA-4.0
// Copyright (c) 2027 Borsti0411 – https://github.com/Borsti0411/DIY-Sensors
//
// Limits for climate values: an alarm starts when a value goes above its upper
// or below its lower limit, and ends when it is back inside – with a small
// hysteresis, so a value hovering at the limit does not flap. Only changes are
// events; the current state is kept between wake-ups (RTC memory).
//
// Limits are stored as text in the settings ("" = no limit), temperatures in °C.
#pragma once
#include <Arduino.h>
#include "settings.h"

struct Report;

enum class Quantity : uint8_t { Temperature, Humidity, Pressure, Co2 };
constexpr int QUANTITY_COUNT = 4;

enum class Level : uint8_t { Ok = 0, Low = 1, High = 2 };

struct AlarmEvent {
  Quantity quantity;
  Level    level;       // the new level: Low / High = limit crossed, Ok = back in range
  float    value;       // the measured value (°C, %, hPa, ppm)
  float    limit;       // the limit concerned
};

struct Alarms {
  bool       enabled = false;   // at least one limit is set
  uint8_t    state = 0;         // 2 bits per quantity (Level), see levelOf()
  bool       changed = false;   // state differs from the previous one
  AlarmEvent events[QUANTITY_COUNT];
  int        eventCount = 0;
};

struct Limit { bool set = false; float value = 0; };
struct Limits { Limit min, max; };

Limits limitsFor(const Settings& settings, Quantity q);
bool   hasAnyLimit(const Settings& settings);
bool   parseLimit(const String& text, float& value);   // "" -> false; accepts "21.5" and "21,5"

inline Level levelOf(uint8_t state, Quantity q) { return (Level)((state >> (2 * (int)q)) & 3); }
const char* quantityKey(Quantity q);                   // "temp", "humidity", "pressure", "co2"

// Compares the report's values with the limits. `previous` is the state after the last delivery.
Alarms evaluateAlarms(const Report& report, const Settings& settings, uint8_t previous);
