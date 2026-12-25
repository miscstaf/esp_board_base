#pragma once
#include <cstddef>
#include <cstring>

namespace device_secrets {
constexpr size_t kMaxSecret = 512;
constexpr size_t kMaxLine = 1100;
inline bool identifier(const char *text, size_t limit) {
    const size_t n = std::strlen(text);
    if (!n || n > limit) return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = text[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
    }
    return true;
}
inline int nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}
inline bool decode(const char *hex, unsigned char *out, size_t capacity, size_t &length) {
    length = 0;
    if (std::strcmp(hex, "-") == 0) return true;
    const size_t n = std::strlen(hex);
    if (!n || n % 2 || n / 2 > capacity) return false;
    for (size_t i = 0; i < n; i += 2) {
        const int hi = nibble(hex[i]), lo = nibble(hex[i + 1]);
        if (hi < 0 || lo < 0) return false;
        out[length++] = static_cast<unsigned char>(hi * 16 + lo);
    }
    return true;
}
// Storage callbacks return only status; the protocol never exports secret values.
template <typename Store>
const char *execute(char *line, Store &store) {
    char *fields[6] = {};
    unsigned count = 0;
    char *cursor = line;
    while (*cursor && count < 6) {
        fields[count++] = cursor;
        while (*cursor && *cursor != ' ') ++cursor;
        if (*cursor) { *cursor++ = 0; if (!*cursor || *cursor == ' ') return "SP1 ERROR"; }
    }
    if (*cursor || count < 2 || std::strcmp(fields[0], "SP1")) return "SP1 ERROR";
    if (count == 2 && !std::strcmp(fields[1], "PING")) return "SP1 READY";
    unsigned char data[kMaxSecret] = {};
    size_t length = 0;
    bool ok = false;
    if (count == 4 && !std::strcmp(fields[1], "WIFI")) {
        unsigned char password[65] = {};
        size_t passLength = 0;
        if (decode(fields[2], data, 32, length) && length &&
            decode(fields[3], password, 64, passLength) &&
            !std::memchr(data, 0, length) && !std::memchr(password, 0, passLength))
            ok = store.wifi(reinterpret_cast<char *>(data), reinterpret_cast<char *>(password));
        std::memset(password, 0, sizeof(password));
    } else if (count >= 4 && identifier(fields[2], 11) && identifier(fields[3], 15)) {
        if (count == 4 && !std::strcmp(fields[1], "HAS"))
            return store.has(fields[2], fields[3]) ? "SP1 PRESENT" : "SP1 MISSING";
        if (count == 4 && !std::strcmp(fields[1], "DEL")) ok = store.remove(fields[2], fields[3]);
        if (count == 5 && !std::strcmp(fields[1], "SET") &&
            decode(fields[4], data, sizeof(data), length) && length)
            ok = store.set(fields[2], fields[3], data, length);
    }
    std::memset(data, 0, sizeof(data));
    return ok ? "SP1 OK" : "SP1 ERROR";
}
}
