// SPDX-License-Identifier: CC-BY-NC-SA-4.0
// Copyright (c) 2027 Borsti0411 – https://github.com/Borsti0411/DIY-Sensors
#include "alarms.h"
#include "outputs.h"

namespace {
// how far a value has to come back before an alarm ends
const float HYSTERESIS[QUANTITY_COUNT] = {0.5f /* °C */, 2.0f /* % */, 1.0f /* hPa */, 50.0f /* ppm */};

bool valueOf(const Report& r, Quantity q, float& v) {
  if (!r.hasClimate) return false;
  switch (q) {
    case Quantity::Temperature: v = r.temperature; return true;
    case Quantity::Humidity:    v = r.humidity;    return r.humidity >= 0;
    case Quantity::Pressure:    v = r.pressure;    return r.pressure >= 0;
    case Quantity::Co2:         v = r.co2;         return r.co2 >= 0;
  }
  return false;
}
}

const char* quantityKey(Quantity q) {
  switch (q) {
    case Quantity::Temperature: return "temp";
    case Quantity::Humidity:    return "humidity";
    case Quantity::Pressure:    return "pressure";
    default:                    return "co2";
  }
}

bool parseLimit(const String& text, float& value) {
  String t = text;
  t.trim();
  t.replace(",", ".");
  if (t.isEmpty()) return false;
  bool digit = false, dot = false;
  for (unsigned i = 0; i < t.length(); i++) {
    char c = t[i];
    if (c >= '0' && c <= '9') digit = true;
    else if (c == '.' && !dot) dot = true;
    else if (!(c == '-' && i == 0)) return false;
  }
  if (!digit) return false;
  value = t.toFloat();
  return true;
}

Limits limitsFor(const Settings& s, Quantity q) {
  const String* texts[QUANTITY_COUNT][2] = {{&s.tempMin, &s.tempMax}, {&s.humMin, &s.humMax},
                                            {&s.pressMin, &s.pressMax}, {&s.co2Min, &s.co2Max}};
  Limits l;
  l.min.set = parseLimit(*texts[(int)q][0], l.min.value);
  l.max.set = parseLimit(*texts[(int)q][1], l.max.value);
  return l;
}

bool hasAnyLimit(const Settings& s) {
  for (int i = 0; i < QUANTITY_COUNT; i++) {
    Limits l = limitsFor(s, (Quantity)i);
    if (l.min.set || l.max.set) return true;
  }
  return false;
}

Alarms evaluateAlarms(const Report& r, const Settings& s, uint8_t previous) {
  Alarms a;
  a.enabled = hasAnyLimit(s);
  a.state = 0;
  for (int i = 0; i < QUANTITY_COUNT; i++) {
    Quantity q = (Quantity)i;
    Level before = levelOf(previous, q), now = Level::Ok;
    Limits l = limitsFor(s, q);
    float v = 0;
    if (!l.min.set && !l.max.set) {
      now = Level::Ok;                                 // no limits (any more): no alarm
    } else if (!valueOf(r, q, v)) {
      now = before;                                    // no reading this time: keep the state, no event
    } else {
      const float h = HYSTERESIS[i];
      if (l.max.set && v > l.max.value)                              now = Level::High;
      else if (l.min.set && v < l.min.value)                         now = Level::Low;
      else if (before == Level::High && l.max.set && v > l.max.value - h) now = Level::High;
      else if (before == Level::Low && l.min.set && v < l.min.value + h)  now = Level::Low;
    }
    a.state |= (uint8_t)now << (2 * i);
    if (now != before && (l.min.set || l.max.set) && valueOf(r, q, v)) {
      Level side = now == Level::Ok ? before : now;
      a.events[a.eventCount++] = {q, now, v, side == Level::High ? l.max.value : l.min.value};
    }
  }
  a.changed = a.state != previous;
  return a;
}
