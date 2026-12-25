#pragma once
#include <array>

namespace certificate_time {
// Year, month, day, hour, minute, second, all in UTC. Inputs come from the
// certificate parser and gmtime_r, which already supply valid calendar fields.
using Utc = std::array<int, 6>;
inline bool withinValidity(const Utc &now, const Utc &not_before, const Utc &not_after) {
    return not_before <= now && now <= not_after;
}
}
