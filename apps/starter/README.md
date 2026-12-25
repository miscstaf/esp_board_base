# Independent application starter

> **4.0-inch ESP32-S3:** Read the [board porting guide](../../docs/bringup-4inch.md) first. The ES3C28P upload examples target only the 2.8-inch board.

A minimal touchscreen counter demonstrates the shared display, touch, LVGL
runtime and Wi-Fi service. Network failure does not block the counter. BOOT
cycles backlight brightness. No bring-up source, test backend or public HTTPS
test endpoint is included.

```sh
.venv/bin/pio run -e starter_es3c28p
.venv/bin/pio run -e starter_es3c28p -t upload --upload-port /dev/ttyACM0
```

The starter automatically loads the existing `wifi-settings` credentials. With
no saved credentials it stays offline until [provisioned](../../tools/provisioning/README.md).
The ordinary build does not require the private configuration header.

Copy this directory and update the environment name/source filter to make a
new application. Add its code under `src/`, assets under `assets/` when needed,
and app tests under `tests/`. Use a unique app ID for
[secret storage](../../shared/secrets/include/secrets/store.h), such as
`starter` with key `api-key`. Optional app-specific compile configuration can
be selected with `APP_CONFIG_HEADER` and that app's include path; never commit
real secrets. See [architecture](../../docs/architecture.md) and [tests](./tests/README.md).
