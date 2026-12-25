#include "network/wifi_settings.h"
#include <cassert>
#include <cstdio>
#include <vector>

struct FakeStorage {
    std::vector<unsigned char> bytes;
    unsigned writes = 0;
    bool fail_write = false, fail_remove = false, short_read = false;
    bool isKey(const char *) { return !bytes.empty(); }
    size_t getBytesLength(const char *) { return bytes.size(); }
    size_t getBytes(const char *, void *output, size_t size) {
        if (short_read) return 0;
        std::memcpy(output, bytes.data(), size);
        return size;
    }
    size_t putBytes(const char *, const void *input, size_t size) {
        if (fail_write) return 0;  // Failed atomic write retains previous blob.
        const auto *p = static_cast<const unsigned char *>(input);
        bytes.assign(p, p + size);
        ++writes;
        return size;
    }
    bool remove(const char *) {
        if (fail_remove) return false;
        bytes.clear();
        return true;
    }
};

int main() {
    using namespace wifi_settings;
    FakeStorage storage;
    Credentials result;
    assert(load(storage, result) == Load::Missing);
    assert(save(storage, "network-one", "password-one"));
    assert(load(storage, result) == Load::Valid);
    assert(std::strcmp(result.ssid, "network-one") == 0);
    assert(std::strcmp(result.password, "password-one") == 0);
    assert(save(storage, "network-one", "password-one") && storage.writes == 1);
    assert(!save(storage, "network-two", "short") && storage.writes == 1);
    storage.fail_write = true;
    assert(!save(storage, "network-two", "password-two"));
    assert(load(storage, result) == Load::Valid);
    assert(std::strcmp(result.ssid, "network-one") == 0);
    storage.fail_write = false;
    assert(save(storage, "open-network", ""));
    assert(load(storage, result) == Load::Valid && !*result.password);
    storage.short_read = true;
    assert(load(storage, result) == Load::Invalid && !*result.ssid && !*result.password);
    storage.short_read = false;
    auto good = storage.bytes;
    storage.bytes.pop_back();
    assert(load(storage, result) == Load::Invalid);
    storage.bytes = good;
    storage.bytes[0] = 2;
    assert(load(storage, result) == Load::Invalid);
    storage.bytes = good;
    std::memset(storage.bytes.data() + offsetof(Credentials, ssid), 's', sizeof(result.ssid));
    assert(load(storage, result) == Load::Invalid);
    storage.bytes = good;
    std::memset(storage.bytes.data() + offsetof(Credentials, password), 'p', sizeof(result.password));
    assert(load(storage, result) == Load::Invalid);
    storage.bytes = good;
    storage.fail_remove = true;
    assert(!forget(storage) && load(storage, result) == Load::Valid);
    storage.fail_remove = false;
    assert(forget(storage) && load(storage, result) == Load::Missing);
    assert(forget(storage));
    std::puts("Wi-Fi saved credentials: round trip, validation, atomic pair, write suppression and storage failures: PASS");
}
