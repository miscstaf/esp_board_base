# Internet HTTPS diagnostic

This example checks internet access independently of the LAN backend. It uses
the same provisioned/saved Wi-Fi as the [backend example](../backend/README.md).
The original manual diagnostics and LAN-only application remain selectable.

The board connects automatically, opens **Internet HTTPS**, and runs once:

1. Obtain a plausible UTC clock through SNTP if the clock is unset. Certificate
   validity is checked against this clock; TLS is skipped if synchronization
   fails within 15 seconds. The configured servers are `time.cloudflare.com`,
   `pool.ntp.org` and `time.google.com` (UDP 123). SNTP is not authenticated.
2. Resolve `valid.x1.test-certs.letsencrypt.org` through the network's DNS.
3. Fetch `https://valid.x1.test-certs.letsencrypt.org/` using the embedded
   ISRG Root X1 certificate. Require verified TLS, HTTP 200 and a complete body
   between 1 and 8,192 bytes. Responses are read into a 256-byte scratch buffer;
   redirects and chunked responses are not accepted by this diagnostic.
4. Attempt TLS to `expired.x1.test-certs.letsencrypt.org` with the same root.
   Require certificate verification error `-0x2700` (`-9984`). DNS, TCP and
   timeout failures do not count as a successful negative check.

These are official [Let's Encrypt test sites](https://letsencrypt.org/certificates/).
They receive public GET/TLS requests without application credentials or state.
No insecure TLS mode or HTTP fallback is used.

The pinned SDK enables `CONFIG_MBEDTLS_HAVE_TIME` but omits
`CONFIG_MBEDTLS_HAVE_TIME_DATE`; its TLS library therefore accepts expired
certificates unless the application adds date validation. The diagnostic's
`CheckedClient` keeps the SDK's required CA/hostname validation, then checks
every peer-chain certificate's not-before/not-after fields against UTC before
returning a connected client to HTTPClient. A date failure closes the socket
before any HTTP request and is reported as `-9984`. Both checks must pass.
The report records `date_checked` and whether the expired endpoint failed this
explicit date check. The initial negative test caught this missing SDK check;
it was not treated as a PASS. UTC boundary tests live in
[certificate_time.cpp](../../tests/native/certificate_time.cpp).
The pinned client's raw `lastError()` also returns a positive socket descriptor
on success; diagnostics normalize successful connections to error zero.

This is a fixed-host diagnostic;
it does not configure the LAN backend URL to use HTTPS or implement arbitrary
internet APIs. It does not check revocation/OCSP or every certificate failure.

The new worker has a 12 KiB stack and publishes state through a latest-state
queue. Only the main task updates LVGL. TCP connection and HTTP read timeouts
are three seconds, TLS handshakes five seconds and body reading five seconds.
DNS uses the framework resolver's timeout policy. Failures are shown on screen;
there is no periodic public-server polling. Tap **Run again** to repeat.
Concurrent repeat requests are rejected. The LAN backend polls only if configured.

## Build and run

Use existing saved Wi-Fi or [provision it over USB](../../tools/provisioning/README.md).
No additional secret is needed. Ordinary builds ignore the private local
header; `bringup_es3c28p_defaults` explicitly opts into compiled defaults.

```sh
.venv/bin/pio run -e es3c28p_https
.venv/bin/pio run -e es3c28p_https -t upload --upload-port /dev/ttyACM0
bash tests/host/run.sh /dev/ttyACM0 es3c28p https
bash tests/host/run.sh /dev/ttyACM0 es3c28p ui
# Only with a configured and running LAN server:
bash tests/host/run.sh /dev/ttyACM0 es3c28p backend
bash tests/host/run.sh /dev/ttyACM0 es3c28p usb-backpressure
```

Serial `i` opens the HTTPS screen, `n` requests another run, and `r` reports
the clock, individual results, counters and elapsed time. The host `https`
check waits for any startup run, requires a new completed run with all checks
passing, and verifies the same boot session, loop progress and maximum loop
gap (default 150,000 µs). The complete host invocation has a 60-second deadline.
Logs are saved per profile in `.test-results/`. An existing clock is reused on
repeat runs; a later run alone does not establish a fresh SNTP synchronization.

Additional diagnostic commands are `f` for a fresh clock synchronization and
TLS run, `l` for a deliberate station link drop with normal automatic retry,
`o` for Stop, `q` to resume the same selected network, and `a` to explicitly
switch to flashed defaults. Enter one command per line and press Enter; echoed
report text is ignored. The recovery script uses `q` to preserve saved user
settings. `m` checks
allocator integrity; `t` repeats the 64 KiB PSRAM patterns. These hooks do not
change the private default configuration. Do not clear the clock in other
tasks while a TLS connection is running.

```sh
bash tests/host/network-recovery.sh /dev/ttyACM0 es3c28p
bash tests/host/stability.sh /dev/ttyACM0 es3c28p 1800 60
```

The [test guide](../../tests/README.md) defines the monitored values, thresholds
and limitations. The thirty-minute check repeats HTTPS/UI/integrity tests and
saves idle memory samples. Physical observations are postponed to the
[manual checklist](../../docs/manual-checks.md).

**Backend** opens the earlier application; its **Wi-Fi** button opens setup.
**Controls** opens local controls, where **Status / Wi-Fi / reset → Internet
HTTPS** returns here. Physical touch, visible text and responsiveness must
still be observed separately from serial/injected-event checks.

For builds without real credentials, `es3c28p_https_buildcheck` uses the existing
fixture and upload guard. For a different board, add an HTTPS environment that
extends its backend profile, includes `APP_HTTPS_TEST=1`, and embeds the same
public CA file. Keep its actual profile ID in host checks and result reports.
The screen uses logical dimensions; larger physical displays need their own
validation.

## Certificate maintenance

The [public trust anchor](../../shared/security/certs/isrg-root-x1.pem) comes
from [Let's Encrypt's certificate repository](https://letsencrypt.org/certs/isrgrootx1.pem).
DER SHA-256 fingerprint:

```text
96:BC:EC:06:26:49:76:F3:74:60:77:9A:CF:28:C5:A7:CF:E8:A3:C0:AA:E1:1A:8F:FC:EE:05:C0:BD:DF:08:C6
```

The supplied certificate's validity ends on 2035-06-04. Trust policies and
test endpoints can change earlier; review the official repository when a
previously passing test fails. Update the trust anchor and endpoint together,
then rerun both positive and negative checks. Do not disable verification.
