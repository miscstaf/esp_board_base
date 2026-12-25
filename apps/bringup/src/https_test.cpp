#if APP_HTTPS_TEST
#include "https_test.h"
#include "network/wifi_service.h"
#include "network/certificate_time.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <mbedtls/x509.h>
#include <algorithm>
#include <atomic>
#include <ctime>
#include <sys/time.h>

extern const uint8_t root_ca[] asm("_binary_shared_security_certs_isrg_root_x1_pem_start");

namespace https_test {
namespace {
constexpr char kValidHost[] = "valid.x1.test-certs.letsencrypt.org";
constexpr char kValidUrl[] = "https://valid.x1.test-certs.letsencrypt.org/";
constexpr char kExpiredHost[] = "expired.x1.test-certs.letsencrypt.org";
constexpr time_t kEarliestTime = 1735689600; // 2025-01-01; never validate at 1970.
QueueHandle_t snapshots = nullptr;
std::atomic<bool> wifi_up{false}, requested{true}, busy{true};
std::atomic<bool> fresh_clock_requested{false};
State current;

// The pinned Arduino SDK has CONFIG_MBEDTLS_HAVE_TIME but lacks
// CONFIG_MBEDTLS_HAVE_TIME_DATE. Keep normal CA/hostname validation, then
// inspect every peer-chain certificate before HTTPClient can send any bytes.
class CheckedClient final : public NetworkClientSecure {
    int verification_error = 0;
    bool date_checked = false, date_rejected = false;
public:
    int connect(const char *host, uint16_t port, int32_t timeout) override {
        verification_error = 0;
        date_checked = date_rejected = false;
        time_t epoch = time(nullptr);
        struct tm utc{};
        if (epoch < kEarliestTime) {
            verification_error = MBEDTLS_ERR_X509_CERT_VERIFY_FAILED;
            return 0;
        }
        if (!NetworkClientSecure::connect(host, port, timeout)) {
            char detail[128];
            verification_error = NetworkClientSecure::lastError(detail, sizeof(detail));
            return 0;
        }
        epoch = time(nullptr);
        if (epoch < kEarliestTime || !gmtime_r(&epoch, &utc)) {
            verification_error = MBEDTLS_ERR_X509_CERT_VERIFY_FAILED;
            stop();
            return 0;
        }
        const certificate_time::Utc now{utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
                                         utc.tm_hour, utc.tm_min, utc.tm_sec};
        const auto *peer = getPeerCertificate();
        bool valid = peer != nullptr;
        for (auto *cert = peer; cert; cert = cert->next) {
            const auto &from = cert->valid_from;
            const auto &until = cert->valid_to;
            valid = certificate_time::withinValidity(now,
                {from.year, from.mon, from.day, from.hour, from.min, from.sec},
                {until.year, until.mon, until.day, until.hour, until.min, until.sec}) && valid;
        }
        date_checked = peer != nullptr;
        if (!valid) {
            date_rejected = peer != nullptr;
            verification_error = MBEDTLS_ERR_X509_CERT_VERIFY_FAILED;
            stop();
            return 0;
        }
        return 1;
    }
    int verificationError() const { return verification_error; }
    bool dateChecked() const { return date_checked; }
    bool dateRejected() const { return date_rejected; }
};

void publish(State &s, const char *note) {
    strlcpy(s.note, note, sizeof(s.note));
    ++s.generation;
    xQueueOverwrite(snapshots, &s);
}
bool synchronizeClock(State &s) {
    if (time(nullptr) < kEarliestTime) {
        configTime(0, 0, "time.cloudflare.com", "pool.ntp.org", "time.google.com");
        const uint32_t started = millis();
        while (time(nullptr) < kEarliestTime && millis() - started < 15000 && wifi_up.load())
            vTaskDelay(pdMS_TO_TICKS(100));
        s.ntp_sync = time(nullptr) >= kEarliestTime;
    }
    s.epoch = time(nullptr);
    s.clock_valid = s.epoch >= kEarliestTime;
    return s.clock_valid;
}
const char *getVerified(State &s) {
    CheckedClient transport;
    transport.setCACert(reinterpret_cast<const char *>(root_ca));
    transport.setHandshakeTimeout(5); // seconds, unlike HTTPClient's ms timeouts.
    HTTPClient http;
    http.setConnectTimeout(3000);
    http.setTimeout(3000);
    http.setReuse(false);
    http.useHTTP10(true);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    if (!http.begin(transport, kValidUrl)) return "HTTPS URL initialization failed";
    s.status = http.GET();
    // The pinned client's lastError() returns a positive socket descriptor on
    // success. Only CheckedClient's normalized verification result is an error.
    s.tls_error = transport.verificationError();
    s.date_checked = transport.dateChecked();
    const char *error = nullptr;
    const int size = http.getSize();
    if (s.status != 200) error = "Verified HTTPS request failed";
    else if (size <= 0 || size > 8192) error = "Unexpected HTTPS response size";
    else {
        uint8_t buffer[256];
        auto *stream = http.getStreamPtr();
        const uint32_t started = millis();
        while (s.bytes < static_cast<uint32_t>(size) && millis() - started < 5000 && wifi_up.load()) {
            const int available = stream->available();
            if (available > 0) {
                const size_t count = std::min<size_t>({sizeof(buffer), static_cast<size_t>(available), static_cast<size_t>(size) - s.bytes});
                const int received = stream->read(buffer, count);
                if (received > 0) s.bytes += received;
            } else if (!stream->connected()) break;
            else vTaskDelay(pdMS_TO_TICKS(5));
        }
        if (s.bytes != static_cast<uint32_t>(size)) error = "HTTPS body timeout / truncated";
    }
    s.verified = error == nullptr && s.date_checked;
    if (!error && !s.date_checked) error = "Certificate date check unavailable";
    http.end();
    return error;
}
bool rejectExpired(State &s) {
    CheckedClient transport;
    transport.setCACert(reinterpret_cast<const char *>(root_ca));
    transport.setHandshakeTimeout(5);
    const bool connected = transport.connect(kExpiredHost, 443, 3000);
    s.reject_error = transport.verificationError();
    s.expired_date = transport.dateRejected();
    // A DNS error, refused TCP connection or timeout is not a certificate PASS.
    s.rejected = !connected && s.reject_error == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED;
    transport.stop();
    return s.rejected;
}
void worker(void *) {
    State s;
    s.ready = true;
    publish(s, "Waiting for Wi-Fi");
    for (;;) {
        if (wifi_up.load() && requested.exchange(false)) {
            const uint32_t runs = s.runs + 1, passes = s.passes, errors = s.errors, generation = s.generation;
            s = State{};
            s.ready = true;
            s.runs = runs; s.passes = passes; s.errors = errors; s.generation = generation;
            const uint32_t started = millis();
            publish(s, "Synchronizing clock...");
            const char *error = nullptr;
            if (fresh_clock_requested.exchange(false)) {
                const timeval unset{};
                s.clock_reset = settimeofday(&unset, nullptr) == 0;
                if (!s.clock_reset) error = "Diagnostic clock reset failed";
            }
            if (!error && !synchronizeClock(s)) error = "Clock unavailable; TLS not attempted";
            if (!error) {
                publish(s, "Resolving HTTPS host...");
                IPAddress address;
                s.dns = WiFi.hostByName(kValidHost, address) == 1;
                if (!s.dns) error = "Internet DNS lookup failed";
            }
            if (!error) {
                publish(s, "Checking verified HTTPS...");
                error = getVerified(s);
            }
            if (!error) {
                publish(s, "Checking expired certificate...");
                if (!rejectExpired(s)) error = "Expired-certificate check failed";
            }
            s.pending = false;
            s.passed = !error;
            s.duration_ms = millis() - started;
            if (s.passed) ++s.passes; else ++s.errors;
            publish(s, error ? error : "PASS: verified; expired rejected");
            busy.store(false, std::memory_order_release);
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
}
bool begin() {
    snapshots = xQueueCreate(1, sizeof(State));
    if (!snapshots || xTaskCreate(worker, "https-test", 12288, nullptr, 1, nullptr) != pdPASS) {
        if (snapshots) vQueueDelete(snapshots);
        snapshots = nullptr;
        busy.store(false);
        return false;
    }
    return true;
}
void update() {
    wifi_up.store(connectivity::state().connected, std::memory_order_relaxed);
    if (snapshots) xQueueReceive(snapshots, &current, 0);
}
bool requestRun(bool fresh_clock) {
    if (!snapshots || !wifi_up.load()) return false;
    bool expected = false;
    if (!busy.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) return false;
    fresh_clock_requested.store(fresh_clock);
    requested.store(true);
    return true;
}
const State &state() { return current; }
void printReport() {
    Serial.printf("HTTPS status: ready=%u pending=%u runs=%lu passes=%lu errors=%lu result=%s\n",
        current.ready, current.pending || busy.load(), static_cast<unsigned long>(current.runs),
        static_cast<unsigned long>(current.passes), static_cast<unsigned long>(current.errors),
        current.runs == 0 ? "NOT_RUN" : current.pending ? "RUNNING" : current.passed ? "PASS" : "FAIL");
    Serial.printf("HTTPS checks: clock=%u dns=%u verified=%u http=%d bytes=%lu expired_rejected=%u tls_error=%d reject_error=%d duration=%lu ms date_checked=%u expired_date=%u\n",
        current.clock_valid, current.dns, current.verified, current.status,
        static_cast<unsigned long>(current.bytes), current.rejected, current.tls_error, current.reject_error,
        static_cast<unsigned long>(current.duration_ms), current.date_checked, current.expired_date);
    Serial.printf("HTTPS clock: epoch=%lld; trust=ISRG-Root-X1; verify=required reset=%u ntp_sync=%u\n",
        static_cast<long long>(current.epoch), current.clock_reset, current.ntp_sync);
    Serial.printf("HTTPS note: %s\n", current.note);
}
}
#endif
