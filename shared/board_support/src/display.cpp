#include "board/display.h"
#include "board.h"
#include <Arduino.h>
#include <TFT_eSPI.h>

namespace board_display {
namespace {
TFT_eSPI lcd;
bool initialized = false, pwm = false;
uint8_t value = 128, level = 0;
constexpr uint8_t levels[] = {128, 255, 0, 64};
bool previous = HIGH, stable = HIGH;
uint32_t changed = 0;
}
TFT_eSPI &panel() { return lcd; }
bool ready() { return initialized; }
int width() { return lcd.width(); }
int height() { return lcd.height(); }
void setBrightness(uint8_t next) {
    value = pwm ? next : (next == 0 ? 0 : 255);
    if (pwm) ledcWrite(board::kBacklightPin, board::kBacklightActiveHigh ? value : 255 - value);
    else digitalWrite(board::kBacklightPin, (value > 0) == board::kBacklightActiveHigh ? HIGH : LOW);
    Serial.printf("Backlight: %u%% (%s)\n", (value * 100U + 127U) / 255U,
                  pwm ? "PWM" : "digital fallback");
}
uint8_t brightness() { return value; }
void nextBrightness() { level = (level + 1U) % 4; setBrightness(levels[level]); }
bool begin() {
    if (initialized) return true;
    if (board::kAmplifierEnablePin >= 0) {
        pinMode(board::kAmplifierEnablePin, OUTPUT);
        digitalWrite(board::kAmplifierEnablePin, board::kAmplifierDisabledHigh ? HIGH : LOW);
    }
    pinMode(board::kBacklightPin, OUTPUT);
    digitalWrite(board::kBacklightPin, board::kBacklightActiveHigh ? LOW : HIGH);
    if (board::kBootPin >= 0) {
        pinMode(board::kBootPin, INPUT_PULLUP);
        previous = stable = digitalRead(board::kBootPin);
    }
    lcd.init();
    digitalWrite(board::kBacklightPin, board::kBacklightActiveHigh ? LOW : HIGH);
    lcd.setRotation(board::kRotation);
    board::configureDisplay(lcd);
    pwm = ledcAttach(board::kBacklightPin, 5000, 8);
    if (!pwm) Serial.println("Backlight PWM: FAIL; using digital on/off fallback");
    setBrightness(levels[level]);
    initialized = true;
    return true;
}
bool updateButton() {
    if (!initialized || board::kBootPin < 0) return false;
    const uint32_t now = millis();
    const bool button = digitalRead(board::kBootPin);
    if (button != previous) { previous = button; changed = now; }
    if (button != stable && now - changed >= 30U) {
        stable = button;
        if (button == LOW) { nextBrightness(); return true; }
    }
    return false;
}
void flushPixels(int x, int y, int w, int h, uint16_t *pixels) {
    if (!initialized || w <= 0 || h <= 0) return;
    lcd.startWrite();
    lcd.setAddrWindow(x, y, w, h);
    lcd.pushColors(pixels, static_cast<uint32_t>(w) * h, true);
    lcd.endWrite();
}
}
