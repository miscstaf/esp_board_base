# Repeatable board diagnostics

> **4.0-inch ESP32-S3:** Read the [board porting guide](../docs/bringup-4inch.md) first. The ES3C28P upload examples target only the 2.8-inch board.

Run the same checks on each physical board. Select a board profile explicitly;
record the PCB revision and unit identifier as well as the model. A build proves
compilation; a serial report proves communication; visual checks need a person.

## Structure

| Location | Purpose |
| --- | --- |
| [../boards/](../boards/) | Hardware sections inherited by application environments; flash, PSRAM and USB settings. |
| [Board profiles](../boards/es3c28p/include/boards/) | Board pins, capabilities, touch mapping and TFT library configuration. |
| [Board adapters](../boards/) | Board-specific panel initialization. |
| [Bring-up diagnostics](../apps/bringup/src/diagnostics/) | Reusable memory, display, backlight and touch test screens. |
| [Touch adapter](../shared/board_support/src/touch_input.cpp) | FT6336 controller adapter implementing the shared touch interface. |
| [Connectivity](../shared/connectivity/) | Wi-Fi worker, bounded command/state queues, scan and connection management. |
| [../examples/backend/](../examples/backend/) | LAN HTTP server, contract tests and connected touchscreen example instructions. |
| [../examples/https/](../examples/https/) | Internet DNS, clock, verified HTTPS and expired-certificate rejection example. |
| [host/](./host/) | Bounded Linux serial checks and USB stalled-reader regression. |
| [native/](./native/) | Geometry, Wi-Fi/storage policy, certificate time, serial framing, audio signal and secrets protocol checks without a board. |
| [../docs/results/](../docs/results/) | Test report template; keep completed reports private. |
| `.test-results/<profile>/<UTC timestamp>-<unique suffix>/` | Local serial captures and machine results; ignored by Git. |

## Build and run

From the project root, with the existing local PlatformIO environment:

```sh
export PLATFORMIO_CORE_DIR="$PWD/.pio-core"
bash tests/native/run.sh
bash tests/host/self-test.sh
bash tests/host/session-self-test.sh
bash tests/host/provisioning-self-test.sh
.venv/bin/pio run -e es3c28p
.venv/bin/pio device list
.venv/bin/pio run -e es3c28p -t upload --upload-port /dev/ttyACM0
bash tests/host/run.sh /dev/ttyACM0 es3c28p report
bash tests/host/run.sh /dev/ttyACM0 es3c28p usb-backpressure
bash tests/host/run.sh /dev/ttyACM0 es3c28p ui
bash tests/host/run.sh /dev/ttyACM0 es3c28p wifi-scan
# After connecting using the touchscreen:
bash tests/host/run.sh /dev/ttyACM0 es3c28p wifi-link
```

Replace the environment and port for another board. Upload replaces firmware;
preserve any factory firmware first. Close other monitors before running serial
checks. Native tests require a C++17 compiler. Host tests require Linux, Bash,
GNU coreutils (`timeout`, `stty`, `mktemp`), `grep`, and `awk`.
Serial host runners also require util-linux `flock` and reject another suite
runner holding the same device before configuring or writing to the port.

Each `run.sh` invocation has a 60-second outer deadline. The report check takes about four
seconds; the USB pressure check about thirty; the UI event check about seven.
The checker accepts `hardware-suite-v1`, `hardware-suite-v2-lvgl`,
`hardware-suite-v3-wifi`, `hardware-suite-v4-keyboard`, `hardware-suite-v5-backend`
and `hardware-suite-v6-https` reports. Versions 2–6 require LVGL initialization
and positive handler/flush counts; v3–v6 also require a ready Wi-Fi worker.
V5–v6 additionally require the backend worker and a saved/provisioned network
(or explicitly enabled compiled Wi-Fi defaults);
v6 requires the HTTPS worker and verification configuration. General `report`
mode checks initialization; the separate `https` mode requires actual network
success and certificate rejection. Captures include board profile,
build ID, a random boot session ID, memory sizes and allocation result, display
dimensions/canvas status, touch status, and maximum loop gap. The USB check keeps
one serial descriptor open, withholds reads for 20 seconds, then checks that the
same boot session progressed. It never uploads or deliberately resets the MCU.

