// SPDX-License-Identifier: CC-BY-NC-SA-4.0
// Copyright (c) 2027 Borsti0411 – https://github.com/Borsti0411/DIY-Sensors
#include "hardware.h"
#include <Wire.h>
#include <WiFi.h>

// Survives deep sleep, so detection only runs after a reset.
RTC_DATA_ATTR static Hardware rtcHardware;

namespace {

// ---------- I2C helpers ----------

bool i2cPresent(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

bool i2cWrite(uint8_t address, const uint8_t* data, size_t length) {
  Wire.beginTransmission(address);
  Wire.write(data, length);
  return Wire.endTransmission() == 0;
}

bool i2cRead(uint8_t address, uint8_t* data, size_t length) {
  if (Wire.requestFrom(address, (uint8_t)length) != length) return false;
  for (size_t i = 0; i < length; i++) data[i] = Wire.read();
  return true;
}

bool i2cReadRegisters(uint8_t address, uint8_t reg, uint8_t* data, size_t length) {
  return i2cWrite(address, &reg, 1) && i2cRead(address, data, length);
}

// Sensirion CRC-8 (polynomial 0x31, init 0xFF)
uint8_t sensirionCrc(const uint8_t* data) {
  uint8_t crc = 0xFF;
  for (int i = 0; i < 2; i++) {
    crc ^= data[i];
    for (int b = 0; b < 8; b++) crc = (crc & 0x80) ? (crc << 1) ^ 0x31 : crc << 1;
  }
  return crc;
}

bool sensirionWordsOk(const uint8_t* data, int words) {
  for (int w = 0; w < words; w++) if (sensirionCrc(data + w * 3) != data[w * 3 + 2]) return false;
  return true;
}


// ---------- Sensirion SHT4x / SHT3x ----------

bool isSht4x(uint8_t address) {                 // "read serial number" answers with 2 CRC-checked words
  uint8_t cmd = 0x89, buf[6];
  if (!i2cWrite(address, &cmd, 1)) return false;
  delay(2);
  return i2cRead(address, buf, 6) && sensirionWordsOk(buf, 2);
}

bool isSht3x(uint8_t address) {                 // "read status register" answers with 1 CRC-checked word
  const uint8_t cmd[2] = {0xF3, 0x2D};
  uint8_t buf[3];
  if (!i2cWrite(address, cmd, 2)) return false;
  delay(2);
  return i2cRead(address, buf, 3) && sensirionWordsOk(buf, 1);
}

Climate readSensirion(uint8_t address, bool sht4x) {
  Climate c;
  uint8_t buf[6];
  if (sht4x) {
    uint8_t cmd = 0xFD;                           // measure, high precision
    if (!i2cWrite(address, &cmd, 1)) return c;
    delay(10);
  } else {
    const uint8_t cmd[2] = {0x24, 0x00};          // single shot, high repeatability
    if (!i2cWrite(address, cmd, 2)) return c;
    delay(16);
  }
  if (!i2cRead(address, buf, 6) || !sensirionWordsOk(buf, 2)) return c;
  uint16_t rawT = (buf[0] << 8) | buf[1];
  uint16_t rawH = (buf[3] << 8) | buf[4];
  c.temperature = -45.0f + 175.0f * rawT / 65535.0f;
  c.humidity = sht4x ? -6.0f + 125.0f * rawH / 65535.0f : 100.0f * rawH / 65535.0f;
  c.humidity = constrain(c.humidity, 0.0f, 100.0f);
  c.ok = true;
  return c;
}


// ---------- Sensirion SCD41 (CO2) ----------
//
// Power-cycled single shot mode: the sensor is woken up, measures twice (the
// first reading after waking is discarded, as the datasheet asks), and is
// powered down again, so it draws almost nothing while the ESP sleeps.
// A measurement takes 5 s; meanwhile the ESP waits in light sleep.

const uint8_t SCD41_ADDRESS = 0x62;

bool scdCommand(uint16_t cmd) {
  const uint8_t b[2] = {(uint8_t)(cmd >> 8), (uint8_t)cmd};
  return i2cWrite(SCD41_ADDRESS, b, 2);
}

bool scdCommandWithArg(uint16_t cmd, uint16_t arg) {
  uint8_t b[5] = {(uint8_t)(cmd >> 8), (uint8_t)cmd, (uint8_t)(arg >> 8), (uint8_t)arg, 0};
  b[4] = sensirionCrc(b + 2);
  return i2cWrite(SCD41_ADDRESS, b, 5);
}

bool scdRead(uint16_t cmd, uint16_t* words, int count) {
  if (!scdCommand(cmd)) return false;
  delay(2);
  uint8_t buf[9];
  if (!i2cRead(SCD41_ADDRESS, buf, count * 3) || !sensirionWordsOk(buf, count)) return false;
  for (int i = 0; i < count; i++) words[i] = (buf[i * 3] << 8) | buf[i * 3 + 1];
  return true;
}

void scdWakeUp() {
  scdCommand(0x36F6);              // the sensor does not acknowledge wake_up
  delay(30);
}

void scdPowerDown() {
  scdCommand(0x36E0);
}

bool isScd41() {                   // answers "get serial number" with 3 CRC-checked words
  scdWakeUp();                     // may still be powered down from before the reset
  uint16_t serial[3];
  bool found = scdRead(0x3682, serial, 3);
  if (found) scdPowerDown();
  return found;
}

// Waits without wasting battery: light sleep if neither Wi-Fi nor a PC on USB needs the ESP.
void waitMs(uint32_t ms) {
  if (WiFi.getMode() != WIFI_OFF || Serial.isPlugged()) { delay(ms); return; }
  Wire.end();
  esp_sleep_enable_timer_wakeup(ms * 1000ULL);
  esp_light_sleep_start();
  Wire.begin(SDA, SCL);
  Wire.setClock(100000);
}

Climate readScd41() {
  Climate c;
  scdWakeUp();
  uint16_t w[3] = {0, 0, 0};
  bool ok = false;
  for (int shot = 0; shot < 2; shot++) {          // shot 0 only stabilises the sensor
    if (!scdCommand(0x219D)) break;               // measure_single_shot
    waitMs(5000);
    ok = scdRead(0xEC05, w, 3);                   // read_measurement
    if (!ok) break;
  }
  scdPowerDown();
  if (!ok || w[0] == 0) return c;
  c.co2 = w[0];
  c.temperature = -45.0f + 175.0f * w[1] / 65535.0f;
  c.humidity = constrain(100.0f * w[2] / 65535.0f, 0.0f, 100.0f);
  c.ok = true;
  return c;
}

// Automatic self-calibration assumes a measurement every 5 minutes; its periods
// (in hours, multiples of 4) are counted in measurements. Scale them to the real
// interval, and write them to the sensor's EEPROM only when they changed.
void configureScd41(uint16_t minutes) {
  auto scaled = [&](float hours) {
    int v = (int)(hours * 5.0f / minutes / 4.0f + 0.5f) * 4;
    return (uint16_t)max(v, 4);
  };
  uint16_t initial = scaled(44), standard = scaled(156);   // defaults of the sensor
  scdWakeUp();
  uint16_t curInitial, curStandard;
  // older sensor firmware does not know these commands: then the defaults stay
  if (scdRead(0x2340, &curInitial, 1) && scdRead(0x234B, &curStandard, 1) &&
      (curInitial != initial || curStandard != standard)) {
    scdCommandWithArg(0x2445, initial);
    delay(2);
    scdCommandWithArg(0x244E, standard);
    delay(2);
    scdCommand(0x3615);            // persist_settings, survives power-down
    delay(800);
  }
  scdPowerDown();
}


// ---------- Aosong AHT20 ----------

Climate readAht20(uint8_t address) {
  Climate c;
  uint8_t status;
  if (i2cRead(address, &status, 1) && !(status & 0x08)) {          // not calibrated yet: initialise
    const uint8_t init[3] = {0xBE, 0x08, 0x00};
    i2cWrite(address, init, 3);
    delay(10);
  }
  const uint8_t trigger[3] = {0xAC, 0x33, 0x00};
  if (!i2cWrite(address, trigger, 3)) return c;
  uint8_t buf[6];
  bool ready = false;
  for (int i = 0; i < 10 && !ready; i++) {                          // typically ready after 80 ms
    delay(i == 0 ? 80 : 10);
    ready = i2cRead(address, buf, 6) && !(buf[0] & 0x80);
  }
  if (!ready) return c;
  uint32_t rawH = ((uint32_t)buf[1] << 12) | ((uint32_t)buf[2] << 4) | (buf[3] >> 4);
  uint32_t rawT = ((uint32_t)(buf[3] & 0x0F) << 16) | ((uint32_t)buf[4] << 8) | buf[5];
  c.humidity = rawH * 100.0f / 1048576.0f;
  c.temperature = rawT * 200.0f / 1048576.0f - 50.0f;
  c.ok = true;
  return c;
}


// ---------- Bosch BME280 / BMP280 ----------

uint8_t boschChipId(uint8_t address) {
  uint8_t id = 0;
  return i2cReadRegisters(address, 0xD0, &id, 1) ? id : 0;
}

// Compensation formulas from the Bosch datasheets (integer versions).
Climate readBosch(uint8_t address, bool withHumidity) {
  Climate c;
  uint8_t cal[26];
  if (!i2cReadRegisters(address, 0x88, cal, 26)) return c;
  auto u16 = [&](int i) { return (uint16_t)(cal[i] | (cal[i + 1] << 8)); };
  auto s16 = [&](int i) { return (int16_t)u16(i); };
  uint16_t T1 = u16(0);
  int16_t  T2 = s16(2), T3 = s16(4);

  if (withHumidity) {
    const uint8_t ctrlHum[2] = {0xF2, 0x01};                        // humidity oversampling x1
    i2cWrite(address, ctrlHum, 2);
  }
  const uint8_t ctrlMeas[2] = {0xF4, 0x25};                         // temp x1, pressure x1, forced mode
  if (!i2cWrite(address, ctrlMeas, 2)) return c;
  delay(12);

  uint8_t d[8];
  if (!i2cReadRegisters(address, 0xF7, d, withHumidity ? 8 : 6)) return c;
  int32_t adcT = ((int32_t)d[3] << 12) | ((int32_t)d[4] << 4) | (d[5] >> 4);
  int32_t var1 = ((((adcT >> 3) - ((int32_t)T1 << 1))) * T2) >> 11;
  int32_t var2 = (((((adcT >> 4) - (int32_t)T1) * ((adcT >> 4) - (int32_t)T1)) >> 12) * T3) >> 14;
  int32_t tFine = var1 + var2;
  c.temperature = ((tFine * 5 + 128) >> 8) / 100.0f;

  if (withHumidity) {
    uint8_t h1, h[7];
    if (!i2cReadRegisters(address, 0xA1, &h1, 1) || !i2cReadRegisters(address, 0xE1, h, 7)) return c;
    int16_t H2 = (int16_t)(h[0] | (h[1] << 8));
    uint8_t H3 = h[2];
    int16_t H4 = (int16_t)(((int8_t)h[3] * 16) | (h[4] & 0x0F));   // upper byte is signed
    int16_t H5 = (int16_t)(((int8_t)h[5] * 16) | (h[4] >> 4));
    int8_t  H6 = (int8_t)h[6];
    int32_t adcH = ((int32_t)d[6] << 8) | d[7];
    int32_t v = tFine - 76800;
    v = (((((adcH << 14) - ((int32_t)H4 << 20) - ((int32_t)H5 * v)) + 16384) >> 15) *
         (((((((v * H6) >> 10) * (((v * (int32_t)H3) >> 11) + 32768)) >> 10) + 2097152) * H2 + 8192) >> 14));
    v = v - (((((v >> 15) * (v >> 15)) >> 7) * (int32_t)h1) >> 4);
    v = v < 0 ? 0 : v > 419430400 ? 419430400 : v;
    c.humidity = (v >> 12) / 1024.0f;
  } else {
    c.humidity = -1;                                                 // BMP280 has no humidity sensor
  }
  // pressure, 64-bit integer formula from the datasheet
  uint16_t P1 = u16(6);
  int64_t P2 = s16(8), P3 = s16(10), P4 = s16(12), P5 = s16(14), P6 = s16(16), P7 = s16(18), P8 = s16(20), P9 = s16(22);
  int32_t adcP = ((int32_t)d[0] << 12) | ((int32_t)d[1] << 4) | (d[2] >> 4);
  int64_t p1 = (int64_t)tFine - 128000;
  int64_t p2 = p1 * p1 * P6 + ((p1 * P5) << 17) + (P4 << 35);
  p1 = ((p1 * p1 * P3) >> 8) + ((p1 * P2) << 12);
  p1 = ((((int64_t)1) << 47) + p1) * P1 >> 33;
  if (p1 != 0) {
    int64_t p = 1048576 - adcP;
    p = (((p << 31) - p2) * 3125) / p1;
    int64_t q1 = (P9 * (p >> 13) * (p >> 13)) >> 25;
    int64_t q2 = (P8 * p) >> 19;
    p = ((p + q1 + q2) >> 8) + (P7 << 4);                          // Pa * 256
    c.pressure = p / 25600.0f;                                       // hPa
  }
  c.ok = true;
  return c;
}


// ---------- Reed contact and battery ----------

// A changeover switch always drives the pin to GND or 3V3, so it ignores the weak
// internal pull resistors. A free pin follows them.
bool reedConnected(int pin) {
  pinMode(pin, INPUT_PULLDOWN);
  delay(3);
  int low = digitalRead(pin);
  pinMode(pin, INPUT_PULLUP);
  delay(3);
  int high = digitalRead(pin);
  pinMode(pin, INPUT);
  return !(low == LOW && high == HIGH);
}

// Pulls the pin briefly to one side, lets go and measures. A free pin keeps the
// charge and reads near 0 V or 3.3 V; the 1 MΩ divider pulls it straight back to
// half the battery voltage. 50 µs barely moves an optional 100 nF capacitor.
int pinMillivoltsAfterPull(int pin, bool up) {
  pinMode(pin, up ? INPUT_PULLUP : INPUT_PULLDOWN);
  delayMicroseconds(50);
  pinMode(pin, INPUT);
  return analogReadMilliVolts(pin);
}

bool batteryConnected(int pin) {
  analogReadMilliVolts(pin);                       // set up the ADC once
  int low  = pinMillivoltsAfterPull(pin, false);
  int high = pinMillivoltsAfterPull(pin, true);
  pinMode(pin, INPUT);
  // both readings agree and fit a LiPo (about 2.8–4.5 V through the 1:2 divider)
  return abs(high - low) < 200 && low > 1400 && high < 2300;
}

// ---------- Driver table ----------
// One entry per climate sensor, in detection order (the SCD41 first: it has to be
// woken up before it answers). Adding a sensor = one driver + one CLIMATE_INFO line.

struct ClimateDriver {
  ClimateSensor type;
  bool    (*detect)(uint8_t& address);        // finds the sensor, sets its address
  Climate (*read)(uint8_t address);
  void    (*configure)(uint16_t measureMinutes);   // optional, after a reset
};

bool presentAt(std::initializer_list<uint8_t> addresses, bool (*check)(uint8_t), uint8_t& found) {
  for (uint8_t a : addresses) if (i2cPresent(a) && check(a)) { found = a; return true; }
  return false;
}

bool isBme280(uint8_t a) { return boschChipId(a) == 0x60; }
bool isBmp280(uint8_t a) { uint8_t id = boschChipId(a); return id == 0x56 || id == 0x57 || id == 0x58; }

const ClimateDriver DRIVERS[] = {
  {ClimateSensor::SCD41,
   [](uint8_t& a) { if (!isScd41()) return false; a = SCD41_ADDRESS; return true; },
   [](uint8_t) { return readScd41(); }, configureScd41},
  {ClimateSensor::SHT4x,  [](uint8_t& a) { return presentAt({0x44, 0x45}, isSht4x, a); },
   [](uint8_t a) { return readSensirion(a, true); }, nullptr},
  {ClimateSensor::SHT3x,  [](uint8_t& a) { return presentAt({0x44, 0x45}, isSht3x, a); },
   [](uint8_t a) { return readSensirion(a, false); }, nullptr},
  {ClimateSensor::AHT20,  [](uint8_t& a) { return presentAt({0x38}, [](uint8_t) { return true; }, a); },
   readAht20, nullptr},
  {ClimateSensor::BME280, [](uint8_t& a) { return presentAt({0x76, 0x77}, isBme280, a); },
   [](uint8_t a) { return readBosch(a, true); }, nullptr},
  {ClimateSensor::BMP280, [](uint8_t& a) { return presentAt({0x76, 0x77}, isBmp280, a); },
   [](uint8_t a) { return readBosch(a, false); }, nullptr},
};

const ClimateDriver* driverFor(ClimateSensor type) {
  for (const ClimateDriver& d : DRIVERS) if (d.type == type) return &d;
  return nullptr;
}

void i2cBegin() {
  Wire.begin(SDA, SCL);
  Wire.setClock(100000);
}

void i2cEnd() {
  Wire.end();                      // pins back to inputs, nothing draws current in sleep
}

}  // namespace


Hardware detectHardware() {
  Hardware hw;
  hw.reed = reedConnected(REED_PIN);
  hw.battery = batteryConnected(BATTERY_PIN);
  i2cBegin();
  for (const ClimateDriver& d : DRIVERS) {
    if (d.detect(hw.address)) { hw.climate = d.type; break; }
  }
  i2cEnd();
  rtcHardware = hw;
  return hw;
}

Hardware& currentHardware() {
  return rtcHardware;
}

bool readContactOpen(const Hardware& hw) {
  if (!hw.reed) return false;
  pinMode(REED_PIN, INPUT);        // no pull-up needed, the changeover switch drives the pin
  delay(50);                       // let the contact settle in case it is just switching
  return digitalRead(REED_PIN) == HIGH;
}

int readBatteryMillivolts(const Hardware& hw) {
  if (!hw.battery) return -1;
  int sum = 0;
  for (int i = 0; i < 8; i++) sum += analogReadMilliVolts(BATTERY_PIN);
  return (sum / 8) * 2;            // times 2 because of the 1:2 voltage divider
}

Climate readClimate(const Hardware& hw) {
  const ClimateDriver* d = driverFor(hw.climate);
  if (!d) return Climate();
  i2cBegin();
  Climate c = d->read(hw.address);
  i2cEnd();
  if (!hw.hasHumidity()) c.humidity = -1;
  if (!hw.hasCo2()) c.co2 = -1;
  if (!hw.hasPressure()) c.pressure = -1;
  return c;
}

void configureClimate(const Hardware& hw, uint16_t measureMinutes) {
  const ClimateDriver* d = driverFor(hw.climate);
  if (!d || !d->configure) return;
  i2cBegin();
  d->configure(measureMinutes);
  i2cEnd();
}
