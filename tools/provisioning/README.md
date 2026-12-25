# Device-stored secrets over USB

> **4.0-inch ESP32-S3:** Read the [board porting guide](../../docs/bringup-4inch.md) first. The ES3C28P upload examples target only the 2.8-inch board.

Provision once, then build/upload applications without secrets in the workspace.
The tool uses the Linux serial port directly and needs only a C++17 compiler;
it builds its executable under ignored `.test-results/`. It locks the serial
port, disables TTY echo and verifies the provisioning firmware before sending
an operation. Close serial monitors first. Payloads are not printed or passed
in process arguments. USB data is hex encoded, not encrypted.

## First setup or changes

```sh
.venv/bin/pio run -e provision_es3c28p -t upload --upload-port /dev/ttyACM0
# Hidden prompts; stores Wi-Fi without testing association:
bash tools/provisioning/provision.sh /dev/ttyACM0 wifi
# Hidden prompt for an application token:
bash tools/provisioning/provision.sh /dev/ttyACM0 set myapp api-key
# Or read 1-512 bytes verbatim from an existing file outside the repository:
bash tools/provisioning/provision.sh /dev/ttyACM0 set myapp api-key --file /secure/location/token
bash tools/provisioning/provision.sh /dev/ttyACM0 has myapp api-key
.venv/bin/pio run -e starter_es3c28p -t upload --upload-port /dev/ttyACM0
```

The device reports only OK, PRESENT, MISSING or ERROR. `has` exits 3 for missing,
0 for present; failures exit 1. App IDs allow 1–11 lowercase letters/digits/
hyphens, keys 1–15. Use a unique app ID per application. The same `set` command
explicitly replaces a key. To remove it:

```sh
bash tools/provisioning/provision.sh /dev/ttyACM0 delete myapp api-key
```

Deletion is logical removal; it is not a guarantee of physical flash purging.
Remove saved Wi-Fi through bring-up's explicit **Forget** control, which
returns to compiled defaults if present or offline setup otherwise.
There is no secret-export command. The tool leaves source files alone: after
successful provisioning, remove any workspace copy yourself or retain an
external backup. Hidden prompts avoid creating one at all. Do not pipe secrets
through shell command arguments, record serial payloads, or commit them.

Provisioning is a separate firmware step so normal applications do not expose
a USB secret-writing interface. While provisioning firmware is installed,
anyone with access to that USB port can change its stored configuration.

## Storage compatibility

Wi-Fi uses the existing versioned `wifi-settings/credentials` blob, allowing
both bring-up and starter to auto-connect with the same network. USB provisioning
writes immediately; touchscreen edits still save only after a successful join.
Other keys use `app-<id>` namespaces via the
[shared API](../../shared/secrets/include/secrets/store.h). Read values as bytes
with explicit lengths; strings are not automatically terminated.

All apps use the same checked-in [partition map](../../boards/es3c28p/partitions.csv).
Ordinary builds/uploads never generate or flash a secrets partition image.
Credentials persist across power cycles and app switches provided NVS and its
layout are retained. Full flash erase or incompatible partition/schema changes
can destroy them. Do not use full erase for normal app development.
The NVS region is 20 KiB total, shared with system data; this is small-value
storage, not a bulk certificate/file store. Handle write failures without
clearing other settings.

## Optional compiled defaults

The default workflow uses stored credentials. For an initial firmware image
that must include defaults, copy
[application.example.h](../../config/application.example.h) to ignored
`config/application.local.h`, then select `bringup_es3c28p_defaults`.
Saved credentials take priority. Other ordinary environments ignore that local
header. API tokens should use the provisioning tool rather than compiled code.
Deleting the local header later does not remove secrets from previously built
firmware, caches, flash backups or other copies. Keep such artifacts private.

## Security scope

Plain NVS provides persistence, not encrypted secret storage. Namespaces do not
isolate applications against malicious firmware; code running on the device
can access them. This implementation changes no eFuses, debug restrictions,
Secure Boot settings or encryption configuration.

For production credentials, evaluate ESP32-S3 NVS encryption with hardware-backed
key protection and a firmware trust policy separately. This can require a
custom SDK/build configuration and affect development/recovery. It is not
enabled or validated by this restructure.

References: [Arduino Preferences](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/preferences.html),
[ESP32-S3 NVS encryption](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32s3/api-reference/storage/nvs_encryption.html).

## Tests

[Provisioning tests](../../apps/provision/tests/README.md) distinguish native
and simulated USB coverage from the physical retention/app-switch checks.