The separate [backend recovery check](./host/backend-recovery.sh) has a
240-second deadline and takes about 90 seconds. It requires the normal systemd
user test service, curl, a connected board and a matching flashed backend URL.
It temporarily replaces that service with fault modes, restores normal service
and the original enabled state, and verifies recovery after each fault. See the
[backend guide](../examples/backend/README.md) for setup. Do not run serial
checks concurrently or change the backend state manually during a run.

## Unattended network and stability checks

The HTTPS environment also supports these saved hardware checks:

```sh
bash tests/host/session-self-test.sh
bash tests/host/network-recovery.sh /dev/ttyACM0 es3c28p
bash tests/host/stability.sh /dev/ttyACM0 es3c28p 1800 60
bash tests/host/https-resilience.sh /dev/ttyACM0 es3c28p
```

`network-recovery.sh` has a 240-second deadline. It clears the board clock and
requires a fresh SNTP update before verified TLS, interrupts the actual station
link and requires the normal timed retry to rejoin, checks that explicit
Stop halts retries, and resumes the same selected network using `q`. It then verifies
HTTPS, allocator integrity, the PSRAM patterns, UI events and parser fixtures.
It preserves the selected credentials and any saved override. Serial `a` remains
an explicit diagnostic switch to flashed defaults; it is not used for cleanup.
It returns without changing the connection if no compiled defaults exist.
The software link drop leaves the AP available; a router/AP outage is separate.
The `f` clock-reset hook is serialized in the HTTPS worker and never runs
during another TLS operation. It changes the diagnostic board's UTC clock.

`stability.sh PORT PROFILE [SECONDS=1800] [INTERVAL=60] [MAX_GAP_US=150000]
[HEAP_LOSS_BUDGET=8192]` runs one TLS warmup, then measures for the requested
duration. Each round requires a fresh verified GET and expired-certificate
rejection, allocator integrity and injected UI events. It samples after the
TLS operation completes, comparing idle internal free heap, largest block and
free PSRAM with warmup values. Loss beyond the declared 8,192-byte allowance,
a reset, stopped main/LVGL progress, new touch/Wi-Fi/TLS errors or a loop-gap
threshold violation fails the check. The budget permits bounded allocation
variation; passing does not prove zero leakage or indefinite stability.

The runner retains one serial descriptor and drains output while waiting.
Its outer deadline is the requested duration plus 180 seconds for warmup and
the final round. The default interval makes two public test-site connections
per minute. Minimum interval is 30 seconds. Runs shorter than 1,800 seconds
are explicitly not a full SOAK-01. It saves `samples.csv`, serial captures,
parameters and results per board. Close other monitors/tests; the unattended
scripts use `flock` to reject another cooperating serial owner. Editor tasks
provide the same commands and ask for the board profile independently of the
application build environment.

Human verification is collected in the [final manual checklist](../docs/manual-checks.md).

`https-resilience.sh` has a 180-second deadline. It checks that twelve requests
while busy produce one run with no deferred duplicates. It then verifies an
active TLS stage in a serial snapshot before interrupting the station link,
requires a bounded failed request and automatic Wi-Fi rejoin, and runs a fresh
successful HTTPS/UI/integrity check. Run it separately from the soak: the
deliberate interruption adds an expected HTTPS error and Wi-Fi loss to the
cumulative counters. A queued or already-completed request cannot pass the
in-flight check.

The pressure check defaults to a **150,000 microsecond** maximum loop gap, the
initial ES3C28P threshold. A larger SPI panel can legitimately need more time to
draw. Set a documented threshold for that board before running, for example:

```sh
bash tests/host/run.sh /dev/ttyACM0 my_board usb-backpressure 250000
```

