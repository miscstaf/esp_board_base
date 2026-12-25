#pragma once
#include "network/wifi_policy.h"
#include <cstddef>
#include <cstdint>
#include <cstring>

// Storage accepts the Arduino Preferences byte API, or a native test double.
// Keep SSID and password in one NVS blob so they cannot come from different saves.
namespace wifi_settings {
constexpr const char *kKey = "credentials";
struct Credentials {
    uint8_t version = 1;
    char ssid[33] = {};
    char password[65] = {};
};
static_assert(sizeof(Credentials) == 99, "Wi-Fi record format must be stable across targets");
enum class Load { Missing, Valid, Invalid };
inline bool valid(const Credentials &c) {
    return c.version == 1 && std::memchr(c.ssid, 0, sizeof(c.ssid)) &&
           std::memchr(c.password, 0, sizeof(c.password)) &&
           !wifi_policy::validate(c.ssid, c.password);
}
template <typename Storage>
Load load(Storage &storage, Credentials &result) {
    result = Credentials{};
    if (!storage.isKey(kKey)) return Load::Missing;
    Credentials candidate;
    if (storage.getBytesLength(kKey) != sizeof(candidate) ||
        storage.getBytes(kKey, &candidate, sizeof(candidate)) != sizeof(candidate) ||
        !valid(candidate)) return Load::Invalid;
    result = candidate;
    return Load::Valid;
}
template <typename Storage>
bool save(Storage &storage, const char *ssid, const char *password) {
    if (wifi_policy::validate(ssid, password)) return false;
    Credentials previous;
    if (load(storage, previous) == Load::Valid &&
        std::strcmp(previous.ssid, ssid) == 0 &&
        std::strcmp(previous.password, password) == 0) return true;
    Credentials next;
    std::strcpy(next.ssid, ssid);
    std::strcpy(next.password, password);
    return storage.putBytes(kKey, &next, sizeof(next)) == sizeof(next);
}
template <typename Storage>
bool forget(Storage &storage) {
    return !storage.isKey(kKey) || storage.remove(kKey);
}
}  // namespace wifi_settings
