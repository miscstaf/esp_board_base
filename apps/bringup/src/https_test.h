#pragma once
#include <stdint.h>

namespace https_test {
struct State {
    bool ready = false, pending = true, clock_valid = false, dns = false;
    bool verified = false, rejected = false, passed = false;
    bool date_checked = false, expired_date = false;
    bool clock_reset = false, ntp_sync = false;
    uint32_t generation = 0, runs = 0, passes = 0, errors = 0;
    uint32_t bytes = 0, duration_ms = 0;
    int status = 0, tls_error = 0, reject_error = 0;
    int64_t epoch = 0;
    char note[64] = "Waiting for Wi-Fi";
};
bool begin();
void update();
bool requestRun(bool fresh_clock = false);
const State &state();
void printReport();
}
