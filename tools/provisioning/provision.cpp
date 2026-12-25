#include <cerrno>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <termios.h>
#include <unistd.h>
#include "secrets/protocol.h"
#include "network/wifi_policy.h"

namespace {
struct Port {
    int fd = -1;
    termios previous{};
    bool configured = false;
    explicit Port(const char *path) {
        fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) throw std::runtime_error("Cannot open serial port");
        if (flock(fd, LOCK_EX | LOCK_NB) || tcgetattr(fd, &previous)) {
            close(fd); fd = -1;
            throw std::runtime_error("Serial port busy or unavailable");
        }
        auto raw = previous;
        cfmakeraw(&raw);
        cfsetispeed(&raw, B115200); cfsetospeed(&raw, B115200);
        raw.c_cflag |= CLOCAL | CREAD;
        raw.c_cflag &= ~(HUPCL | CRTSCTS);
        if (tcsetattr(fd, TCSANOW, &raw)) {
            close(fd); fd = -1;
            throw std::runtime_error("Cannot configure serial port");
        }
        configured = true;
        tcflush(fd, TCIOFLUSH);
    }
    ~Port() {
        if (configured) tcsetattr(fd, TCSANOW, &previous);
        if (fd >= 0) close(fd);
    }
    std::string exchange(const std::string &request) {
        using Clock = std::chrono::steady_clock;
        const auto deadline = Clock::now() + std::chrono::seconds(12);
        size_t sent = 0;
        std::string line;
        while (Clock::now() < deadline) {
            pollfd p{fd, static_cast<short>(sent < request.size() ? POLLOUT : POLLIN), 0};
            if (poll(&p, 1, 200) < 0 && errno != EINTR) break;
            if (p.revents & (POLLERR | POLLHUP | POLLNVAL)) break;
            if (sent < request.size() && (p.revents & POLLOUT)) {
                const auto n = ::write(fd, request.data() + sent, request.size() - sent);
                if (n > 0) sent += static_cast<size_t>(n);
            } else if (p.revents & POLLIN) {
                char c = 0;
                if (::read(fd, &c, 1) != 1) continue;
                if (c == '\n') {
                    if (line.rfind("SP1 ", 0) == 0) return line;
                    line.clear();
                } else if (c != '\r') {
                    if (line.size() == device_secrets::kMaxLine) throw std::runtime_error("Invalid device response");
                    line += c;
                }
            }
        }
        throw std::runtime_error("Device timed out; upload provision_es3c28p and close other serial tools");
    }
};
std::string hidden(const char *prompt) {
    char *value = getpass(prompt);
    if (!value) throw std::runtime_error("Cannot read hidden input");
    std::string result(value);
    explicit_bzero(value, std::strlen(value));
    return result;
}
std::string hex(const std::string &value) {
    if (value.empty()) return "-";
    std::string result;
    constexpr char digits[] = "0123456789abcdef";
    for (unsigned char c : value) { result += digits[c >> 4]; result += digits[c & 15]; }
    return result;
}
void wipe(std::string &s) { if (!s.empty()) explicit_bzero(s.data(), s.size()); }
}
int main(int argc, char **argv) {
    try {
        if (argc < 3) throw std::runtime_error(
            "Usage: provision.sh PORT wifi | set APP KEY [--file FILE] | has APP KEY | delete APP KEY");
        const std::string action = argv[2];
        std::string request;
        if (action == "wifi" && argc == 3) {
            auto ssid = hidden("SSID (hidden): ");
            auto password = hidden("Wi-Fi password (hidden; empty for open network): ");
            const bool valid = !wifi_policy::validate(ssid.c_str(), password.c_str());
            if (valid) request = "SP1 WIFI " + hex(ssid) + " " + hex(password) + "\n";
            wipe(ssid); wipe(password);
            if (!valid) throw std::runtime_error("Invalid Wi-Fi credentials");
        } else if ((action == "set" || action == "has" || action == "delete") && argc >= 5) {
            if (!device_secrets::identifier(argv[3], 11) || !device_secrets::identifier(argv[4], 15))
                throw std::runtime_error("APP: 1-11 and KEY: 1-15 lowercase letters/digits/hyphens");
            const std::string prefix = std::string("SP1 ") + (action == "set" ? "SET " : action == "has" ? "HAS " : "DEL ") + argv[3] + " " + argv[4];
            if (action == "set") {
                std::string value;
                if (argc == 7 && std::string(argv[5]) == "--file") {
                    std::ifstream file(argv[6], std::ios::binary);
                    if (!file) throw std::runtime_error("Cannot open secret input file");
                    char data[device_secrets::kMaxSecret + 1] = {};
                    file.read(data, sizeof(data));
                    value.assign(data, static_cast<size_t>(file.gcount()));
                    explicit_bzero(data, sizeof(data));
                } else if (argc == 5) value = hidden("Secret (hidden): ");
                else throw std::runtime_error("Use set APP KEY [--file FILE]");
                if (value.empty() || value.size() > device_secrets::kMaxSecret) {
                    wipe(value); throw std::runtime_error("Secret must contain 1-512 bytes");
                }
                request = prefix + " " + hex(value) + "\n";
                wipe(value);
            } else {
                if (argc != 5) throw std::runtime_error("Unexpected arguments");
                request = prefix + "\n";
            }
        } else throw std::runtime_error("Invalid action or argument count");
        Port port(argv[1]);
        if (port.exchange("SP1 PING\n") != "SP1 READY") throw std::runtime_error("Wrong firmware/protocol");
        const auto result = port.exchange(request);
        wipe(request);
        if (result == "SP1 OK" || result == "SP1 PRESENT" || result == "SP1 MISSING") {
            std::cout << result << '\n';
            return result == "SP1 MISSING" ? 3 : 0;
        }
        throw std::runtime_error("Provisioning failed; secret values were not logged");
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