This number is an example, not a validated target for another board. Maximum
gap is cumulative since boot and includes requested redraws and PSRAM retests.
Run the baseline regression after a normal boot before long manual exercises.
Do not reset between the baseline and final pressure captures. Logging is best
effort; a failed/incomplete capture is a failed host check, not proof of failed
hardware. Save it, check access/cable, and rerun for a complete report.

`check-report.sh LOG PROFILE` can recheck a saved report offline. Set
`TEST_RESULTS_DIR` to change the raw capture destination. Copy useful evidence
out of the ignored folder before cleaning local build/test data.
The checker uses the newest diagnostic report, including an incomplete one;
old PASS fields cannot mask a newer failure. Host runs preserve raw logs and
also save `*.report.log` files containing just the newest report.

## Checklist to repeat on every board

Copy [the run template](../docs/results/TEMPLATE.md) into a directory named for
the board profile. Use PASS, FAIL, SKIP, or NOT RUN; explain every SKIP. Keep the
IDs below stable as new diagnostics are added.
When copying the template one directory deeper, adjust its relative guide link
to `../../../tests/README.md`.

| ID | How to run | Pass condition / evidence |
| --- | --- | --- |
| BOOT-01 | Power on; request `r`; optionally do three controlled resets, then rerun `report`. | Expected board/build, reliable boot, no panic/watchdog/brownout. Record each reset actually tried. |
| MEM-01 | `report`, then serial `t` and another `report`. | Configured and physical flash match the profile; expected PSRAM; 64 KiB allocation passes five patterns. No PSRAM declared means allocation SKIP. This does not test all flash/PSRAM locations. |
| MEM-02 | Serial `m`, or `network-recovery.sh` / `stability.sh`. | ESP-IDF allocator integrity check passes for all registered heap regions. This checks allocator structure, not every memory cell. |
| DISP-01 | Send `d`, then `c`. | Correct red/green/blue/white/black, readable unmirrored text, full border and all corner labels, smooth dot and advancing uptime. Serial initialization alone cannot pass this. |
| BL-01 | Press BOOT repeatedly or send `b`. | 50% → 100% → off → 25% → 50%; each press changes once. A fallback to digital on/off does not pass PWM dimming. |
| TOUCH-01 | `report`. | Controller reads valid frames; no new I2C errors. Optional touch absent by profile means SKIP. |
| TOUCH-02 | Send `x`; tap all five targets, drag in grid, release. | Targets reach 5/5, marker follows without swapped/mirrored axes, release removes marker; repeat in each supported orientation separately. |
| UI-01 | `ui` host mode, or serial `v`. | LVGL initializes and draws; injected events increment the counter and update its label, set brightness to 25%, navigate both pages, and reset the count. The check restores the preceding count, brightness and page. This tests event handling, not physical touch. |
| UI-02 | Send `u`; tap **Tap +1**, drag brightness, choose **Status / reset**, **Reset count**, **Back**; repeat with monitor closed. | One increment per tap, slider and BOOT control brightness, reset gives zero, navigation works and remains responsive. If brightness is zero, BOOT restores it. Record actual observations; target response within 100 ms is not established by serial timing alone. |
| UI-03 | In the backend application, leave the connected screen open for at least ten seconds, then tap **Turn ON/OFF**. Also run host `ui`. | Periodic GETs leave the button caption and enabled state stable. A real command shows pending feedback until completion; offline disables it. The on-board widget regression checks these states, while physical flicker still requires observation. |
| WIFI-01 | `wifi-scan` host mode or **Scan** on the Wi-Fi page. | A new asynchronous scan completes and receives at least one AP; compare a received name/signal on the screen. Zero networks means reception is inconclusive. Up to eight distinct SSIDs are displayed. |
| WIFI-02 | On screen select/enter SSID, enter password, **Done**, **Connect**; then run `wifi-link`. | Screen and report show connected and a nonzero IPv4 address, with live RSSI. Touch/BOOT remain responsive. Successful entries are saved in NVS and stay out of logs. Association/IP do not prove internet access. |
| WIFI-03 | Use wrong credentials, then correct them; interrupt the test AP and restore it. | 20-second attempt deadline, retry waits of 5/10/20/30 seconds, clear offline state, continued local controls, and recovery when AP returns. **Stop** stops retries. This requires manual network control and is not passed by policy unit tests alone. |
| WIFI-04 | `network-recovery.sh`, or serial `l` followed by reports. | Real station link drops; normal retry observes a loss and automatically rejoins the available AP; IP and HTTPS return in the same boot session. This does not simulate the AP itself being unavailable. |
| WIFI-05 | `wifi-resume`, `network-recovery.sh`, or `o`, wait, then `q`. | Stop halts new attempts; resuming the selected network restores IP without switching away from a saved override. The focused mode avoids public-service dependencies; the full recovery script additionally requires HTTPS. |
| USB-01 | `usb-backpressure`; also close monitor and try touch/BOOT. | Same session continues, measured gap within declared threshold, physical interaction stays smooth. |
| USB-02 | `serial-echo` with a connected network. | Replay a complete diagnostic report as serial input; no scan, UI check, storage or reconnect command runs. Same boot and connection remain. Native parser tests also reject a captured real log. |
| RGB-01 | `peripherals.sh PORT PROFILE rgb`, then watch the LED using its on-screen button. | RMT transmissions finish with no new errors and LED is commanded off. Separately observe dim red/green/blue/white/off; serial success alone does not establish emitted colors. |
| AUDIO-01 | `peripherals.sh PORT PROFILE speaker`, then listen using the on-screen button. | ES8311 ID/config readback and PCM writes succeed, UI progresses and amplifier returns off. Separately confirm three clean quiet ascending tones. |
| AUDIO-02 | `peripherals.sh PORT PROFILE mic`, then speak/clap using the on-screen microphone test. | Ten seconds / 160,000 frames of changing PCM, bounded buffers, levels published without payload logging, no new audio/touch errors or UI stall. Separately verify level response to sound. |
| APP-WIFI-01 | Build/upload `bringup_es3c28p_defaults` with local defaults and no saved override; observe first boot, then power-cycle separately. | Automatic association and IP without typing credentials. Record first boot and actual power-cycle observations separately. The original diagnostic requires manual entry until a working user network is saved. |
| WIFI-06 | `wifi-storage` host mode, then the saved-network checks in the [manual checklist](../docs/manual-checks.md). | Isolated NVS save/reopen/replace/forget passes without touching the real network. Separately verify successful touchscreen changes survive reset/power cycle; failed credentials retain the previous saved network; Forget restores defaults. |
| BACKEND-01 | Start the [LAN server](../examples/backend/README.md), then host mode `backend`. | New successful GET and valid value/enabled/revision state. Board profile IDs stay the same across application environments. |
| BACKEND-02 | Host mode `backend`; physically tap **Turn ON/OFF** separately. | PUT acknowledges explicit ON/OFF and the original state is restored. Physical touch is separate from serial commands. |
| BACKEND-03 | Run `bash tests/host/backend-recovery.sh PORT PROFILE [MAX_GAP_US]` with the project's normal systemd user backend running; physically exercise controls during an outage separately. | Real network faults: unavailable server, invalid JSON, oversized response and HTTP 503. Confirm retained state, advancing stale age/error count, same boot session, loop progress within threshold, injected UI events and automatic recovery after each fault. Physical touch responsiveness requires observation. |
| HTTPS-01 | Build/upload the [HTTPS example](../examples/https/README.md); run host mode `https`. | New on-board run with plausible UTC clock, DNS resolution, certificate-verified HTTP 200 and complete bounded response. Same boot session, advancing loop and maximum gap below the board threshold. Record actual SNTP startup separately from repeat runs reusing the clock. |
| HTTPS-02 | Same `https` run; tap **Run again** and try local controls separately. | Expired-certificate endpoint rejected with mbedTLS certificate verification error; DNS/TCP/timeout failure cannot pass. UI layout/event check passes; visible results and physical interaction are separate observations. |
| HTTPS-03 | `https-resilience.sh`. | Twelve busy-time requests produce exactly one completed TLS test, with no later duplicate run. |
| HTTPS-04 | `https-resilience.sh`. | Snapshot proves an active TLS stage before actual station interruption; request fails within the host deadline, normal Wi-Fi retry rejoins, then a fresh verified request and UI/integrity check pass. Deliberate error remains in the counter. |
| TIME-01 | `network-recovery.sh`, or serial `f` and reports. | A deliberately unset clock receives a fresh SNTP update (`reset=1 ntp_sync=1`) before positive and negative certificate checks pass. This does not prove a physical power cycle or authenticated time. |
| SOAK-01 | `stability.sh` for at least 1,800 seconds; physical interaction checked separately at the end. | Same session, advancing loop/LVGL handlers, every periodic TLS/UI/integrity round passes, no new monitored errors, retained memory within declared allowance. Record actual duration, sample ranges and physical observations separately. |

