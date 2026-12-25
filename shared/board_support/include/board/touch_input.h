#pragma once

#include <stdint.h>

namespace touch_input {

struct State {
    bool ready = false;
    bool valid = false;
    bool pressed = false;
    uint8_t points = 0;
    uint16_t raw_x = 0;
    uint16_t raw_y = 0;
    uint16_t x = 0;
    uint16_t y = 0;
    uint32_t presses = 0;
    uint32_t releases = 0;
    uint32_t errors = 0;
    uint32_t revision = 0;
};

void begin();
void update();
const State &state();
void printReport();

}  // namespace touch_input
