// SPDX-License-Identifier: CC-BY-NC-SA-4.0
// Copyright (c) 2027 Borsti0411 – https://github.com/Borsti0411/DIY-Sensors
#include "wake_cycle.h"
#include "alarms.h"

namespace {
const int RETRY_FIRST_S = 60;      // if sending failed: retry after 1 min, then doubling
}

const char* wakeText(WakeReason reason) {
  switch (reason) {
    case WakeReason::Reed:      return "reed";
    case WakeReason::Measure:   return "measure";
    case WakeReason::Heartbeat: return "heartbeat";
    case WakeReason::Retry:     return "retry";
    default:                    return "reset";
  }
}

uint32_t reportIntervalS(const Hardware& hw, const Settings& s) {
  if (hw.measuresPeriodically()) return (uint32_t)s.measureMinutes * 60;
  return (uint32_t)s.heartbeatHours * 3600;
}

WakeCycle beginCycle(WakeCause cause, int retryDelayS, const Hardware& hw, const Settings& s) {
  WakeCycle c{WakeReason::Reset, true};
  if (cause == WakeCause::Contact)    c.reason = WakeReason::Reed;
  else if (cause == WakeCause::Timer) c.reason = retryDelayS > 0 ? WakeReason::Retry
                                               : hw.measuresPeriodically() ? WakeReason::Measure : WakeReason::Heartbeat;
  // webhooks without heartbeat messages: a plain heartbeat has nothing to say
  if (c.reason == WakeReason::Heartbeat && !s.usesMqtt() && !s.notifyHeartbeat) c.send = false;
  return c;
}

bool worthSending(const WakeCycle& c, const Hardware& hw, const Settings& s, bool alarmsChanged) {
  if (!c.send) return false;
  if (c.reason == WakeReason::Measure && !s.usesMqtt() && hw.hasClimate() && hasAnyLimit(s)) return alarmsChanged;
  return true;
}

SleepPlan planSleep(bool delivered, int retryDelayS, bool reportedOpen, const Hardware& hw, const Settings& s) {
  SleepPlan p{};
  uint32_t interval = reportIntervalS(hw, s);
  if (delivered) {
    p.retryDelayS = 0;
  } else {                         // retry soon with growing intervals, at most the report interval
    long next = retryDelayS == 0 ? RETRY_FIRST_S : (long)retryDelayS * 2;
    p.retryDelayS = (int)(next < (long)interval ? next : (long)interval);
  }
  p.timerS = p.retryDelayS > 0 ? (uint32_t)p.retryDelayS : interval;
  p.armContact = hw.reed;
  p.wakeOnHigh = !reportedOpen;    // open = HIGH: if it was open, wait for LOW (closed)
  return p;
}
