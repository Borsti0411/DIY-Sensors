// SPDX-License-Identifier: CC-BY-NC-SA-4.0
// Copyright (c) 2027 Borsti0411 – https://github.com/Borsti0411/DIY-Sensors
//
// Setup mode: the sensor opens its own Wi-Fi access point ("DIY-Sensor-XXXX",
// WPA2 password from the settings, default "diysensor") with a setup assistant
// at http://192.168.4.1 to enter all settings, in English or German, and to test
// the connection before saving.
#pragma once
#include "hardware.h"
#include "outputs.h"
#include "settings.h"

// Runs the access point and web form. After the settings are saved the ESP
// restarts. Returns only when nobody used the page for `timeoutMinutes`.
// `readSensors` returns a fresh report for the given hardware; the page shows it
// and the test sends it.
void runSetupPortal(const Settings& current, int timeoutMinutes, Report (*readSensors)(const Hardware&));
