#pragma once
#include <cstdint>

namespace diagnostics {
// Text echoed by a host TTY must never execute commands embedded in reports.
// Accept exactly one command per CR/LF-terminated line; discard longer lines.
class SerialCommand {
    char candidate_ = 0;
    bool overflow_ = false;
public:
    char push(char byte) {
        if (byte == '\r' || byte == '\n') {
            const char result = overflow_ ? 0 : candidate_;
            candidate_ = 0;
            overflow_ = false;
            return result;
        }
        if (candidate_) overflow_ = true;
        else candidate_ = byte;
        return 0;
    }
};
}
