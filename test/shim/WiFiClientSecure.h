#pragma once
#include "WiFi.h"
struct WiFiClientSecure : WiFiClient { bool bundle = false; void setCACertBundle(const uint8_t*, size_t n) { bundle = n > 0; } };
