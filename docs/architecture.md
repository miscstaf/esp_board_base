# Repository architecture

> **4.0-inch ESP32-S3:** Read the [board porting guide](./bringup-4inch.md) first. The ES3C28P upload examples target only the 2.8-inch board.

## Ownership

| Location | Responsibility |
| --- | --- |
| [apps/bringup](../apps/bringup/) | Diagnostic startup, screens, backend example protocol, HTTPS test sequences and hardware acceptance procedures. |
| [apps/starter](../apps/starter/) | Minimal independent application; application state and screens belong here. |
| [apps/provision](../apps/provision/) | Dedicated USB provisioning firmware. |
| [shared](../shared/) | Local PlatformIO libraries with reusable public headers and private implementations. |
| [boards](../boards/) | Hardware settings, profiles, TFT flags, panel initialization and stable partition maps. |
| [tests/native](../tests/native/) | Shared logic and diagnostic framing tests run without a board. |
| [tests/host](../tests/host/) | Reusable serial transport, bring-up runners and host fixtures. |
| [tools/provisioning](../tools/provisioning/) | Linux USB provisioning client; no secrets on command lines. |
| [examples/backend](../examples/backend/) | Optional development-computer server, independent of firmware builds. |
| [docs/results](./results/) | Template for private hardware test notes. |

The root PlatformIO project uses `src_dir = .` with an explicit exclude-all,
include-selected-app-and-board source filter per environment. Shared code is
built as local libraries from `shared/`. Build outputs and dependencies are
separate per environment. Never add an unfiltered `+<*>`: that would compile
multiple entry points. Run PlatformIO builds sequentially within a checkout;
use separate clones/worktrees for concurrent builds of the same environment.
Only the chosen application is uploaded. Multiple firmware applications do not
run simultaneously on this ESP32; multiple boards can run different applications.

## Add an application

1. Copy [starter](../apps/starter/) to `apps/<name>/`.
2. Rename its environment to `<name>_es3c28p` and change the source filter to
   `+<apps/<name>/src/>`; keep `-<*>` and the selected board source filter.
3. Keep its screens, assets, business logic and protocol clients inside that
   application. Add its tests under `apps/<name>/tests/` and document commands.
4. Allocate an application ID of 1–11 lowercase letters, digits or hyphens for
   secret storage. Each application owns `app-<id>`; key names are at most
   15 characters. Namespaces organize data; any installed firmware can access
   other namespaces. This is not a security sandbox.
5. Build with `.venv/bin/pio run -e <name>_es3c28p`. Use the same environment
   for upload. Use a different directory/environment for another application.

[Bring-up](../apps/bringup/README.md) remains available independently; do not
copy its diagnostic screens into every product. The example backend and TLS
test endpoints are not general backend/security APIs. The shared Wi-Fi service
has no LVGL dependency and publishes copied state from its worker. Only the
application's main/UI task owns LVGL. Its `update()` and `state()` calls assume
that single owner; other tasks should use their own queues.

## Board support

The shared board adapter exposes display/backlight, FT6336 touch, guarded I²C,
and fixed-format ES8311 setup. ES3C28P-specific pins and panel initialization are
under [boards/es3c28p](../boards/es3c28p/). All translation units receive the
same TFT configuration. For a different controller, implement another adapter
rather than changing dimensions alone. Capabilities and physical checks must
be recorded per board. The current backlight adapter requires a GPIO.

## Stable persistent storage

[partitions.csv](../boards/es3c28p/partitions.csv) exactly preserves the previous
16 MiB default layout, including the NVS region at `0x9000`, size `0x5000`.
All ES3C28P applications inherit this map. The two app slots do not constitute
an implemented OTA updater or app selector.

- `wifi-settings/credentials` retains the existing version-1, 99-byte SSID and
  password blob. Bring-up touchscreen saves and USB provisioning use this same
  format. The existing reconnect, successful-save and write-suppression policy
  remains in the shared Wi-Fi worker.
- `app-<id>/<key>` stores application-specific secret bytes, 1–512 bytes per
  key, through the [secret API](../shared/secrets/include/secrets/store.h).
  Reads return a byte length; values are not automatically NUL-terminated.
- Normal application uploads do not write NVS. Secrets change only through
  explicit provisioning, successful touchscreen network saves or explicit
  Forget/delete actions. Provisioning Wi-Fi stores the supplied pair without
  testing association; firmware then connects using the existing retry policy.
- There is no automatic erase-on-initialization-error or automatic NVS image
  generation during builds. A full-chip erase, NVS erase, or incompatible
  partition/schema change can lose credentials. Keep secret backups outside
  the workspace if recovery is needed. Application settings resets must not
  clear unrelated namespaces.

See the [provisioning guide](../tools/provisioning/README.md) for first setup,
rotation, deletion, compiled defaults and encryption limitations.

## Validation

Run shared tests and the application-specific build before uploading:

```sh
bash tests/native/run.sh
bash tests/host/self-test.sh
bash tests/host/session-self-test.sh
bash tests/host/provisioning-self-test.sh
.venv/bin/pio run -e bringup_es3c28p -e starter_es3c28p -e provision_es3c28p
bash tests/host/application-isolation.sh
```

For bring-up, use the existing [host modes](../tests/README.md), then its
[physical checklist](./manual-checks.md). Starter and provisioning have their
own acceptance steps in their application test guides. Build/host fixtures do
not establish that a new firmware revision works on physical hardware.
