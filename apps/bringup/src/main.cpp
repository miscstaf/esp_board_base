#include <Arduino.h>
#include <esp_arduino_version.h>
#include <esp_flash.h>
#include <esp_heap_caps.h>
#include <esp_psram.h>
#include <esp_random.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sdkconfig.h>

#include "diagnostics/display_test.h"
#include "diagnostics/memory_test.h"
#include "diagnostics/lvgl_test.h"
#include "diagnostics/serial_command.h"
#include "network/wifi_service.h"
#if APP_AV_TEST
#include "diagnostics/rgb_test.h"
#include "diagnostics/audio_test.h"
#endif
#if APP_BACKEND_TEST
#include "backend_test.h"
#include "network/application_config.h"
#endif
#if APP_HTTPS_TEST
#include "https_test.h"
#endif
#include "board.h"
#include "board/touch_input.h"

namespace {

using board::kExpectedFlashBytes;
using board::kExpectedPsramBytes;
constexpr uint32_t kHeartbeatMs = 5000;
bool psram_test_passed = false;
uint32_t last_heartbeat_ms = 0;
uint32_t previous_loop_us = 0;
uint32_t maximum_loop_gap_us = 0;
uint32_t loop_count = 0;
uint32_t session_id = 0;
diagnostics::SerialCommand serial_command;

const char *resetReasonName(esp_reset_reason_t reason) {
    switch (reason) {
        case ESP_RST_POWERON: return "power on";
        case ESP_RST_EXT: return "external reset";
        case ESP_RST_SW: return "software reset";
        case ESP_RST_PANIC: return "panic";
        case ESP_RST_INT_WDT: return "interrupt watchdog";
        case ESP_RST_TASK_WDT: return "task watchdog";
        case ESP_RST_WDT: return "watchdog";
        case ESP_RST_DEEPSLEEP: return "deep sleep wake";
        case ESP_RST_BROWNOUT: return "brownout";
        case ESP_RST_SDIO: return "SDIO reset";
        default: return "other/unknown";
    }
}

void printHeapReport() {
    constexpr uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    Serial.printf("Internal heap: free=%u, minimum=%u, largest block=%u bytes\n",
                  static_cast<unsigned>(heap_caps_get_free_size(caps)),
                  static_cast<unsigned>(heap_caps_get_minimum_free_size(caps)),
                  static_cast<unsigned>(heap_caps_get_largest_free_block(caps)));
    Serial.printf("PSRAM: physical=%u, heap total=%u, free=%u bytes\n",
                  static_cast<unsigned>(esp_psram_get_size()),
                  static_cast<unsigned>(ESP.getPsramSize()),
                  static_cast<unsigned>(ESP.getFreePsram()));
}

void printReport() {
    Serial.printf("\n=== %s hardware diagnostics ===\n", board::kName);
    Serial.printf("Board: %s\n", board::kId);
    Serial.printf("Session: %08lx\n", static_cast<unsigned long>(session_id));
    Serial.printf("Uptime: %lu ms\n", static_cast<unsigned long>(millis()));
#if APP_HTTPS_TEST
    Serial.printf("Build: hardware-suite-v6-https (%s %s)\n", __DATE__, __TIME__);
#elif APP_BACKEND_TEST
    Serial.printf("Build: hardware-suite-v5-backend (%s %s)\n", __DATE__, __TIME__);
#else
    Serial.printf("Build: %s (%s %s)\n", BRINGUP_BUILD_ID, __DATE__, __TIME__);
#endif
    Serial.printf("Arduino core: %s; ESP-IDF: %s; FreeRTOS: %s\n",
                  ESP_ARDUINO_VERSION_STR, ESP.getSdkVersion(), tskKERNEL_VERSION_NUMBER);
    Serial.printf("Chip: %s, revision=%u, cores=%u, CPU=%u MHz\n",
                  ESP.getChipModel(), static_cast<unsigned>(ESP.getChipRevision()),
                  static_cast<unsigned>(ESP.getChipCores()),
                  static_cast<unsigned>(ESP.getCpuFreqMHz()));
    const auto reset_reason = esp_reset_reason();
    Serial.printf("Reset reason: %s (%d)\n", resetReasonName(reset_reason),
                  static_cast<int>(reset_reason));

    uint32_t configured_flash = 0;
    uint32_t physical_flash = 0;
    const esp_err_t configured_error = esp_flash_get_size(nullptr, &configured_flash);
    const esp_err_t physical_error = esp_flash_get_physical_size(nullptr, &physical_flash);
    Serial.printf("Flash configured: %u bytes (%s)\n",
                  static_cast<unsigned>(configured_flash), esp_err_to_name(configured_error));
    Serial.printf("Flash detected:   %u bytes (%s)\n",
                  static_cast<unsigned>(physical_flash), esp_err_to_name(physical_error));
    Serial.printf("Flash size check: %s (expected %u bytes)\n",
                  configured_error == ESP_OK && physical_error == ESP_OK &&
                          configured_flash == kExpectedFlashBytes &&
                          physical_flash == kExpectedFlashBytes ? "PASS" : "FAIL",
                  static_cast<unsigned>(kExpectedFlashBytes));
    Serial.printf("Flash mode enum: %u; frequency: %u MHz\n",
                  static_cast<unsigned>(ESP.getFlashChipMode()),
                  static_cast<unsigned>(ESP.getFlashChipSpeed() / 1000000U));
    Serial.printf("PSRAM size check: %s (expected %u bytes)\n",
                  esp_psram_get_size() == kExpectedPsramBytes ? "PASS" : "FAIL",
                  static_cast<unsigned>(kExpectedPsramBytes));
    printHeapReport();
    Serial.printf("Loop timing: maximum gap=%lu us; iterations=%lu\n",
                  static_cast<unsigned long>(maximum_loop_gap_us),
                  static_cast<unsigned long>(loop_count));
    Serial.printf("Last 64 KiB PSRAM test: %s\n", kExpectedPsramBytes == 0 ? "SKIP" : psram_test_passed ? "PASS" : "FAIL/not run");
    touch_input::printReport();
    display_test::printReport();
    lvgl_test::printReport();
    connectivity::printReport();
#if APP_AV_TEST
    Serial.println("Peripheral suite: RGB and ES8311 speaker/microphone");
    rgb_test::printReport();
    audio_test::printReport();
    Serial.println("Peripheral commands: 1 RGB, 2 speaker tones, 3 mic level, 4 page, 5 stop; Enter required");
#endif
#if APP_BACKEND_TEST
    backend_test::printReport();
    Serial.println("Backend commands: e page, g refresh, j confirmed ON, k confirmed OFF, h protocol check");
    Serial.println(*app_config::kWifiSsid
        ? "Wi-Fi defaults: pre-flashed; saved user network takes priority."
        : "Wi-Fi defaults: device-stored; provision once or use touchscreen setup.");
#else
    Serial.println("Wi-Fi: saved user network reconnects at startup; audio remains disabled.");
#endif
#if APP_HTTPS_TEST
    https_test::printReport();
    Serial.println("HTTPS commands: i page, n TLS check, f fresh clock/TLS, l drop link, a reconnect defaults");
#endif
    Serial.println("Commands: r report, t PSRAM, u LVGL, v UI check, w Wi-Fi, s scan, o stop, z Wi-Fi storage check, b brightness, p touch, x clear, c colors, d pattern");
    Serial.println("BOOT button cycles brightness: 50%, 100%, off, 25%.");
    Serial.println("Serial input: one command per line; press Enter.");
    Serial.println("q resumes the selected network after Stop.");
}


}  // namespace

