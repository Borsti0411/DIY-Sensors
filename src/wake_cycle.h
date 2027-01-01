// SPDX-License-Identifier: CC-BY-NC-SA-4.0
// Copyright (c) 2027 Borsti0411 – https://github.com/Borsti0411/DIY-Sensors
//
// The decisions of one wake-up cycle, without touching the hardware:
// why the sensor woke up, whether there is something to send, and how it
// goes back to sleep (timer, contact wake-up, retry after a failed send).
//
//   WakeCycle c = beginCycle(cause, retryDelayS, hardware, settings);
//   ... measure, evaluate limits ...
//   if (worthSending(c, hardware, settings, alarms.changed)) ... send ...
//   SleepPlan p = planSleep(delivered, retryDelayS, reportedOpen, hardware, settings);
#pragma once
#include "hardware.h"
#include "settings.h"

enum class WakeCause { Reset, Contact, Timer };     // from the ESP's wake-up cause
enum class WakeReason { Reed, Measure, Heartbeat, Retry, Reset };

const char* wakeText(WakeReason reason);            // "reed", "measure", ... as sent in reports

struct WakeCycle {
  WakeReason reason;
  bool       send;         // false: nothing to report (webhook heartbeat switched off), skip Wi-Fi
};

// `retryDelayS` > 0 means a failed report is waiting to be resent.
WakeCycle beginCycle(WakeCause cause, int retryDelayS, const Hardware& hardware, const Settings& settings);

struct SleepPlan {
  uint32_t timerS;         // wake up after this many seconds at the latest
  int      retryDelayS;    // keep for the next cycle (0 = nothing pending)
  bool     armContact;     // wake up when the reed contact changes
  bool     wakeOnHigh;     // level to wake on: the opposite of what was reported
};

// After measuring: is the report worth sending? Webhooks with limits on a climate
// sensor only notify about measurements when a limit is crossed or fine again
// (MQTT keeps receiving every measurement).
bool worthSending(const WakeCycle& cycle, const Hardware& hardware, const Settings& settings, bool alarmsChanged);

// `delivered`: the report arrived (or there was nothing to send).
// `reportedOpen`: the contact state that was last sent or attempted.
SleepPlan planSleep(bool delivered, int retryDelayS, bool reportedOpen, const Hardware& hardware, const Settings& settings);

// Longest time without a report: the measurement interval when the sensor
// measures periodically, otherwise the heartbeat interval.
uint32_t reportIntervalS(const Hardware& hardware, const Settings& settings);