The default screen is now Wi-Fi setup; choose **Back** for local LVGL controls.
Serial controls require one command per CR/LF-terminated line (press Enter).
Longer lines are discarded, preventing echoed diagnostic text from executing
embedded command letters. Host scripts use [serial.sh](./host/serial.sh) to frame
each command. Native tests cover CRLF, incomplete lines, overflow and real-log
replay. Serial controls are: `w` Wi-Fi page, `s` scan, `o` stop, `q` resume, `u` LVGL,
`v` injected-event self-check, `r` report, `t` memory, `d` pattern, `c` colors, `b`
brightness, `p` touch page, `x` clear targets. Clearing targets preserves event
and error counters. Only the first touch contact is exercised; IRQ and multitouch
remain separate, unimplemented checks. Internet HTTPS has its own example;
see the [audio tests](../examples/peripherals/README.md) for codec checks. The `es3c28p_backend`
environment adds the [LAN backend example](../examples/backend/README.md); its
serial commands are `e` page, `g` GET, `j` ON, `k` OFF and `h` protocol check.

Wi-Fi details are entered on the device using a full-screen alphabetic keyboard
with at most seven columns, five rows and 18-pixel labels. **ABC/abc** changes
case, **1#** opens numbers/common punctuation, and **More** opens the remaining
ASCII symbols. Arrows move the cursor; backspace deletes a character. Tap
**Show** to reveal the password and **Hide** to mask it again. **Done** saves
the draft; **Cancel** discards it. Passwords are masked again after closing.
On the 240×320 board, keys are approximately 29×41 pixels or larger.

