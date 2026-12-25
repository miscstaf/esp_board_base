# esp_board_base · ESP32-S3 touchscreen starter kit

Build an LVGL app with Arduino and PlatformIO. Start with a touchscreen
counter, test the hardware, or provision Wi-Fi over USB.

**Using a 4.0-inch board?** Start with the [4.0-inch bring-up guide](docs/bringup-4inch.md)
before uploading **any** firmware, including provisioning. If the PCB says
**LCDWIKI ES3C40P**, the likely changes are a 320 × 480 ST7796S display,
FT6336U touch setup and a new board profile. Other 4.0-inch boards may use
different buses and pins. No 4.0-inch environment is included yet.

The environments and upload commands below target **LCDWIKI ES3C28P**
(2.8-inch, 240 × 320) only. All three applications share its partition map.

| Choose a firmware | PlatformIO environment | What you'll see |
| --- | --- | --- |
| [Starter](apps/starter/) | `starter_es3c28p` | Tap **+1** to count, press BOOT to cycle brightness, and watch Wi-Fi status. Works offline. |
| [Bring-up](apps/bringup/) | `bringup_es3c28p` (default) | RGB and audio controls, display and touch tests, Wi-Fi setup, LAN and HTTPS diagnostics. |
| [Provision](apps/provision/) | `provision_es3c28p` | A dark screen is normal. This USB-only firmware writes credentials without enabling the radio. |

## Run the counter on ES3C28P

Check the [board and pinout](docs/hardware.md) first: ESP32-S3, 16 MiB flash,
8 MiB OPI PSRAM, ILI9341V and FT6336G. Use a USB data cable. Upload replaces
the installed firmware, so back up the factory demo first if you need it.

From the repository root on Linux, with Python 3 and venv support:

```sh
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements-tools.txt
export PLATFORMIO_CORE_DIR="$PWD/.pio-core"
.venv/bin/pio run -e starter_es3c28p
.venv/bin/pio device list
.venv/bin/pio run -e starter_es3c28p -t upload --upload-port /dev/ttyACM0
```

Replace the port with yours. Close any serial monitor before uploading. If the
board won't enter download mode, hold BOOT, press and release RESET, then
release BOOT and check the port again.

## Make your own app

```sh
cp -R apps/starter apps/myapp
sed -i 's/starter_es3c28p/myapp_es3c28p/g; s|apps/starter/src/|apps/myapp/src/|g' apps/myapp/platformio.ini
.venv/bin/pio run -e myapp_es3c28p
```

In your copy of [main.cpp](apps/starter/src/main.cpp), change the title and
the `increment` callback. Keep LVGL updates in the UI task and move blocking
work to a worker. The [root configuration](platformio.ini) discovers app
environments automatically. Keep the source filter so only your entry point
builds. See [shared APIs](shared/) and [adding apps and boards](docs/architecture.md).

## Connect without compiling credentials

Use the [USB provisioning tool](tools/provisioning/) with a C++17 compiler:

```sh
.venv/bin/pio run -e provision_es3c28p -t upload --upload-port /dev/ttyACM0
bash tools/provisioning/provision.sh /dev/ttyACM0 wifi
.venv/bin/pio run -e starter_es3c28p -t upload --upload-port /dev/ttyACM0
```

Enter credentials at the hidden prompts. Ordinary uploads preserve NVS; a
full erase does not. USB provisioning and default NVS storage are **not
encrypted**. Only flash firmware you trust. Never commit secrets, device
reports or firmware with embedded credentials.

## Check the hardware

Upload `bringup_es3c28p` instead of starter. At 115200 baud send one command
per line: `r` report, `d` display pattern, `p` touch targets, `w` Wi-Fi setup,
`e` LAN, `i` HTTPS, `4` RGB/audio. Close the monitor before using host scripts.

- [LAN demo](examples/backend/): run the included HTTP server and set
  `kBackendUrl` to its address. An empty URL disables LAN polling.
- [Internet diagnostics](examples/https/): uses public time servers and
  Let's Encrypt test endpoints when connected.
- [RGB, speaker and microphone](examples/peripherals/): wiring and physical checks.
- [Build and host checks](docs/architecture.md#validation) need no board.
  Use the [test guide](tests/) and [manual checklist](docs/manual-checks.md)
  to verify a physical unit.
