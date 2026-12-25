# LAN backend round-trip example

This example reuses the board adapters and earlier diagnostics. The ESP32 polls
`GET /api/state` and sends `PUT /api/state` with `{"enabled":true}` or
`{"enabled":false}`. Responses contain numeric `value`, boolean `enabled`
and unsigned integer `revision`. The screen displays confirmed server state,
pending/error status and the age of the last valid response. Failed requests
retain the last confirmed state and mark it stale.
Background GET polling leaves the ON/OFF button enabled with a stable caption.
Only a queued/in-flight ON/OFF command shows its confirmation state; a single
command can queue behind a GET, and repeated taps cannot enqueue duplicates.
Unchanged label text is left alone to avoid unnecessary redraws.
Values must be finite and within ±1,000,000; revisions must fit an unsigned
32-bit integer.

## Configure and run

1. Use existing saved Wi-Fi or [provision it once over USB](../../tools/provisioning/README.md).
   LAN polling is disabled by default. Set
   `kBackendUrl` (`http://HOST:8080/api/state`) in [application.example.h](../../config/application.example.h),
   or select a nonsecret application configuration with `APP_CONFIG_HEADER`.
   For explicitly embedded Wi-Fi defaults and a private backend address, copy
   that template to ignored `config/application.local.h` and use
   `bringup_es3c28p_defaults` instead of `es3c28p_backend` in the commands below.
   This complete-suite variant opens RGB/audio; serial `e` opens the backend.
   Saved Wi-Fi takes priority. **Stop** pauses retries; **Forget** removes the
   saved network and returns to defaults if present, otherwise offline setup.
2. Start the backend on the development computer from the project root (trusted LAN only):

   ```sh
   .venv/bin/python examples/backend/server.py --bind 0.0.0.0 --port 8080
   ```

   To keep it running after closing the terminal, use a temporary
   systemd user service instead (run only one server at a time):

   ```sh
   systemd-run --user --unit=esp-board-backend --collect \
     --property=WorkingDirectory="$PWD" \
     "$PWD/.venv/bin/python" "$PWD/examples/backend/server.py" --bind 0.0.0.0 --port 8080
   systemctl --user status esp-board-backend.service
   # Stop it before changing server fault modes:
   systemctl --user stop esp-board-backend.service
   ```

   The URL must use an address reachable from the board's network. This
   is the LAN address of the computer running the server, not localhost.
   For a read-only route/listener/firewall/packet-header diagnostic, run
   `sudo bash tests/host/check-network.sh BOARD_IP 8080`. This does not change
   firewall rules; it captures at most ten seconds of TCP headers, without a
   payload dump. Replace `BOARD_IP` with the address shown by the board.
3. Build and upload:

   ```sh
   .venv/bin/pio run -e es3c28p_backend
   .venv/bin/pio run -e es3c28p_backend -t upload --upload-port /dev/ttyACM0
   ```

   Local configuration changes are tracked through a literal header include.
   Editing the default credentials must rebuild the Wi-Fi/backend objects;
   an unchanged image after changing credentials is a stale-build warning.

4. The board opens **Backend test**, connects using its saved network or flashed defaults, and
   displays `Value: 23.4` and confirmed OFF. Tap **Turn ON/OFF** and confirm
   state changes. **Refresh** requests a GET. **Wi-Fi** and **Controls** retain
   access to setup and the counter/brightness controls. From local controls,
   **Status → Backend test** returns here.

Serial `e` opens this page, `g` refreshes, `j` requests ON, `k` requests OFF,
`h` checks the JSON parser, and `r` reports state/counters. Requests run in an
8 KiB-stack worker with a two-entry command queue and latest-state snapshot.
Only the main task touches LVGL. Polling waits two seconds after each request;
connect/read timeouts are one second each, with a separate two-second body
deadline. Responses must supply Content-Length and fit 512 bytes; arbitrary
chunked APIs are unsupported. This example uses LAN HTTP; HTTPS is a later test.

## Repeatable checks

```sh
.venv/bin/python examples/backend/test_server.py
bash tests/host/self-test.sh
bash tests/host/run.sh /dev/ttyACM0 es3c28p wifi-link
bash tests/host/run.sh /dev/ttyACM0 es3c28p backend
bash tests/host/run.sh /dev/ttyACM0 es3c28p backend-protocol
bash tests/host/run.sh /dev/ttyACM0 es3c28p ui
bash tests/host/run.sh /dev/ttyACM0 es3c28p usb-backpressure
bash tests/host/backend-recovery.sh /dev/ttyACM0 es3c28p
```

The `backend` check verifies a new GET, parser rejection cases, acknowledged
ON/OFF commands, and restoration of the original enabled state. It exercises
the same request path as touch callbacks; physical touch still needs a person.
On failure, restoration is requested best effort and captures are retained.
The `ui` check also exercises actual button widgets across repeated GET-pending
transitions, command confirmation and offline state, restoring the live view.

The recovery script requires the normal `esp-board-backend.service` user
service above, Linux/systemd and curl. Close other serial monitors and avoid
changing state manually during the check. It takes about 90 seconds, with a
240-second deadline, and saves per-fault captures under the board profile.
It stops/restarts only this project's test backend, injects each fault over
real Wi-Fi, checks retained values, stale age, errors, loop progress and UI
event handling, then verifies automatic GET recovery after each fault. It
restores the original enabled state and normal service, including on failure
or interruption when possible. Backend revisions reset on server restart.
`BACKEND_PORT` selects another test-server port; the flashed URL must match.
The optional third argument sets the maximum loop gap (default 150000 µs).
Physical touch during outages remains a separate observation.

For manual checks, stop the server with Ctrl+C. Restart with
`--mode invalid-json`, `--mode oversized`, or `--mode http-error` for the other
error paths. Use the same address and port; only one server may bind it.
Confirm stale/error state without freezing local controls, then restart in
normal mode and verify automatic recovery. Backend state resets to OFF/revision 1
each time the test server starts.

For compilation without real credentials:

```sh
.venv/bin/pio run -e es3c28p_backend_buildcheck
```

This environment uses [dummy configuration](../../tests/fixtures/application.h).
A [pre-upload guard](../../tools/guard_fixture_upload.py) refuses uploads.
