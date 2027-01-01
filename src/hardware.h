// SPDX-License-Identifier: CC-BY-NC-SA-4.0
// Copyright (c) 2027 Borsti0411 – https://github.com/Borsti0411/DIY-Sensors
//
// Finds out what is connected, so one firmware serves contact sensors,
// climate sensors, battery monitors and any combination:
//
//   Reed changeover switch on D2  – detected because it always drives the pin
//                                   (a free pin follows the internal pull-up/-down)
//   Climate sensor on I2C D4/D5   – SCD41 with CO2 (0x62), SHT4x, SHT3x (0x44/0x45),
//                                   AHT20 (0x38), BME280, BMP280 (0x76/0x77)
//   Battery divider on D1         – detected because the divider holds the pin at
//                                   half the battery voltage (a free pin follows
//                                   the internal pull-up/-down)
//
// Detection runs after a reset or power-on; the result is kept in RTC memory
// for the following deep-sleep wake-ups.
#pragma once
#include <Arduino.h>

enum class ClimateSensor : uint8_t { None, SHT4x, SHT3x, AHT20, BME280, BMP280, SCD41 };

// What each climate sensor can measure, indexed by ClimateSensor.
// The drivers (detection and reading) are in one table in hardware.cpp.
struct ClimateInfo { const char* name; bool humidity; bool co2; bool pressure; };
constexpr ClimateInfo CLIMATE_INFO[] = {
  {"",       false, false, false},   // None
  {"SHT4x",  true,  false, false},
  {"SHT3x",  true,  false, false},
  {"AHT20",  true,  false, false},
  {"BME280", true,  false, true},
  {"BMP280", false, false, true},    // temperature and pressure only
  {"SCD41",  true,  true,  false},
};
inline const ClimateInfo& climateInfo(ClimateSensor s) { return CLIMATE_INFO[(int)s]; }
inline const char* climateSensorName(ClimateSensor s) { return climateInfo(s).name; }   // "" for none

const uint8_t REED_PIN    = 2;        // D2, must be an LP GPIO (0–7) for deep-sleep wake-up
const uint8_t BATTERY_PIN = 1;        // D1, 1:2 voltage divider

struct Hardware {
  bool          reed = false;
  ClimateSensor climate = ClimateSensor::None;
  uint8_t       address = 0;          // I2C address of the climate sensor
  bool          battery = false;

  bool hasClimate() const { return climate != ClimateSensor::None; }
  bool hasHumidity() const { return climateInfo(climate).humidity; }
  bool hasCo2() const { return climateInfo(climate).co2; }
  bool hasPressure() const { return climateInfo(climate).pressure; }
  // Wakes up at the measurement interval: with a climate sensor, or as a pure battery monitor
  bool measuresPeriodically() const { return hasClimate() || (battery && !reed); }
};

struct Climate {
  bool  ok = false;
  float temperature = 0;          // °C
  float humidity = -1;            // % relative humidity, -1 = sensor cannot measure it
  int   co2 = -1;                 // ppm, -1 = sensor cannot measure it
  float pressure = -1;            // hPa, -1 = sensor cannot measure it
};

Hardware detectHardware();                             // after a reset
Hardware& currentHardware();                           // detected or remembered result

bool    readContactOpen(const Hardware& hardware);
int     readBatteryMillivolts(const Hardware& hardware);   // -1 without battery measurement
Climate readClimate(const Hardware& hardware);   // SCD41: takes about 10 s

// SCD41: adapts the self-calibration to the measurement interval (after a reset).
void configureClimate(const Hardware& hardware, uint16_t measureMinutes);
