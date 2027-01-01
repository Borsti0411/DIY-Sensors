// SPDX-License-Identifier: CC-BY-NC-SA-4.0
// Copyright (c) 2027 Borsti0411 – https://github.com/Borsti0411/DIY-Sensors

/*
 * DIY-Sensor – Seeed Studio XIAO ESP32C6
 * ======================================
 *
 * Contact sensor, climate sensor, battery monitor or any combination – detected
 * automatically after a reset (see hardware.h):
 *   - Reed changeover switch on D2: reports every open/close at once
 *   - Climate sensor on I2C (SCD41, SHT4x, SHT3x, AHT20, BME280, BMP280): reports
 *     temperature, humidity and with the SCD41 CO2 every measurement interval
 *     (-1 for values the sensor cannot measure)
 *   - Battery voltage divider on D1: sent with every report; on its own it is
 *     reported every measurement interval
 *
 * On every wake-up:
 *   1. Read contact, climate and battery voltage
 *   2. Connect to Wi-Fi and send a report to the MQTT broker or a webhook
 *      (Telegram, Discord, Pushover, ntfy or any URL), see outputs.h
 *   3. Deep-sleep until the contact changes, the next measurement is due,
 *      or at the latest the heartbeat interval has passed
 *
 * Reed changeover switch (SPDT):
 *   COM -> D2
 *   NO  -> GND   magnet present = closed = LOW
 *   NC  -> 3V3   no magnet      = open   = HIGH
 * Climate sensor: VIN -> 3V3, GND -> GND, SDA -> D4, SCL -> D5
 *
 * Battery: 1S LiPo (3.7 V) on the BAT pads on the back of the board.
 * Battery measurement (optional): BAT+ -- 1 MΩ -- D1 -- 1 MΩ -- GND,
 * plus optionally 100 nF ceramic capacitor from D1 to GND.
 *
 * All settings are entered in the setup portal (see setup_portal.h) and stored
 * in flash. Setup mode starts by itself when nothing is configured, or when the
 * B button is pressed within 3 s after a reset.
 */

#include <Arduino.h>
#include <WiFi.h>
#include "driver/rtc_io.h"
#include "hardware.h"
#include "outputs.h"
#include "settings.h"
#include "setup_portal.h"
#include "wake_cycle.h"


// =============================== SETTINGS ===============================

// Pins for reed contact, climate sensor and battery: see hardware.h
const int SETUP_BUTTON_PIN = 9;             // B button (GPIO9), reads LOW when pressed

// Timing
const int WIFI_TIMEOUT_MS = 10000;

// Maintenance mode for firmware updates: after a reset or power-on the sensor
// checks for a PC on USB and stays awake for as long as it is connected
const int USB_DETECT_TIMEOUT_MS = 5000;     // how long to wait for the PC to recognise the board

// Setup mode: press B within this time after a reset to open the setup portal
const int SETUP_BUTTON_WINDOW_MS = 3000;
const int SETUP_PORTAL_TIMEOUT_MIN = 10;    // portal closes after this long without use

// Print log messages over USB? (true for testing, false in normal operation)
const bool DEBUG = false;

// ========================================================================


// These values survive deep sleep (ordinary variables do not).
// Remembering the Wi-Fi channel and access point makes reconnecting faster.
RTC_DATA_ATTR int     savedChannel = 0;   // 0 = not known yet
RTC_DATA_ATTR uint8_t savedBssid[6];
RTC_DATA_ATTR int     bootCount = 0;
RTC_DATA_ATTR int     retryDelayS = 0;    // > 0 while a failed report is waiting to be resent
RTC_DATA_ATTR uint8_t alarmState = 0;     // limits crossed at the last delivered report (alarms.h)

Settings settings;


void debugLog(const String& text) {
  if (DEBUG) Serial.println(text);
}


// ---------- Sensors ----------

WakeCause readWakeCause() {
  switch (esp_sleep_get_wakeup_cause()) {
    case ESP_SLEEP_WAKEUP_EXT1:  return WakeCause::Contact;
    case ESP_SLEEP_WAKEUP_TIMER: return WakeCause::Timer;
    default:                     return WakeCause::Reset;
  }
}

