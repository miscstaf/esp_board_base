#pragma once
#if APP_AV_TEST
#include <stdint.h>
namespace rgb_test {
struct State {
    bool supported = false, ready = false, running = false;
    uint32_t runs = 0, completed = 0, errors = 0;
    const char *color = "off";
};
void begin();
bool start();
void stop();
void update();
const State &state();
void printReport();
}
#endif
