#if APP_AV_TEST
#include "rgb_test.h"
#include "board.h"
#include <Arduino.h>
#include <esp32-hal-rmt.h>
namespace rgb_test {
namespace {
State current;
unsigned step = 0;
uint32_t started = 0;
struct Color { const char *name; uint8_t r, g, b; };
constexpr Color colors[] = {{"red",12,0,0},{"green",0,12,0},{"blue",0,0,12},{"white",12,12,12},{"off",0,0,0}};
bool set(const Color &color) {
    // Keep storage alive even if a driver timeout leaves a transmission pending.
    static rmt_data_t data[25]{};
    if (!rmtTransmitCompleted(board::kRgbLedPin)) { ++current.errors; return false; }
    memset(data, 0, sizeof(data));
    const uint8_t grb[] = {color.g, color.r, color.b};
    unsigned index = 0;
    for (uint8_t channel : grb) for (int bit = 7; bit >= 0; --bit) {
        const bool one = channel & (1U << bit);
        data[index].level0 = 1;
        data[index].duration0 = one ? 8 : 4;
        data[index].level1 = 0;
        data[index++].duration1 = one ? 4 : 8;
    }
    data[24].duration0 = 3000; // 300 us LOW reset/latch, WS2812B-V5 compatible.
    data[24].duration1 = 1;
    if (!rmtWrite(board::kRgbLedPin, data, 25, 5)) { ++current.errors; return false; }
    current.color = color.name;
    return true;
}
}
void begin() {
    current.supported = board::kRgbLedPin >= 0;
    if (!current.supported) return;
    current.ready = rmtInit(board::kRgbLedPin, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000);
    if (!current.ready) { ++current.errors; return; }
    current.ready = set(colors[4]);
}
bool start() {
    if (!current.ready || current.running) return false;
    ++current.runs;
    step = 0;
    current.running = set(colors[step]);
    started = millis();
    return current.running;
}
void stop() { current.running = false; if (current.ready) set(colors[4]); }
void update() {
    if (!current.running || uint32_t(millis() - started) < 800) return;
    if (++step == 5) { current.running = false; ++current.completed; return; }
    started = millis();
    if (!set(colors[step])) { current.running = false; set(colors[4]); }
}
const State &state() { return current; }
void printReport() {
    Serial.printf("RGB status: supported=%u ready=%u running=%u runs=%lu completed=%lu errors=%lu color=%s pin=%d brightness=12/255\n",
        current.supported, current.ready, current.running, (unsigned long)current.runs,
        (unsigned long)current.completed, (unsigned long)current.errors, current.color, board::kRgbLedPin);
}
}
#endif
