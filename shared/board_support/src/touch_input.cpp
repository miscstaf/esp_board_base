#include "board/touch_input.h"
#include "board/shared_i2c.h"
#include "board.h"
#include "diagnostics/geometry.h"

#include <Arduino.h>
#include <Wire.h>

namespace touch_input {
namespace {

constexpr uint8_t kAddress = board::kTouchAddress;
constexpr int kSdaPin = board::kTouchSdaPin;
constexpr int kSclPin = board::kTouchSclPin;
constexpr int kResetPin = board::kTouchResetPin;
constexpr int kInterruptPin = board::kTouchInterruptPin;
State current;
bool bus_ready = false;
uint32_t last_poll_ms = 0;
uint32_t poll_interval_ms = 20;
uint32_t successful_reads = 0;

bool probe(uint8_t address) {
    shared_i2c::Lock lock;
    if (!lock) return false;
    Wire.beginTransmission(address);
    return Wire.endTransmission() == 0;
}

// FT6336 register 0x02 is TD_STATUS, followed by the first point's XH/XL/YH/YL.
// Reference: https://github.com/placidanomaly/ES3C28P/blob/main/src/es3c28p.cpp
bool readFrame(uint8_t (&frame)[5]) {
    shared_i2c::Lock lock;
    if (!lock) return false;
    Wire.beginTransmission(kAddress);
    Wire.write(0x02);
    if (Wire.endTransmission(false) != 0 ||
        Wire.requestFrom(kAddress, sizeof(frame)) != sizeof(frame)) {
        return false;
    }
    for (auto &value : frame) {
        value = static_cast<uint8_t>(Wire.read());
    }
    return true;
}

void readFailure() {
    current.valid = false;
    current.pressed = false;
    current.points = 0;
    ++current.errors;
    ++current.revision;
    // Retry a failed bus less often; keep BOOT, display and serial responsive.
    poll_interval_ms = 250;
}

}  // namespace

void begin() {
    if (!board::kTouchEnabled) {
        Serial.println("Touch: SKIP (disabled in board profile)");
        return;
    }
    if (kInterruptPin >= 0) pinMode(kInterruptPin, INPUT_PULLUP);
    if (kResetPin >= 0) {
        pinMode(kResetPin, OUTPUT);
        digitalWrite(kResetPin, LOW);
        delay(10);
        digitalWrite(kResetPin, HIGH);
        delay(100);
    }
    bus_ready = shared_i2c::begin();
    if (!bus_ready) {
        Serial.println("Touch I2C initialization: FAIL");
        return;
    }
    Wire.setTimeOut(5);
    // Only probe the two documented onboard devices on the shared I2C bus.
    const bool codec_ack = board::kCodecAddress >= 0 && probe(board::kCodecAddress);
    current.ready = probe(kAddress);
    ++current.revision;
    Serial.printf("I2C probes: codec=%s, touch 0x%02X=%s (SDA=%d SCL=%d)\n",
                  board::kCodecAddress < 0 ? "SKIP" : codec_ack ? "ACK" : "missing",
                  kAddress, current.ready ? "ACK" : "missing", kSdaPin, kSclPin);
    poll_interval_ms = current.ready ? 20 : 1000;
    last_poll_ms = millis() - poll_interval_ms;
    update();
}

void update() {
    const uint32_t now = millis();
    if (!bus_ready || now - last_poll_ms < poll_interval_ms) {
        return;
    }
    last_poll_ms = now;
    if (!current.ready) {
        if (!probe(kAddress)) {
            return;
        }
        current.ready = true;
        ++current.revision;
    }
    uint8_t frame[5];
    if (!readFrame(frame)) {
        readFailure();
        return;
    }
    const uint8_t points = frame[0] & 0x0F;
    const uint16_t raw_x = ((frame[1] & 0x0F) << 8) | frame[2];
    const uint16_t raw_y = ((frame[3] & 0x0F) << 8) | frame[4];
    diagnostics::Point mapped{current.x, current.y};
    const int width = board::kRotation % 2 ? TFT_HEIGHT : TFT_WIDTH;
    const int height = board::kRotation % 2 ? TFT_WIDTH : TFT_HEIGHT;
    if (points > 2 || (points > 0 && !diagnostics::mapTouch(
            raw_x, raw_y, board::kTouchRawWidth, board::kTouchRawHeight,
            width, height, board::kTouchSwapXY, board::kTouchInvertX,
            board::kTouchInvertY, mapped))) {
        // Preserve invalid coordinates for diagnosis rather than clamping them
        // into an apparently valid edge touch.
        current.raw_x = raw_x;
        current.raw_y = raw_y;
        readFailure();
        return;
    }
    ++successful_reads;
    poll_interval_ms = 20;
    const bool pressed = points > 0;
    const bool changed = !current.valid || current.pressed != pressed ||
                         current.points != points ||
                         (pressed && (current.raw_x != raw_x || current.raw_y != raw_y));
    if (pressed && !current.pressed) {
        ++current.presses;
    } else if (!pressed && current.pressed) {
        ++current.releases;
    }
    current.valid = true;
    current.pressed = pressed;
    current.points = points;
    if (pressed) {
        current.raw_x = raw_x;
        current.raw_y = raw_y;
        // Mapping is configured alongside the board's display orientation.
        current.x = mapped.x;
        current.y = mapped.y;
    }
    if (changed) {
        ++current.revision;
    }
}

const State &state() {
    return current;
}

void printReport() {
    if (!board::kTouchEnabled) {
        Serial.println("Touch: SKIP (disabled in board profile)");
        return;
    }
    Serial.printf("Touch: ready=%u valid=%u pressed=%u points=%u raw=(%u,%u) mapped=(%u,%u)\n",
                  current.ready, current.valid, current.pressed, current.points,
                  current.raw_x, current.raw_y, current.x, current.y);
    Serial.printf("Touch counts: presses=%lu releases=%lu errors=%lu reads=%lu\n",
                  static_cast<unsigned long>(current.presses),
                  static_cast<unsigned long>(current.releases),
                  static_cast<unsigned long>(current.errors),
                  static_cast<unsigned long>(successful_reads));
}

}  // namespace touch_input
