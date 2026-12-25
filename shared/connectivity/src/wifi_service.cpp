#include "network/wifi_service.h"
#include "network/wifi_policy.h"
#include "network/wifi_settings.h"
#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <atomic>
#include <cstring>

namespace connectivity {
namespace {
enum class Action : uint8_t { Scan, Connect, Disconnect, Resume, DropLink, Forget, CheckStorage };
struct Command { Action action; char ssid[33] = {}; char password[65] = {}; bool remember = false; };
QueueHandle_t commands = nullptr;
QueueHandle_t snapshots = nullptr;
QueueHandle_t saved_forms = nullptr;
State current;
char default_ssid[33] = {};
char default_password[65] = {};
std::atomic<uint16_t> disconnect_reason{0};

bool storageCheck() {
    // Dedicated disposable namespace: never touch the user's saved network.
    Preferences test;
    if (!test.begin("wifi-selftest", false)) return false;
    bool passed = wifi_settings::forget(test);
    wifi_settings::Credentials record;
    passed = wifi_settings::load(test, record) == wifi_settings::Load::Missing && passed;
    passed = wifi_settings::save(test, "storage-test", "test-password") && passed;
    test.end();
    if (!test.begin("wifi-selftest", false)) return false;
    passed = wifi_settings::load(test, record) == wifi_settings::Load::Valid &&
             std::strcmp(record.ssid, "storage-test") == 0 &&
             std::strcmp(record.password, "test-password") == 0 && passed;
    passed = wifi_settings::save(test, "open-storage-test", "") && passed;
    passed = wifi_settings::load(test, record) == wifi_settings::Load::Valid &&
             std::strcmp(record.ssid, "open-storage-test") == 0 && !*record.password && passed;
    passed = wifi_settings::forget(test) && passed;
    passed = wifi_settings::load(test, record) == wifi_settings::Load::Missing && passed;
    test.end();
    return passed;
}

void publish(State &s) {
    s.reason = disconnect_reason.load(std::memory_order_relaxed);
    ++s.revision;
    xQueueOverwrite(snapshots, &s);
}

void worker(void *) {
    State s;
    // Keep driver storage in RAM; explicitly save only successful user changes.
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);
    WiFi.onEvent([](arduino_event_id_t event, arduino_event_info_t info) {
        if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED)
            disconnect_reason.store(info.wifi_sta_disconnected.reason, std::memory_order_relaxed);
    });
    if (!WiFi.mode(WIFI_STA)) {
        s.phase = Phase::Error;
        strlcpy(s.note, "Wi-Fi radio initialization failed", sizeof(s.note));
        publish(s);
        vTaskDelete(nullptr);
        return;
    }
    s.ready = true;
    s.phase = Phase::Offline;
    strlcpy(s.note, "Choose a network or enter SSID", sizeof(s.note));
    publish(s);
    bool want_scan = true;
    bool want_connection = false;
    bool pending_connection = false;
    bool attempting = false;
    unsigned failures = 0;
    uint32_t scan_started = 0;
    uint32_t attempt_started = 0;
    uint32_t retry_started = 0;
    uint32_t retry_delay = 0;
    uint32_t last_stats = 0;
    char ssid[33] = {};
    char password[65] = {};
    bool remember_on_join = false;
    Preferences settings;
    s.storage_ready = settings.begin("wifi-settings", false);
    wifi_settings::Credentials saved;
    const auto loaded = s.storage_ready ? wifi_settings::load(settings, saved) : wifi_settings::Load::Invalid;
    if (loaded == wifi_settings::Load::Invalid) ++s.storage_errors;
    if (loaded == wifi_settings::Load::Valid) {
        xQueueOverwrite(saved_forms, &saved);
        s.saved = s.using_saved = true;
        strlcpy(ssid, saved.ssid, sizeof(ssid));
        strlcpy(password, saved.password, sizeof(password));
        want_scan = false;
        want_connection = pending_connection = true;
        strlcpy(s.note, "Connecting to saved network", sizeof(s.note));
    }
    memset(&saved, 0, sizeof(saved));
    if (!s.using_saved && *default_ssid) {
        strlcpy(ssid, default_ssid, sizeof(ssid));
        strlcpy(password, default_password, sizeof(password));
        want_scan = false;
        want_connection = pending_connection = true;
    }
    publish(s);

