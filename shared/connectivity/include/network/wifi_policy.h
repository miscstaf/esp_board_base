#pragma once
#include <stdint.h>
#include <cstring>

namespace wifi_policy {
constexpr uint32_t kConnectTimeoutMs = 20000;
constexpr uint32_t kScanTimeoutMs = 8000;
inline bool elapsed(uint32_t now, uint32_t since, uint32_t interval) {
    return static_cast<uint32_t>(now - since) >= interval;
}
inline uint32_t retryDelay(unsigned failures) {
    if (failures <= 1) return 5000;
    if (failures == 2) return 10000;
    if (failures == 3) return 20000;
    return 30000;
}
inline const char *validate(const char *ssid, const char *password) {
    if (!ssid || !*ssid || std::strlen(ssid) > 32) return "SSID must be 1-32 bytes";
    if (!password) return "Missing password field";
    const auto size = std::strlen(password);
    if (size == 0 || (size >= 8 && size <= 63)) return nullptr;
    if (size == 64) {
        for (unsigned i = 0; i < 64; ++i) {
            const char c = password[i];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                  (c >= 'A' && c <= 'F'))) return "64-byte PSK must be hex";
        }
        return nullptr;
    }
    return "Password: 8-63 bytes or empty";
}
}
