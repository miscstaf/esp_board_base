#include "diagnostics/serial_command.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

std::string commands(const std::string &input) {
    diagnostics::SerialCommand parser;
    std::string result;
    for (char c : input) if (const char command = parser.push(c)) result += command;
    return result;
}
int main(int argc, char **argv) {
    assert(commands("r").empty());
    assert(commands("r\n") == "r");
    assert(commands("r\r\n\nz\nv\r") == "rzv");
    assert(commands("mtvh\n").empty());
    assert(commands(std::string(4096, 'a') + "\na\n") == "a");
    assert(commands("Wi-Fi defaults: pre-flashed; saved user network takes priority.\r\n"
                    "HTTPS commands: i page, n TLS check, a reconnect defaults\r\n"
                    "Heap integrity: PASS\r\n").empty());
    // Replay an actual captured boot/report stream without executing any of it.
    if (argc == 2) {
        std::ifstream capture(argv[1]);
        assert(capture.good());
        const std::string text((std::istreambuf_iterator<char>(capture)), {});
        assert(!text.empty() && commands(text).empty());
    }
    std::puts("Serial command framing: explicit lines, CRLF, noise/overflow and echoed reports: PASS");
}
