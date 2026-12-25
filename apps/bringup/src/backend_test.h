#pragma once
#include <stdint.h>

namespace backend_test {
struct State {
    bool ready = false, valid = false, online = false, pending = false;
    bool enabled = false;
    float value = 0;
    uint32_t revision = 0, generation = 0, last_success_ms = 0;
    uint32_t gets = 0, puts = 0, errors = 0;
    int status = 0;
    char note[64] = "Starting backend worker";
};
bool begin();
void update();
const State &state();
bool requestRefresh();
bool requestEnabled(bool enabled);
bool commandPending();
bool protocolCheck();
void printReport();
}