void setup() {
    // Keep the amplifier disabled; display initialization controls the backlight.
    if (board::kAmplifierEnablePin >= 0) {
        pinMode(board::kAmplifierEnablePin, OUTPUT);
        digitalWrite(board::kAmplifierEnablePin, board::kAmplifierDisabledHigh ? HIGH : LOW);
    }
    pinMode(board::kBacklightPin, OUTPUT);
    digitalWrite(board::kBacklightPin, board::kBacklightActiveHigh ? LOW : HIGH);

    // USB can remain enumerated after the host stops reading. HWCDC's default
    // 100 ms TX timeout can retry 20 times per write when its buffer fills.
    // Debug output is best effort: a closed/stalled monitor must not stop UI.
    Serial.setTxBufferSize(4096);
    Serial.setTxTimeoutMs(0);
    Serial.begin(115200);
    session_id = esp_random();
    psram_test_passed = memory_test::run();
    touch_input::begin();
#if APP_AV_TEST
    rgb_test::begin();
    audio_test::begin();
#endif
    display_test::begin();
    lvgl_test::begin();
    // Finish the first paint before radio startup competes for CPU/cache time.
    // LVGL still records that paint in its handler timing measurements.
    lvgl_test::update();
#if APP_BACKEND_TEST
    connectivity::begin(app_config::kWifiSsid, app_config::kWifiPassword);
#else
    connectivity::begin();
#endif
#if APP_BACKEND_TEST
    backend_test::begin();
#endif
#if APP_HTTPS_TEST
    https_test::begin();
#endif
    printReport();
    last_heartbeat_ms = millis();
}

