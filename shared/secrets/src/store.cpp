#include "secrets/store.h"
#include "secrets/protocol.h"
#include "network/wifi_settings.h"
#include <Preferences.h>
#include <cstdio>

namespace device_secrets {
namespace {
bool open(Preferences &storage, const char *app, const char *key, bool readonly) {
    if (!identifier(app, 11) || !identifier(key, 15)) return false;
    char name[16];
    std::snprintf(name, sizeof(name), "app-%s", app);
    return storage.begin(name, readonly);
}
}
bool present(const char *app, const char *key) {
    Preferences storage;
    return open(storage, app, key, true) && storage.isKey(key);
}
bool read(const char *app, const char *key, void *out, size_t capacity, size_t &length) {
    length = 0;
    if (!out) return false;
    Preferences storage;
    if (!open(storage, app, key, true)) return false;
    const size_t bytes = storage.getBytesLength(key);
    if (!bytes || bytes > capacity || bytes > kMaxSecret) return false;
    if (storage.getBytes(key, out, bytes) != bytes) return false;
    length = bytes;
    return true;
}
bool write(const char *app, const char *key, const void *value, size_t length) {
    if (!value || !length || length > kMaxSecret) return false;
    Preferences storage;
    return open(storage, app, key, false) && storage.putBytes(key, value, length) == length;
}
bool remove(const char *app, const char *key) {
    Preferences storage;
    return open(storage, app, key, false) && (!storage.isKey(key) || storage.remove(key));
}
bool saveWifi(const char *ssid, const char *password) {
    Preferences storage;
    return storage.begin("wifi-settings", false) && wifi_settings::save(storage, ssid, password);
}
}
