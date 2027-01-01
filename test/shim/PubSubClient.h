#pragma once
#include "WiFi.h"
#define MQTT_CONNECTION_TIMEOUT -4
#define MQTT_CONNECT_FAILED -2
#define MQTT_CONNECT_BAD_CREDENTIALS 4
#define MQTT_CONNECT_UNAUTHORIZED 5
extern int fakeMqttState;
struct PubSubClient {
  void setBufferSize(int) {}
  bool publish(const char*, const char*, bool) { return true; }
  void loop() {}
  PubSubClient(WiFiClient&) {}
  void setServer(const char*, int) {}
  bool connect(const char*) { return fakeMqttState == 0; }
  bool connect(const char*, const char*, const char*) { return fakeMqttState == 0; }
  int state() { return fakeMqttState; }
  void disconnect() {}
};