    auto failed = [&](const char *message) {
        WiFi.disconnectAsync(false, false);
        attempting = false;
        pending_connection = false;
        s.connected = false;
        s.phase = Phase::Retrying;
        strlcpy(s.ip, "0.0.0.0", sizeof(s.ip));
        s.rssi = 0;
        retry_started = millis();
        retry_delay = wifi_policy::retryDelay(++failures);
        s.retry_seconds = retry_delay / 1000;
        strlcpy(s.note, message, sizeof(s.note));
        publish(s);
    };

    for (;;) {
        Command cmd;
        if (xQueueReceive(commands, &cmd, 0) == pdTRUE) {
            if (cmd.action == Action::CheckStorage) {
                s.storage_check_passed = storageCheck();
                ++s.storage_checks;
                publish(s);
            } else if (cmd.action == Action::Scan) {
                want_scan = true;
            } else if (cmd.action == Action::DropLink) {
                // Preserve credentials/intent. The normal link-loss branch
                // below must observe the loss and schedule a timed retry.
                if (s.connected) WiFi.disconnectAsync(false, false);
            } else if (cmd.action == Action::Disconnect) {
                want_connection = pending_connection = attempting = false;
                WiFi.disconnectAsync(false, false);
                s.connected = false;
                s.phase = Phase::Offline;
                s.retry_seconds = 0;
                strlcpy(s.ip, "0.0.0.0", sizeof(s.ip));
                s.rssi = 0;
                strlcpy(s.note, "Disconnected; automatic retry stopped", sizeof(s.note));
                publish(s);
            } else if (cmd.action == Action::Resume) {
                want_connection = pending_connection = *ssid != '\0';
                attempting = false;
                failures = 0;
                s.phase = Phase::Offline;
                s.retry_seconds = 0;
                strlcpy(s.note, want_connection ? "Resuming selected network" : "Choose a network first", sizeof(s.note));
                publish(s);
            } else if (cmd.action == Action::Forget &&
                       (!s.storage_ready || !wifi_settings::forget(settings))) {
                ++s.storage_errors;
                strlcpy(s.note, "Could not forget network; try again", sizeof(s.note));
                publish(s);
            } else {
                // All radio calls belong to this worker, never an LVGL callback.
                WiFi.disconnectAsync(false, false);
                strlcpy(ssid, cmd.ssid, sizeof(ssid));
                strlcpy(password, cmd.password, sizeof(password));
                remember_on_join = cmd.remember;
                if (cmd.action == Action::Forget) s.saved = false;
                s.using_saved = false;
                want_connection = pending_connection = *ssid != '\0';
                attempting = false;
                failures = 0;
                retry_delay = 0;
                s.connected = false;
                s.phase = Phase::Offline;
                s.retry_seconds = 0;
                strlcpy(s.ip, "0.0.0.0", sizeof(s.ip));
                strlcpy(s.note, !want_connection ? "Saved network forgotten" :
                        s.scanning ? "Waiting for scan to finish" : "Connection queued", sizeof(s.note));
                publish(s);
            }
            // Credentials never enter snapshots or serial logs.
            memset(&cmd, 0, sizeof(cmd));
        }

        const uint32_t now = millis();
        if (s.scanning) {
            const int found = WiFi.scanComplete();
            if (found >= 0) {
                s.network_count = 0;
                memset(s.networks, 0, sizeof(s.networks));
                for (int i = 0; i < found && s.network_count < kMaxNetworks; ++i) {
                    const String name = WiFi.SSID(i);
                    if (name.isEmpty()) continue;
                    bool duplicate = false;
                    for (unsigned j = 0; j < s.network_count; ++j)
                        if (name == s.networks[j].ssid) duplicate = true;
                    if (duplicate) continue;
                    auto &network = s.networks[s.network_count++];
                    strlcpy(network.ssid, name.c_str(), sizeof(network.ssid));
                    network.rssi = WiFi.RSSI(i);
                    network.secured = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
                }
                WiFi.scanDelete();
                s.scanning = false;
                ++s.scan_runs;
                strlcpy(s.note, s.network_count ? "Scan complete; select a network" : "No networks; enter SSID or scan again", sizeof(s.note));
                publish(s);
            } else if (found == WIFI_SCAN_FAILED || wifi_policy::elapsed(now, scan_started, wifi_policy::kScanTimeoutMs)) {
                esp_wifi_scan_stop();
                WiFi.scanDelete();
                s.scanning = false;
                ++s.scan_errors;
                strlcpy(s.note, "Scan failed; try again", sizeof(s.note));
                publish(s);
            }
        }
        // Avoid starting a scan while the station is trying to associate.
        if (want_scan && !s.scanning && !attempting) {
            want_scan = false;
            const int result = WiFi.scanNetworks(true, false, false, 120);
            if (result == WIFI_SCAN_RUNNING) {
                s.scanning = true;
                scan_started = millis();
                strlcpy(s.note, "Scanning 2.4 GHz networks", sizeof(s.note));
            } else {
                ++s.scan_errors;
                strlcpy(s.note, "Could not start scan", sizeof(s.note));
            }
            publish(s);
        }

        const bool link_up = WiFi.status() == WL_CONNECTED && uint32_t(WiFi.localIP()) != 0;
        if (want_connection && link_up && (attempting || s.connected)) {
            if (!s.connected) {
                ++s.joins;
                s.connected = true;
                attempting = false;
                failures = 0;
                s.phase = Phase::Connected;
                s.retry_seconds = 0;
                strlcpy(s.note, "Connected to local Wi-Fi", sizeof(s.note));
                if (remember_on_join) {
                    // A failed password never overwrites the last working pair.
                    // Do not write flash for automatic reconnects.
                    remember_on_join = false;
                    if (s.storage_ready && wifi_settings::save(settings, ssid, password)) {
                        s.saved = s.using_saved = true;
                        strlcpy(s.note, "Connected; network saved", sizeof(s.note));
                    } else {
                        ++s.storage_errors;
                        strlcpy(s.note, "Connected; save failed - reconnect to retry", sizeof(s.note));
                    }
                }
                strlcpy(s.ip, WiFi.localIP().toString().c_str(), sizeof(s.ip));
                s.rssi = WiFi.RSSI();
                publish(s);
            }
        } else if (s.connected && !link_up) {
            ++s.disconnects;
            if (want_connection) failed("Link lost; waiting to retry");
        }
        if (attempting && wifi_policy::elapsed(now, attempt_started, wifi_policy::kConnectTimeoutMs))
            failed("Connection timed out; check network/password");

        if (want_connection && s.phase == Phase::Retrying &&
            wifi_policy::elapsed(millis(), retry_started, retry_delay)) pending_connection = true;
        if (want_connection && pending_connection && !s.scanning && !attempting) {
            pending_connection = false;
            attempting = true;
            attempt_started = millis();
            ++s.attempts;
            s.phase = Phase::Connecting;
            s.retry_seconds = 0;
            disconnect_reason.store(0, std::memory_order_relaxed);
            strlcpy(s.note, "Connecting (20-second timeout)", sizeof(s.note));
            publish(s);
            const auto result = WiFi.begin(ssid, *password ? password : nullptr);
            if (result == WL_CONNECT_FAILED) failed("Could not start connection; retrying");
        }
        if (wifi_policy::elapsed(now, last_stats, 1000)) {
            last_stats = now;
            if (s.connected) s.rssi = WiFi.RSSI();
            if (s.phase == Phase::Retrying) {
                const uint32_t spent = millis() - retry_started;
                s.retry_seconds = spent >= retry_delay ? 0 : (retry_delay - spent + 999) / 1000;
            }
            publish(s);
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

bool send(Command &command) {
    const bool accepted = commands && xQueueSend(commands, &command, 0) == pdTRUE;
    memset(&command, 0, sizeof(command));
    return accepted;
}
}  // namespace

bool begin(const char *ssid, const char *password) {
    if (commands) return true;
    if (ssid && *ssid) {
        if (!password || wifi_policy::validate(ssid, password)) {
            current.phase = Phase::Error;
            strlcpy(current.note, "Invalid Wi-Fi defaults", sizeof(current.note));
            return false;
        }
        strlcpy(default_ssid, ssid, sizeof(default_ssid));
        strlcpy(default_password, password, sizeof(default_password));
    }
    commands = xQueueCreate(2, sizeof(Command));
    snapshots = xQueueCreate(1, sizeof(State));
    saved_forms = xQueueCreate(1, sizeof(wifi_settings::Credentials));
    if (!commands || !snapshots || !saved_forms || xTaskCreate(worker, "wifi-service", 8192, nullptr, 1, nullptr) != pdPASS) {
        if (commands) vQueueDelete(commands);
        if (snapshots) vQueueDelete(snapshots);
        if (saved_forms) vQueueDelete(saved_forms);
        commands = snapshots = saved_forms = nullptr;
        current.phase = Phase::Error;
        strlcpy(current.note, "Wi-Fi worker allocation failed", sizeof(current.note));
        return false;
    }
    return true;
}

void update() {
    if (snapshots) xQueueReceive(snapshots, &current, 0);
}
const State &state() { return current; }
bool takeSavedForm(wifi_settings::Credentials &result) {
    if (!saved_forms || xQueueReceive(saved_forms, &result, 0) != pdTRUE) return false;
    return true;
}
const char *phaseName(Phase phase) {
    switch (phase) {
        case Phase::Starting: return "starting";
        case Phase::Offline: return "offline";
        case Phase::Connecting: return "connecting";
        case Phase::Connected: return "connected";
        case Phase::Retrying: return "retrying";
        default: return "error";
    }
}
bool requestScan() { Command c{Action::Scan}; return send(c); }
bool requestDisconnect() { Command c{Action::Disconnect}; return send(c); }
bool requestResume() {
    if (current.connected) return false;
    Command c{Action::Resume}; return send(c);
}
bool requestStorageCheck() { Command c{Action::CheckStorage}; return send(c); }
bool requestForget() {
    Command c{Action::Forget};
    strlcpy(c.ssid, default_ssid, sizeof(c.ssid));
    strlcpy(c.password, default_password, sizeof(c.password));
    return send(c);
}
bool requestLinkDrop() {
    if (!current.connected) return false;
    Command c{Action::DropLink}; return send(c);
}
bool requestDefaults() {
    if (!*default_ssid) return false;
    Command c{Action::Connect};
    strlcpy(c.ssid, default_ssid, sizeof(c.ssid));
    strlcpy(c.password, default_password, sizeof(c.password));
    return send(c);  // Diagnostic override only; keep saved user settings.
}
const char *requestConnection(const char *ssid, const char *password) {
    if (const char *error = wifi_policy::validate(ssid, password)) return error;
    Command c{Action::Connect};
    c.remember = true;
    strlcpy(c.ssid, ssid, sizeof(c.ssid));
    strlcpy(c.password, password, sizeof(c.password));
    return send(c) ? nullptr : "Busy; try again";
}
void printReport() {
    Serial.printf("Wi-Fi storage: ready=%u saved=%u using_saved=%u errors=%lu checks=%lu result=%s\n",
                  current.storage_ready, current.saved, current.using_saved,
                  static_cast<unsigned long>(current.storage_errors),
                  static_cast<unsigned long>(current.storage_checks),
                  !current.storage_checks ? "NOT_RUN" : current.storage_check_passed ? "PASS" : "FAIL");
    Serial.printf("Wi-Fi status: ready=%u state=%s connected=%u scanning=%u scan_runs=%lu networks=%u scan_errors=%lu\n",
                  current.ready, phaseName(current.phase), current.connected, current.scanning,
                  static_cast<unsigned long>(current.scan_runs), current.network_count,
                  static_cast<unsigned long>(current.scan_errors));
    Serial.printf("Wi-Fi link: ip=%s rssi=%ld attempts=%lu joins=%lu losses=%lu reason=%u retry=%lu s\n",
                  current.ip, static_cast<long>(current.rssi),
                  static_cast<unsigned long>(current.attempts), static_cast<unsigned long>(current.joins),
                  static_cast<unsigned long>(current.disconnects), current.reason,
                  static_cast<unsigned long>(current.retry_seconds));
}
}
