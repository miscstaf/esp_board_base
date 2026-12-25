#pragma once
#include <stdint.h>
namespace es8311_audio {
// Fixed diagnostic format: 16 kHz, stereo I2S slots, 16 bits, MCLK=256*Fs.
bool configure(uint16_t &chip_id);
bool mute(bool value);
}
