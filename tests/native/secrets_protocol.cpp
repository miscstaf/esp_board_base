#include "secrets/protocol.h"
#include <cassert>
#include <cstring>
#include <map>
#include <string>
#include <iostream>
struct Store {
    std::map<std::string, std::string> values;
    unsigned writes = 0;
    std::string ssid, password;
    bool wifi(const char *s, const char *p) { ssid=s; password=p; ++writes; return true; }
    bool has(const char *app, const char *key) { return values.count(std::string(app)+":"+key); }
    bool remove(const char *app, const char *key) { values.erase(std::string(app)+":"+key); return true; }
    bool set(const char *app, const char *key, const void *value, size_t n) {
        values[std::string(app)+":"+key] = std::string(static_cast<const char *>(value), n); ++writes; return true;
    }
};
int main() {
    Store store;
    auto run = [&](const std::string &text) {
        assert(text.size() <= device_secrets::kMaxLine);
        char line[device_secrets::kMaxLine+1] = {};
        std::strcpy(line, text.c_str());
        return std::string(device_secrets::execute(line, store));
    };
    assert(run("SP1 PING") == "SP1 READY");
    assert(run("SP1 WIFI 74657374 -") == "SP1 OK");
    assert(store.ssid == "test" && store.password.empty());
    assert(run("SP1 SET first api-key 000aff") == "SP1 OK");
    assert(store.values.at("first:api-key") == std::string("\0\x0a\xff",3));
    assert(run("SP1 HAS first api-key") == "SP1 PRESENT");
    assert(run("SP1 HAS second api-key") == "SP1 MISSING");
    assert(run("SP1 SET second api-key 61") == "SP1 OK");
    assert(run("SP1 DEL first api-key") == "SP1 OK");
    assert(run("SP1 HAS second api-key") == "SP1 PRESENT");
    assert(run("SP1 SET first max " + std::string(1024,'a')) == "SP1 OK");
    const unsigned before = store.writes;
    for (const auto *bad : {"SP1 GET second api-key", "SP1 SET first key -", "SP1 WIFI 610062 -",
             "SP1 SET first key 0", "SP1 SET first key gg", "SP1 SET first key 61 extra",
             "SP1 SET FIRST key 61", "SP1 SET toolongappname key 61", "SP1  PING", "SP1 PING ", "SP1 PING extra"})
        assert(run(bad) == "SP1 ERROR");
    assert(run("SP1 SET first huge " + std::string(1026,'a')) == "SP1 ERROR");
    assert(store.writes == before);
    std::cout << "Secrets protocol: bounded input, binary data, namespace separation and no readback: PASS\n";
}
