#pragma once
#include "IPAddress.h"
struct DNSServer { void start(int, const char*, IPAddress) {} void stop() {} void processNextRequest() {} };
