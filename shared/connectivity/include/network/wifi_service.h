#pragma once
#include <stdint.h>
namespace wifi_settings { struct Credentials; }

namespace connectivity {
constexpr unsigned kMaxNetworks = 8;
enum class Phase : uint8_t { Starting, Offline, Connecting, Connected, Retrying, Error };
struct Network { char ssid[33] = {}; int32_t rssi = 0; bool secured = false; };
struct State {
    bool ready = false;
    bool connected = false;
    bool scanning = false;
    bool storage_ready = false;
    bool saved = false;
    bool using_saved = false;
    uint32_t storage_errors = 0;
    uint32_t storage_checks = 0;
    bool storage_check_passed = false;
    Phase phase = Phase::Starting;
    uint32_t revision = 0;
    uint32_t scan_runs = 0;
    uint32_t scan_errors = 0;
    uint32_t attempts = 0;
    uint32_t joins = 0;
    uint32_t disconnects = 0;
    uint32_t retry_seconds = 0;
    uint16_t reason = 0;
    int32_t rssi = 0;
    unsigned network_count = 0;
    char ip[16] = "0.0.0.0";
    char note[64] = "Starting Wi-Fi worker";
    Network networks[kMaxNetworks];
};
// Optional fallback defaults are copied; saved device credentials take priority.
bool begin(const char *default_ssid = nullptr, const char *default_password = nullptr);
void update();
const State &state();
const char *phaseName(Phase phase);
bool requestScan();
bool requestDisconnect();
bool requestResume();
bool requestForget();
bool requestStorageCheck();
// One-time private form restoration; never included in public state/reports.
bool takeSavedForm(wifi_settings::Credentials &result);
// Diagnostic link interruption: retain connection intent and exercise retry.
bool requestLinkDrop();
bool requestDefaults();
// Returns nullptr when queued, otherwise a fixed message (never credentials).
const char *requestConnection(const char *ssid, const char *password);
void printReport();
}