// Collects everything that goes into a report.
Report makeReport(const Hardware& hw, const char* wake) {
  Report r;
  r.wake = wake;
  r.boot = bootCount;
  r.batteryMv = readBatteryMillivolts(hw);     // before Wi-Fi, the voltage sags under load
  r.hasContact = hw.reed;
  r.open = readContactOpen(hw);
  r.sensor = climateSensorName(hw.climate);
  if (hw.hasClimate()) {
    Climate c = readClimate(hw);
    r.hasClimate = c.ok;
    r.temperature = c.temperature;
    r.humidity = c.humidity;
    r.co2 = c.co2;
    r.pressure = c.pressure;
  }
  return r;
}

Report makeReport(const char* wake) {
  return makeReport(currentHardware(), wake);
}

// Report with current readings for the setup portal (display and test message).
Report makeSampleReport(const Hardware& hw) {
  return makeReport(hw, "test");
}


// ---------- Wi-Fi ----------

bool waitForWifi() {
  unsigned long start = millis();
  while (millis() - start < WIFI_TIMEOUT_MS) {
    if (WiFi.status() == WL_CONNECTED) return true;
    delay(20);
  }
  return false;
}

bool connectWifi() {
  WiFi.mode(WIFI_STA);
  if (settings.usesStaticIp()) {
    IPAddress ip, gateway, subnet;
    ip.fromString(settings.staticIp);
    gateway.fromString(settings.gateway);
    subnet.fromString(settings.subnet);
    WiFi.config(ip, gateway, subnet, gateway);
  }
  const char* ssid     = settings.wifiSsid.c_str();
  const char* password = settings.wifiPassword.c_str();

  // Fast path: go straight to the known access point on the known channel
  if (savedChannel > 0) {
    WiFi.begin(ssid, password, savedChannel, savedBssid);
    if (waitForWifi()) return true;
    debugLog("Fast reconnect failed, scanning ...");
    WiFi.disconnect();
  }

  // Normal path: scan all channels for the network
  WiFi.begin(ssid, password);
  if (waitForWifi()) {
    savedChannel = WiFi.channel();   // remember for next time
    memcpy(savedBssid, WiFi.BSSID(), 6);
    return true;
  }

  // Status codes: 1 = network not found, 4 = connection refused (password?), 6 = timeout
  debugLog("Wi-Fi failed, status " + String(WiFi.status()));
  savedChannel = 0;
  return false;
}


// ---------- Sending ----------

// Sends the report to the MQTT broker or webhook. Returns true if it was delivered.
bool publish(const Report& report) {
  Delivery result = deliver(settings, report);
  debugLog(result.ok ? "Sent (" + String(result.code) + ")"
                     : "Sending failed: " + result.problem + " (" + String(result.code) + ")");
  return result.ok;
}


// ---------- Maintenance mode ----------

// True as soon as a PC has recognised the board over USB (a charger does not count).
bool waitForUsbHost() {
  unsigned long start = millis();
  while (millis() - start < USB_DETECT_TIMEOUT_MS) {
    if (Serial.isPlugged()) return true;
    delay(50);
  }
  return false;
}

// Stays awake so new firmware can be uploaded, as long as a PC is connected
// over USB. The LED blinks meanwhile.
// The reed contact is still watched, so changes are published immediately.
// Returns the last contact state that was reported.
bool maintenanceMode(bool reportedState) {
  Serial.println("Maintenance mode: staying awake for firmware upload");
  pinMode(LED_BUILTIN, OUTPUT);
  bool lastState = reportedState;
  const bool reed = currentHardware().reed;

  while (Serial.isPlugged()) {
    digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
    if (reed && readContactOpen(currentHardware()) != lastState) {
      Report r = makeReport("reed");
      lastState = r.open;
      Serial.println(r.open ? "open" : "closed");
      if (WiFi.status() == WL_CONNECTED || connectWifi()) publish(r);
    }
    delay(200);
  }
  digitalWrite(LED_BUILTIN, HIGH);   // LED off (active low on the XIAO)
  return lastState;
}


// ---------- Setup mode ----------

