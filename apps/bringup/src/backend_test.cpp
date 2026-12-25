#if APP_BACKEND_TEST
#include "backend_test.h"
#include "network/application_config.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <cJSON.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstring>
#include "network/wifi_service.h"

namespace backend_test {
namespace {
struct Command { bool put; bool enabled; };
QueueHandle_t commands = nullptr, snapshots = nullptr;
std::atomic<bool> wifi_up{false};
// Includes queued PUTs, independently of background GET activity.
std::atomic<bool> command_outstanding{false};
State current;

bool parse(const char *body, size_t length, State &s) {
    if (std::memchr(body, '\0', length)) return false;
    // State is a flat object. Bound parser recursion before calling cJSON.
    unsigned containers = 0;
    for (size_t i = 0; i < length; ++i)
        if ((body[i] == '{' || body[i] == '[') && ++containers > 4) return false;
    cJSON *json = cJSON_ParseWithLengthOpts(body, length + 1, nullptr, true);
    if (!json) return false;
    const auto *value = cJSON_GetObjectItemCaseSensitive(json, "value");
    const auto *enabled = cJSON_GetObjectItemCaseSensitive(json, "enabled");
    const auto *revision = cJSON_GetObjectItemCaseSensitive(json, "revision");
    const bool valid = cJSON_IsObject(json) && cJSON_GetArraySize(json) == 3 &&
        cJSON_IsNumber(value) && std::isfinite(value->valuedouble) &&
        std::fabs(value->valuedouble) <= 1000000 && cJSON_IsBool(enabled) &&
        cJSON_IsNumber(revision) && revision->valuedouble >= 0 &&
        revision->valuedouble <= UINT32_MAX && std::floor(revision->valuedouble) == revision->valuedouble;
    if (valid) {
        s.value = value->valuedouble;
        s.enabled = cJSON_IsTrue(enabled);
        s.revision = static_cast<uint32_t>(revision->valuedouble);
    }
    cJSON_Delete(json);
    return valid;
}
void publish(State &s) {
    ++s.generation;
    xQueueOverwrite(snapshots, &s);
}
const char *exchange(const Command &cmd, State &s) {
    NetworkClient transport;
    HTTPClient http;
    http.setConnectTimeout(1000);
    http.setTimeout(1000);
    http.setReuse(false);
    http.useHTTP10(true);
    if (!http.begin(transport, app_config::kBackendUrl)) return "Invalid backend URL";
    http.addHeader("Accept", "application/json");
    if (cmd.put) {
        http.addHeader("Content-Type", "application/json");
        s.status = http.PUT(cmd.enabled ? "{\"enabled\":true}" : "{\"enabled\":false}");
    } else s.status = http.GET();
    const char *error = nullptr;
    const int size = http.getSize();
    char body[513] = {};
    size_t received = 0;
    if (s.status != 200) error = s.status <= 0 ? "Backend unavailable / timeout" : "Backend returned HTTP error";
    // The local test protocol requires a bounded Content-Length response.
    else if (size <= 0 || size > 512) error = "Invalid / oversized response length";
    else {
        auto *stream = http.getStreamPtr();
        const uint32_t started = millis();
        while (received < static_cast<size_t>(size) && millis() - started < 2000) {
            const int available = stream->available();
            if (available > 0) {
                const size_t count = std::min(static_cast<size_t>(available), static_cast<size_t>(size) - received);
                const int read = stream->read(reinterpret_cast<uint8_t *>(body) + received, count);
                if (read > 0) received += read;
            } else if (!stream->connected()) break;
            else vTaskDelay(pdMS_TO_TICKS(5));
        }
        if (received != static_cast<size_t>(size)) error = "Response body timeout / truncated";
        else {
            State candidate = s;
            if (!parse(body, received, candidate)) error = "Invalid JSON / state schema";
            else if (cmd.put && candidate.enabled != cmd.enabled) error = "Command not confirmed by backend";
            else {
                s.value = candidate.value;
                s.enabled = candidate.enabled;
                s.revision = candidate.revision;
            }
        }
    }
    http.end();
    return error;
}
void worker(void *) {
    State s;
    s.ready = true;
    const bool configured = app_config::kBackendUrl[0] != 0;
    strlcpy(s.note, configured ? "Waiting for Wi-Fi" : "Set kBackendUrl in config", sizeof(s.note));
    publish(s);
    uint32_t last_poll = millis() - 2000;
    bool was_connected = false;
    for (;;) {
        const bool connected = configured && wifi_up.load(std::memory_order_relaxed);
        Command command{};
        const bool queued = xQueueReceive(commands, &command, 0) == pdTRUE;
        if (!connected) {
            if (configured && (was_connected || queued)) {
                s.online = s.pending = false;
                strlcpy(s.note, "Wi-Fi offline; last value retained", sizeof(s.note));
                publish(s);
                if (queued && command.put) command_outstanding.store(false, std::memory_order_release);
            }
        } else if (queued || !was_connected || millis() - last_poll >= 2000) {
            s.pending = true;
            if (command.put || !s.valid)
                strlcpy(s.note, command.put ? "Sending command..." : "Fetching state...", sizeof(s.note));
            publish(s);
            const char *error = exchange(command, s);
            s.pending = false;
            s.online = error == nullptr;
            if (error) {
                ++s.errors;
                strlcpy(s.note, error, sizeof(s.note));
            } else {
                s.valid = true;
                s.last_success_ms = millis();
                if (command.put) ++s.puts; else ++s.gets;
                strlcpy(s.note, command.put ? "Command confirmed" : "State received", sizeof(s.note));
            }
            last_poll = millis();
            publish(s);
            if (command.put) command_outstanding.store(false, std::memory_order_release);
        }
        was_connected = connected;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
}
bool begin() {
    commands = xQueueCreate(2, sizeof(Command));
    snapshots = xQueueCreate(1, sizeof(State));
    if (!commands || !snapshots || xTaskCreate(worker, "backend-test", 8192, nullptr, 1, nullptr) != pdPASS) {
        if (commands) vQueueDelete(commands);
        if (snapshots) vQueueDelete(snapshots);
        commands = snapshots = nullptr;
        return false;
    }
    return true;
}
void update() {
    // Only the main UI task reads the Wi-Fi snapshot; worker receives a flag.
    wifi_up.store(connectivity::state().connected, std::memory_order_relaxed);
    if (snapshots) xQueueReceive(snapshots, &current, 0);
}
const State &state() { return current; }
bool requestRefresh() { Command c{}; return commands && xQueueSend(commands, &c, 0) == pdTRUE; }
bool requestEnabled(bool enabled) {
    Command c{true, enabled};
    if (!commands || !current.online || !wifi_up.load(std::memory_order_relaxed)) return false;
    bool expected = false;
    if (!command_outstanding.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) return false;
    if (xQueueSend(commands, &c, 0) == pdTRUE) return true;
    command_outstanding.store(false, std::memory_order_release);
    return false;
}
bool commandPending() { return command_outstanding.load(std::memory_order_acquire); }
bool protocolCheck() {
    State s;
    const char *valid = "{\"value\":23.4,\"enabled\":true,\"revision\":2}";
    bool ok = parse(valid, std::strlen(valid), s) && s.enabled && s.revision == 2;
    for (const char *bad : {"{bad", "{}", "{\"value\":1,\"enabled\":1,\"revision\":1}",
                           "{\"value\":1,\"enabled\":false,\"revision\":-1}",
                           "{\"value\":1,\"enabled\":false,\"revision\":1.5}",
                           "{\"value\":1,\"enabled\":false,\"revision\":1} trailing", "[[[[[[]]]]]]"})
        ok = !parse(bad, std::strlen(bad), s) && ok;
    const char embedded_nul[] = "{\"value\":1,\"enabled\":false,\"revision\":1}\0junk";
    ok = !parse(embedded_nul, sizeof(embedded_nul) - 1, s) && ok;
    Serial.printf("Backend protocol check: %s\n", ok ? "PASS" : "FAIL");
    return ok;
}
void printReport() {
    Serial.printf("Backend status: ready=%u online=%u valid=%u pending=%u http=%d gets=%lu puts=%lu errors=%lu command_pending=%u\n",
        current.ready, current.online, current.valid, current.pending, current.status,
        static_cast<unsigned long>(current.gets), static_cast<unsigned long>(current.puts), static_cast<unsigned long>(current.errors), commandPending());
    Serial.printf("Backend state: enabled=%u value=%.1f revision=%lu age=%lu s\n", current.enabled,
        static_cast<double>(current.value), static_cast<unsigned long>(current.revision),
        static_cast<unsigned long>((millis() - current.last_success_ms) / 1000));
}
}
#endif
