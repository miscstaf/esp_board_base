#pragma once
#include "network/certificate_time.h"
#include <NetworkClientSecure.h>
#include <mbedtls/x509.h>
#include <ctime>

namespace security {
// CA + hostname/SNI + explicit chain date checks for the pinned Arduino SDK,
// whose mbedTLS configuration omits automatic certificate date validation.
class VerifiedClient : public NetworkClientSecure {
    IPAddress route;
    bool pinned;
    int error = 0;
public:
    explicit VerifiedClient(const char *ca) : pinned(false) { setCACert(ca); }
    VerifiedClient(const char *ca, IPAddress address) : route(address), pinned(true) { setCACert(ca); }
    int verificationError() const { return error; }
    int connect(const char *host, uint16_t port, int32_t timeout) override {
        error = 0;
        if (time(nullptr) < 1767225600) { error = MBEDTLS_ERR_X509_CERT_VERIFY_FAILED; return 0; }
        _timeout = timeout;
        const int connected = pinned
            ? NetworkClientSecure::connect(route, port, host, _CA_cert, nullptr, nullptr)
            : NetworkClientSecure::connect(host, port, timeout);
        if (!connected) {
            char description[128];
            error = NetworkClientSecure::lastError(description,sizeof(description));
            return 0;
        }
        time_t epoch = time(nullptr);
        tm utc{};
        const auto *peer = getPeerCertificate();
        bool valid = epoch >= 1767225600 && gmtime_r(&epoch,&utc) && peer;
        const certificate_time::Utc now{utc.tm_year+1900,utc.tm_mon+1,utc.tm_mday,utc.tm_hour,utc.tm_min,utc.tm_sec};
        for (auto *cert=peer;cert;cert=cert->next) {
            const auto &a=cert->valid_from; const auto &b=cert->valid_to;
            valid = certificate_time::withinValidity(now,{a.year,a.mon,a.day,a.hour,a.min,a.sec},
                {b.year,b.mon,b.day,b.hour,b.min,b.sec}) && valid;
        }
        if (!valid) { error = MBEDTLS_ERR_X509_CERT_VERIFY_FAILED; stop(); return 0; }
        return 1;
    }
};
}