The `ui` self-check also verifies all printable ASCII characters are available,
key insertion/case/page switching/backspace, password reveal/masking without
changing text, and editor bounds. It uses disposable text and preserves a live
user draft. Physically verify typing, spaces and symbols, cursor movement,
Show/Hide, Done/Cancel and usability again on each panel size. These software
checks cannot establish finger accuracy.

The driver uses RAM storage with `WiFi.persistent(false)`, while the worker
explicitly persists successful user entries as one versioned SSID/password blob
in NVS namespace `wifi-settings`. It loads this before flashed defaults on boot.
Invalid saved records fall back to defaults/manual setup with a storage error
counter. Unchanged successful entries and automatic retries do not write flash.
Failed connections never replace the prior working pair. **Stop** halts retries
without erasing it; **Forget** clears it and reconnects flashed defaults (or
returns to manual setup on the original diagnostic). The
[Wi-Fi worker](../shared/connectivity/src/wifi_service.cpp) owns radio calls; UI callbacks only
enqueue commands and read snapshots. The [input/deadline policy](../shared/connectivity/include/network/wifi_policy.h)
has native boundary and timer-rollover tests. The [storage tests](./native/wifi_settings.cpp)
cover malformed records, failed reads/writes/removal, open networks and avoiding
duplicate writes. `bash tests/host/run.sh /dev/ttyACM0 es3c28p wifi-storage`
queues serial `z` on the worker, exercises actual NVS in the disposable
`wifi-selftest` namespace, closes/reopens it, then removes the test record.
It does not reset the board or alter the saved user network. The report includes
only storage readiness, saved/source flags, error/check counts and PASS/FAIL.
At boot a separate private queue restores the saved SSID and masked password
into the setup form; passwords remain absent from public snapshots/reports.
Restoration never replaces an edited or open draft. The UI self-check exercises
restoration/masking and draft preservation using disposable fields.
Connection and failure-recovery
results require actual network observations. The worker starts after the first
LVGL paint; cumulative LVGL handler timing still includes that paint, while
the main-loop timing begins after setup.

