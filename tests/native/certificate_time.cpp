#include "network/certificate_time.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace certificate_time;
    const Utc from{2026, 11, 14, 22, 52, 2}, until{2026, 11, 21, 14, 52, 1};
    assert(withinValidity(from, from, until));
    assert(withinValidity(until, from, until));
    assert(withinValidity({2026, 11, 20, 0, 0, 0}, from, until));
    assert(!withinValidity({2026, 11, 14, 22, 52, 1}, from, until));
    assert(!withinValidity({2026, 11, 21, 14, 52, 2}, from, until));
    assert(!withinValidity({2026, 11, 30, 21, 9, 49}, from, until));
    assert(!withinValidity({1970, 1, 1, 0, 0, 0}, from, until));
    assert(!withinValidity({2027, 1, 1, 0, 0, 0}, from, until));
    assert(withinValidity({2028, 2, 29, 23, 59, 59}, {2027, 12, 31, 23, 59, 59}, {2028, 3, 1, 0, 0, 0}));
    assert(!withinValidity({2028, 3, 1, 0, 0, 1}, {2027, 12, 31, 23, 59, 59}, {2028, 3, 1, 0, 0, 0}));
    std::puts("Certificate UTC validity boundaries: PASS");
}
