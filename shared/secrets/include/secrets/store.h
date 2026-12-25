#pragma once
#include <cstddef>
namespace device_secrets {
// Namespaces are an organization boundary, not access control between firmware.
bool present(const char *application, const char *key);
bool read(const char *application, const char *key, void *out, size_t capacity, size_t &length);
bool write(const char *application, const char *key, const void *value, size_t length);
bool remove(const char *application, const char *key);
bool saveWifi(const char *ssid, const char *password);
}