// After a reset the LED flickers for a few seconds. Pressing B during that
// time opens the setup portal. (Holding B *while* pressing R starts the ROM
// bootloader instead, so press R first, then B.)
bool setupButtonPressed() {
  pinMode(SETUP_BUTTON_PIN, INPUT_PULLUP);
  pinMode(LED_BUILTIN, OUTPUT);
  unsigned long start = millis();
  bool pressed = false;
  while (millis() - start < SETUP_BUTTON_WINDOW_MS) {
    digitalWrite(LED_BUILTIN, (millis() / 100) % 2);   // fast flicker
    if (digitalRead(SETUP_BUTTON_PIN) == LOW) { pressed = true; break; }
    delay(10);
  }
  digitalWrite(LED_BUILTIN, HIGH);   // LED off
  return pressed;
}


// ---------- Sleep ----------

// Not configured: sleep without any wake-up source, only a reset wakes the ESP.
void sleepUntilReset() {
  debugLog("Not configured, sleeping until reset");
  WiFi.mode(WIFI_OFF);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_deep_sleep_start();
}

// Goes to deep sleep as planned. Waking on the contact is armed for the opposite
// of the reported level, so if the contact already changed meanwhile, the
// level-triggered wake-up fires immediately and the change gets published.
void goToSleep(const SleepPlan& plan) {
  WiFi.mode(WIFI_OFF);
  if (plan.armContact) {
    gpio_num_t pin = (gpio_num_t)REED_PIN;
    // No internal pull resistors on the reed pin, not even while asleep
    rtc_gpio_pullup_dis(pin);
    rtc_gpio_pulldown_dis(pin);
    esp_sleep_enable_ext1_wakeup(1ULL << pin, plan.wakeOnHigh ? ESP_EXT1_WAKEUP_ANY_HIGH : ESP_EXT1_WAKEUP_ANY_LOW);
  }
  esp_sleep_enable_timer_wakeup((uint64_t)plan.timerS * 1000000ULL);

  debugLog(String("Sleeping, timer ") + String(plan.timerS) + " s");
  if (DEBUG) Serial.flush();

  esp_deep_sleep_start();          // nothing runs after this until the next wake-up
}


// ---------- Main program ----------

void setup() {
  Serial.begin(115200);
  if (DEBUG) delay(1500);          // give the USB monitor time to connect
  settings = loadSettings();

  // After a reset: find out what is connected (kept in RTC memory afterwards)
  bool afterReset = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_UNDEFINED;
  if (afterReset) {
    Hardware hw = detectHardware();
    debugLog(String("Hardware: reed ") + (hw.reed ? "yes" : "no") +
             ", climate " + (hw.hasClimate() ? climateSensorName(hw.climate) : "none") +
             ", battery " + (hw.battery ? "yes" : "no"));
    configureClimate(hw, settings.measureMinutes);   // SCD41: self-calibration for this interval
  }
  const Hardware& hw = currentHardware();
  WakeCycle cycle = beginCycle(readWakeCause(), retryDelayS, hw, settings);

  if (cycle.reason == WakeReason::Reset) {
    savedChannel = 0;                // settings or router may have changed
    if (!settings.isComplete() || setupButtonPressed()) {
      runSetupPortal(settings, SETUP_PORTAL_TIMEOUT_MIN, makeSampleReport);   // restarts after saving
    }
  }
  if (!settings.isComplete()) sleepUntilReset();

  bootCount++;
  Report report = makeReport(wakeText(cycle.reason));
  debugLog("Boot " + String(bootCount) + ", reason: " + report.wake +
           ", contact: " + (report.hasContact ? (report.open ? "open" : "closed") : "-") +
           ", temperature: " + (report.hasClimate ? String(report.temperature, 2) : "-") +
           ", battery: " + String(report.batteryMv) + " mV");

  report.alarms = evaluateAlarms(report, settings, alarmState);
  bool send = worthSending(cycle, hw, settings, report.alarms.changed);
  bool delivered = !send || (connectWifi() && publish(report));
  if (delivered) alarmState = report.alarms.state;   // not delivered: the change is reported again on retry

  // Only after a reset, and only if a PC is connected: stay awake for firmware
  // updates. Normal wake-ups skip this check.
  bool open = report.open;
  if (cycle.reason == WakeReason::Reset && waitForUsbHost()) {
    open = maintenanceMode(open);
  }

  SleepPlan plan = planSleep(delivered, retryDelayS, open, hw, settings);
  retryDelayS = plan.retryDelayS;
  goToSleep(plan);
}

void loop() {
  // never reached, the ESP goes to sleep at the end of setup()
}
