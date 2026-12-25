# Bring-up application

> **4.0-inch ESP32-S3:** Read the [board porting guide](../../docs/bringup-4inch.md) first. The ES3C28P upload examples target only the 2.8-inch board.

This application owns hardware reports, diagnostic screens, the example LAN
protocol, HTTPS test sequence and RGB/audio tests. Shared drivers and Wi-Fi
live under [shared](../../shared/README.md).

```sh
.venv/bin/pio run -e bringup_es3c28p
.venv/bin/pio run -e bringup_es3c28p -t upload --upload-port /dev/ttyACM0
bash tests/host/run.sh /dev/ttyACM0 es3c28p report
```

Full bring-up opens RGB/audio. Historical environments still select subsets:
`es3c28p` (basic/Wi-Fi), `es3c28p_backend`, `es3c28p_https`, `es3c28p_av`.
Their `*_buildcheck` environments use dummy defaults and reject upload.
The [test guide](../../tests/README.md) covers all serial modes.

Ordinary environments use provisioned/saved Wi-Fi. They compile with no local
secret header, including in a fresh checkout. To embed initial defaults,
explicitly use `bringup_es3c28p_defaults` with an ignored local configuration.
Use [USB provisioning](../../tools/provisioning/README.md) to avoid embedding
secrets. With no saved or compiled credentials, Wi-Fi remains available for
manual setup and local controls continue working offline.

See [tests](./tests/README.md) and the [physical checklist](../../docs/manual-checks.md).
