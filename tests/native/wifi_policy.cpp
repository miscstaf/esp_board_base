#include "network/wifi_policy.h"
#include <cassert>
#include <cstdio>
#include <string>

int main() {
    using namespace wifi_policy;
    assert(!validate("open-network", ""));
    assert(!validate("home", "example-passphrase"));
    assert(validate("", "valid-password"));
    assert(validate(nullptr, "valid-password"));
    assert(validate("home", nullptr));
    assert(!validate(std::string(32, 's').c_str(), "valid-password"));
    assert(validate(std::string(33, 's').c_str(), "valid-password"));
    assert(validate("home", "1234567"));
    assert(!validate("home", "12345678"));
    assert(!validate("home", std::string(63, 'p').c_str()));
    assert(!validate("home", std::string(64, 'a').c_str()));
    assert(validate("home", std::string(64, 'z').c_str()));
    assert(validate("home", std::string(65, 'a').c_str()));
    assert(retryDelay(1) == 5000 && retryDelay(2) == 10000);
    assert(retryDelay(3) == 20000 && retryDelay(4) == 30000);
    assert(retryDelay(1000) == 30000);
    assert(!elapsed(19999, 0, kConnectTimeoutMs));
    assert(elapsed(20000, 0, kConnectTimeoutMs));
    assert(!elapsed(7999, 0, kScanTimeoutMs));
    assert(elapsed(8000, 0, kScanTimeoutMs));
    const uint32_t start = UINT32_MAX - 1000;
    assert(!elapsed(999, start, 2001));
    assert(elapsed(1000, start, 2001));
    std::puts("Wi-Fi input, deadlines and retry policy: PASS");
}