Applications automatically connect using stored Wi-Fi without requiring secrets
on the build computer. Use [USB provisioning](../tools/provisioning/README.md)
for first setup. The original compiled-default requirement remains supported
through explicit `bringup_es3c28p_defaults` and ignored
`config/application.local.h`, copied from [the example](../config/application.example.h).
Saved credentials take priority; Forget returns to defaults if present or
offline setup otherwise. Ordinary builds ignore the local header. Compile-only
fixture environments retain dummy credentials and refuse upload.

LVGL 9.6.0 is pinned with its configuration in
[lv_conf.h](../shared/ui/include/lv_conf.h). The [LVGL test and port](../apps/bringup/src/diagnostics/lvgl_test.cpp)
uses the existing touch adapter and display transport. It owns LVGL in the main
loop, uses one `millis()` tick callback, and draws only when selected. Alongside
the earlier canvas, budget a 64 KiB LVGL object pool plus a `width × 48 × 2` byte
internal partial buffer. The default UI adapts with flex layout; new sizes still
need physical testing. Use `u` to return after `p`, `d`, `x` or `c`.

## Add another board

1. Obtain its schematic, controller models, PCB revision, memory sizes, panel
   interface and power polarities. Do not upload the ES3C28P profile to it.
2. Copy [the ES3C28P environment](../boards/es3c28p.ini) to
   `boards/<profile>.ini`, with `[board_<profile>]`. Add an application environment
   inheriting this section. Set the actual MCU, flash
   size/mode, PSRAM type (or remove PSRAM enable), partitions and USB transport.
   The shared toolchain currently targets ESP32 Arduino; the logger uses ESP32-S3
   native HWCDC APIs. Other MCU/serial transports need an adapter before reuse.
3. Add `boards/<profile>/include/boards/<profile>/profile.h` and `tft_setup.h`. Update the header
   selector and forced include in the environment. All library translation
   units must see the same TFT flags. Match backlight pins in both headers.
   Touch raw dimensions, swap and invert flags describe the selected orientation;
   the mapper rejects out-of-range input before mapping to logical pixels.
4. Add `boards/<profile>/src/panel.cpp` implementing `board::configureDisplay`.
   Select only that board's sources with `build_src_filter`. Use controller and
   panel initialization appropriate to that hardware; copying ILI9341 register
   writes to another controller is not safe. Set the correct display rotation.
5. For FT6336, reuse the existing touch adapter with updated pins/ranges. For
   another controller, configure the BoardSupport library's source filter to
   exclude its FT6336 implementation
   and implement [touch_input.h](../shared/board_support/include/board/touch_input.h) in that board's
   selected sources. Set `kTouchEnabled=false` to skip touch when absent. Optional
   reset/IRQ, codec and amplifier pins/addresses use `-1` when absent. The current
   display adapter requires a backlight GPIO. A display outside TFT_eSPI's
   supported interfaces (for example some RGB panels) requires a display adapter;
   changing only dimensions is insufficient.
6. Build and run the checklist. Save results under `docs/results/<profile>/`.
   Report new hardware as unverified until physical tests pass.

The diagnostic layout uses the actual logical width and height. It supports
width ≥240 and height ≥320; targets stay near the four corners and canvas center,
and the canvas grows with the panel. Host geometry tests cover 240×320, 320×480,
480×320, and 800×480. Those checks verify geometry and mapping only; they do not
validate real panels. A 320×240 landscape layout needs another layout or a
supported portrait rotation. RGB565 canvas memory is `2 × (width−8) ×
(height−172)` bytes; budget memory and redraw time on each board. Allocation
failure is explicitly reported and prevents a serial PASS.