void loop() {
    const uint32_t now_us = micros();
    if (loop_count > 0) {
        const uint32_t gap_us = now_us - previous_loop_us;
        if (gap_us > maximum_loop_gap_us) {
            maximum_loop_gap_us = gap_us;
        }
    }
    previous_loop_us = now_us;
    ++loop_count;

    // Request a full report with 'r'. USB connection detection can flap and
    // must not trigger a report storm in this loop.

    char command = 0;
    // Drain noise promptly, with bounded work and at most one command per loop.
    for (unsigned bytes = 0; bytes < 128 && !command && Serial.available() > 0; ++bytes)
        command = serial_command.push(static_cast<char>(Serial.read()));
    if (command) {
        if (command == 't' || command == 'T') {
            psram_test_passed = memory_test::run();
            printReport();
        } else if (command == 'r' || command == 'R' || command == '?') {
            printReport();
        } else if (command == 'm') {
            Serial.printf("Heap integrity: %s\n", heap_caps_check_integrity_all(true) ? "PASS" : "FAIL");
            printReport();
        } else if (command == 'u' || command == 'U') {
            lvgl_test::show();
        } else if (command == 'v' || command == 'V') {
            lvgl_test::selfCheck();
            printReport();
        } else if (command == 'w' || command == 'W') {
            lvgl_test::showWifi();
        } else if (command == 's' || command == 'S') {
            connectivity::requestScan();
        } else if (command == 'o' || command == 'O') {
            connectivity::requestDisconnect();
        } else if (command == 'z') {
            connectivity::requestStorageCheck();
        } else if (command == 'q') {
            connectivity::requestResume();
#if APP_AV_TEST
        } else if (command == '1') {
            rgb_test::start();
        } else if (command == '2') {
            audio_test::requestTone();
        } else if (command == '3') {
            audio_test::requestMic();
        } else if (command == '4') {
            lvgl_test::showPeripherals();
        } else if (command == '5') {
            rgb_test::stop();
            audio_test::requestStop();
#endif
#if APP_BACKEND_TEST
        } else if (command == 'e') {
            lvgl_test::showBackend();
        } else if (command == 'g') {
            backend_test::requestRefresh();
        } else if (command == 'j') {
            backend_test::requestEnabled(true);
        } else if (command == 'k') {
            backend_test::requestEnabled(false);
        } else if (command == 'h') {
            backend_test::protocolCheck();
#endif
#if APP_HTTPS_TEST
        } else if (command == 'i') {
            lvgl_test::showHttps();
        } else if (command == 'n') {
            https_test::requestRun();
        } else if (command == 'f') {
            https_test::requestRun(true);
        } else if (command == 'l') {
            connectivity::requestLinkDrop();
        } else if (command == 'a') {
            connectivity::requestDefaults();
#endif
        } else {
            display_test::handleCommand(command);
        }
    }
    const uint32_t now_ms = millis();
    if (now_ms - last_heartbeat_ms >= kHeartbeatMs) {
        last_heartbeat_ms = now_ms;
        Serial.printf("Heartbeat: uptime=%lu s; PSRAM test=%s\n",
                      static_cast<unsigned long>(now_ms / 1000U),
                      kExpectedPsramBytes == 0 ? "SKIP" : psram_test_passed ? "PASS" : "FAIL");
        printHeapReport();
        Serial.printf("Maximum loop gap: %lu us\n",
                      static_cast<unsigned long>(maximum_loop_gap_us));
    }
    touch_input::update();
#if APP_AV_TEST
    rgb_test::update();
    audio_test::update();
#endif
    connectivity::update();
#if APP_BACKEND_TEST
    backend_test::update();
#endif
#if APP_HTTPS_TEST
    https_test::update();
#endif
    display_test::update();
    lvgl_test::update();
    delay(10);
}
