#include <Arduino.h>
#include "board.h"
#include "secrets/protocol.h"
#include "secrets/store.h"
namespace {
char line[device_secrets::kMaxLine + 1] = {};
size_t used = 0;
bool overflow = false;
uint32_t lastByte = 0;
struct Store {
    bool wifi(const char *ssid, const char *password) { return device_secrets::saveWifi(ssid, password); }
    bool has(const char *app, const char *key) { return device_secrets::present(app, key); }
    bool remove(const char *app, const char *key) { return device_secrets::remove(app, key); }
    bool set(const char *app, const char *key, const void *value, size_t n) { return device_secrets::write(app, key, value, n); }
} store;
void clear() { memset(line, 0, sizeof(line)); used = 0; overflow = false; }
}
void setup() {
    // Provisioning owns USB exclusively. No radio, UI or secret logging.
    pinMode(board::kBacklightPin, OUTPUT);
    digitalWrite(board::kBacklightPin, board::kBacklightActiveHigh ? LOW : HIGH);
    if (board::kAmplifierEnablePin >= 0) {
        pinMode(board::kAmplifierEnablePin, OUTPUT);
        digitalWrite(board::kAmplifierEnablePin, board::kAmplifierDisabledHigh ? HIGH : LOW);
    }
    Serial.setTxTimeoutMs(0);
    Serial.begin(115200);
}
void loop() {
    if ((used || overflow) && millis() - lastByte > 5000) clear();
    for (unsigned i = 0; i < 128 && Serial.available(); ++i) {
        const char c = Serial.read();
        lastByte = millis();
        if (c == '\n') {
            Serial.println(overflow ? "SP1 ERROR" : device_secrets::execute(line, store));
            clear();
        } else if (c != '\r') {
            if (c == 0 || used == device_secrets::kMaxLine) overflow = true;
            if (!overflow) line[used++] = c;
        }
    }
    delay(5);
}
