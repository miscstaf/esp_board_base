// SPDX-FileCopyrightText: 2015-2026 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
// Fixed-format adaptation of Espressif esp-bsp/components/es8311/es8311.c.
// Replaces legacy IDF I2C calls with guarded Arduino Wire on the shared bus.
#include "board/es8311_audio.h"
#include "board/shared_i2c.h"
#include "board.h"
#include "diagnostics/audio_signal.h"
#include <Arduino.h>
#include <Wire.h>

namespace es8311_audio {
namespace {
bool write(uint8_t reg, uint8_t value) {
    shared_i2c::Lock lock;
    if (!lock) return false;
    Wire.beginTransmission(board::kCodecAddress);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}
bool read(uint8_t reg, uint8_t &value) {
    shared_i2c::Lock lock;
    if (!lock) return false;
    Wire.beginTransmission(board::kCodecAddress);
    Wire.write(reg);
    if (Wire.endTransmission(false) || Wire.requestFrom(static_cast<uint8_t>(board::kCodecAddress), size_t(1)) != 1)
        return false;
    value = Wire.read();
    return true;
}
}
bool mute(bool value) {
    uint8_t reg;
    return read(0x31, reg) && write(0x31, value ? reg | 0x60 : reg & ~0x60);
}
bool configure(uint16_t &chip_id) {
    uint8_t high, low;
    if (!read(0xFD, high) || !read(0xFE, low)) return false;
    chip_id = (uint16_t(high) << 8) | low;
    if (chip_id != 0x8311 || !write(0x00, 0x1F)) return false;
    delay(20);  // Worker only: codec reset settling time.
    // Espressif's 4096000 Hz MCLK / 16000 Hz coefficient row:
    // pre_div=1, mult=0, ADC/DAC div=1, OSR=16, LRCK=255, BCLK div=4.
    const uint8_t setup[][2] = {
        {0x00,0x00}, {0x00,0x80}, {0x01,0x3F},
        {0x02,0x00}, {0x03,0x10}, {0x04,0x10}, {0x05,0x00},
        {0x06,0x03}, {0x07,0x00}, {0x08,0xFF},
        {0x09,0x0C}, {0x0A,0x0C},  // Slave, Philips I2S, 16-bit input/output.
        {0x0D,0x01}, {0x0E,0x02}, {0x12,0x00}, {0x13,0x10},
        {0x1C,0x6A}, {0x37,0x08},  // DC cancellation; EQ bypass.
        {0x17,0xC8}, {0x14,0x1A}, {0x16,audio_signal::kAdcGain}, // Analog microphone.
        {0x32,audio_signal::kDacVolume}, {0x31,0x60} // -7.5 dB DAC and initially muted.
    };
    for (const auto &setting : setup) if (!write(setting[0], setting[1])) return false;
    // Read back every configuration write, rather than trusting ACK alone.
    for (const auto &setting : setup) {
        if (setting[0] == 0x00) continue;  // Reset/power command is not static.
        uint8_t value;
        if (!read(setting[0], value) || value != setting[1]) return false;
    }
    return true;
}
}
