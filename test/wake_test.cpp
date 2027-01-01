#include "../src/wake_cycle.cpp"
#include "../src/alarms.cpp"
#include <iostream>
#include <cassert>
int fails = 0;
#define CHECK(cond) do { if (!(cond)) { std::cout << "FAIL line " << __LINE__ << ": " #cond "\n"; fails++; } } while (0)
int main() {
  Settings mqtt; mqtt.output = "mqtt"; mqtt.heartbeatHours = 6; mqtt.measureMinutes = 60;
  Settings hook = mqtt; hook.output = "webhook"; hook.notifyHeartbeat = false;
  Hardware reed; reed.reed = true; reed.battery = true;
  Hardware climate; climate.climate = ClimateSensor::SHT4x;
  Hardware battery; battery.battery = true;
  Hardware nothing;

  // wake reasons
  CHECK(beginCycle(WakeCause::Reset, 0, reed, mqtt).reason == WakeReason::Reset);
  CHECK(beginCycle(WakeCause::Contact, 0, reed, mqtt).reason == WakeReason::Reed);
  CHECK(beginCycle(WakeCause::Timer, 0, reed, mqtt).reason == WakeReason::Heartbeat);
  CHECK(beginCycle(WakeCause::Timer, 0, climate, mqtt).reason == WakeReason::Measure);
  CHECK(beginCycle(WakeCause::Timer, 0, battery, mqtt).reason == WakeReason::Measure);   // battery monitor
  CHECK(beginCycle(WakeCause::Timer, 120, climate, mqtt).reason == WakeReason::Retry);
  CHECK(std::string(wakeText(WakeReason::Measure)) == "measure");

  // heartbeat skip only for webhooks without heartbeat messages
  CHECK(beginCycle(WakeCause::Timer, 0, reed, mqtt).send);
  CHECK(!beginCycle(WakeCause::Timer, 0, reed, hook).send);
  Settings hookHeart = hook; hookHeart.notifyHeartbeat = true;
  CHECK(beginCycle(WakeCause::Timer, 0, reed, hookHeart).send);
  CHECK(beginCycle(WakeCause::Timer, 0, climate, hook).send);        // a measurement is always sent
  CHECK(beginCycle(WakeCause::Contact, 0, reed, hook).send);
  CHECK(beginCycle(WakeCause::Timer, 60, reed, hook).send);          // a retry is always sent

  // intervals: measurement interval is not capped by the heartbeat (the old 6 h bug)
  Settings daily = mqtt; daily.measureMinutes = 1440;
  CHECK(reportIntervalS(climate, daily) == 86400);
  CHECK(reportIntervalS(reed, mqtt) == 6 * 3600);
  CHECK(reportIntervalS(nothing, mqtt) == 6 * 3600);

  // sleep plan after success
  SleepPlan p = planSleep(true, 0, false, reed, mqtt);
  CHECK(p.retryDelayS == 0 && p.timerS == 6 * 3600 && p.armContact && p.wakeOnHigh);
  p = planSleep(true, 0, true, reed, mqtt);
  CHECK(!p.wakeOnHigh);                                               // open reported -> wait for LOW
  CHECK(!planSleep(true, 0, false, climate, mqtt).armContact);        // no reed, no contact wake-up
  CHECK(planSleep(true, 480, false, climate, mqtt).retryDelayS == 0); // success clears a pending retry

  // retries: 60, 120, 240 ... capped at the report interval
  Settings quick = mqtt; quick.measureMinutes = 5;                    // 300 s
  int r = 0; int seq[6];
  for (int i = 0; i < 6; i++) { r = planSleep(false, r, false, climate, quick).retryDelayS; seq[i] = r; }
  CHECK(seq[0] == 60 && seq[1] == 120 && seq[2] == 240 && seq[3] == 300 && seq[4] == 300 && seq[5] == 300);
  CHECK(planSleep(false, 0, false, climate, quick).timerS == 60);
  Settings tiny = mqtt; tiny.measureMinutes = 5; Hardware b2 = battery;
  CHECK(planSleep(false, 0, false, b2, tiny).retryDelayS == 60);
  // very long retry never overflows
  CHECK(planSleep(false, 2000000000, false, reed, mqtt).retryDelayS == 6 * 3600);

  std::cout << (fails ? "FAILED " : "all passed ") << fails << "\n";
  return fails;
}
