#pragma once
#include <stdint.h>

namespace board {
constexpr const char *kId = "es3c28p";
constexpr const char *kName = "ES3C28P";
constexpr uint32_t kExpectedFlashBytes = 16U * 1024U * 1024U;
// Zero means no PSRAM fitted: report SKIP for the allocation test.
constexpr uint32_t kExpectedPsramBytes = 8U * 1024U * 1024U;
constexpr int kBootPin = 0;
constexpr int kBacklightPin = 45;
constexpr bool kBacklightActiveHigh = true;
constexpr int kAmplifierEnablePin = 1;  // -1 when absent
constexpr bool kAmplifierDisabledHigh = true;
constexpr int kRgbLedPin = 42;  // WS2812B, GRB order; -1 skips RGB test
constexpr bool kAudioEnabled = true;  // ES8311 adapter; false skips audio
constexpr int kAudioMclkPin = 4;
constexpr int kAudioBclkPin = 5;
constexpr int kAudioWsPin = 7;
constexpr int kAudioDoutPin = 8;  // ESP32 -> codec DSDIN
constexpr int kAudioDinPin = 6;   // codec ASDOUT -> ESP32
constexpr int kRotation = 0;

// This profile uses the FT6336 driver. Other controllers need another adapter
// implementing touch_input.h; changing an address does not change the driver.
constexpr bool kTouchEnabled = true;
constexpr uint8_t kTouchAddress = 0x38;
constexpr int kCodecAddress = 0x18;  // -1 skips the optional codec probe
constexpr int kTouchSdaPin = 16;
constexpr int kTouchSclPin = 15;
constexpr int kTouchResetPin = 18;  // -1 when absent
constexpr int kTouchInterruptPin = 17;  // -1 when absent
constexpr uint16_t kTouchRawWidth = 240;
constexpr uint16_t kTouchRawHeight = 320;
constexpr bool kTouchSwapXY = false;
constexpr bool kTouchInvertX = false;
constexpr bool kTouchInvertY = false;
}
