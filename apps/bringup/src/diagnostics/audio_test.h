#pragma once
#if APP_AV_TEST
#include <stdint.h>
namespace audio_test {
struct State {
    bool supported = false, ready = false, pending = false, amplifier = false;
    bool codec_ok = false, tx_ok = false, rx_ok = false;
    uint16_t chip_id = 0;
    uint32_t revision = 0, runs = 0, tones = 0, recordings = 0, errors = 0;
    uint32_t frames = 0, peak = 0, rms = 0, max_rms = 0, clipped = 0;
    uint32_t tx_bytes = 0, rx_bytes = 0;
    char note[64] = "Ready for a short test";
};
bool begin();
bool requestTone();
bool requestMic();
void requestStop();
void update();
const State &state();
void printReport();
}
#endif
