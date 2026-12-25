# Bring up a 4.0-inch ESP32-S3 touchscreen

**Porting guide, not a tested board profile.** The default build is for the
2.8-inch ES3C28P. Do not upload it to identify an unknown board. Even the
USB provisioning app drives the backlight and amplifier pins.

## 1. Identify the board before changing code

Read the model and revision from the PCB, not just the screen diagonal.
Match them to the vendor schematic and a known-working demo. Record the LCD
controller and bus, native dimensions, touch IC, reset and power sequencing,
flash/PSRAM, USB path and any GPIO expander. Keep the factory image if needed.

If the board is **LCDWIKI ES3C40P**, compare the
[manufacturer specification and pin table](https://www.lcdwiki.com/4.0inch_ESP32-S3_Display),
[schematic](https://www.lcdwiki.com/res/ES3C40P/4.0inch_ESP32-S3_Display_Schematic.pdf)
and [Arduino demo manual](https://www.lcdwiki.com/res/ES3C40P/4.0inch_ES3C40P_arduino_Demo_Instructions.pdf)
against your revision. The following are vendor specifications, not measurements:

| Item | ES3C28P reference | ES3C40P candidate |
| --- | --- | --- |
| Portrait display | 240 × 320 ILI9341V | 320 × 480 ST7796S, four-wire SPI |
| Touch | FT6336G | FT6336U, I²C; verify address and raw limits |
| LCD pins | [Reference wiring](hardware.md) | MOSI 11, MISO 13, SCK 12, CS 10, DC 46, shared reset, backlight 45 active high |
| Touch pins | SDA 16, SCL 15, reset 18, IRQ 17 | Same listed pins; check reset polarity and timing |
| Memory | 16 MiB flash, 8 MiB OPI PSRAM | Same listed capacities; verify actual module and modes |

**Different model?** Discard the candidate pin table. For RGB parallel or
another unsupported bus, changing TFT dimensions cannot work. Plan a display
adapter for the vendor bus, timing, power and framebuffer requirements.
[Display API](../shared/board_support/include/board/display.h) and
[raw diagnostics](../apps/bringup/src/diagnostics/display_test.cpp) expose
TFT_eSPI and sprites directly; port those paths as well as LVGL. For an
expander-controlled backlight, replace direct GPIO writes in
[display startup](../shared/board_support/src/display.cpp),
[bring-up](../apps/bringup/src/main.cpp) and [provision](../apps/provision/src/main.cpp).
A negative backlight pin alone is not supported.

## 2. Add a profile without breaking the reference build

The names below are proposed for a confirmed ES3C40P, not existing targets.

1. Copy [es3c28p.ini](../boards/es3c28p.ini) and its [board directory](../boards/es3c28p/)
   to `boards/es3c40p.ini` and `boards/es3c40p/`. Rename the nested include
   directory too. Set `[board_es3c40p]`, the profile header macro, include
   path, forced TFT header and partition path. Verify flash size, PSRAM mode
   and USB CDC settings. Use one matching partition layout across apps;
   preserve NVS offsets and size if retaining settings. Avoid full erases.
2. In [profile.h](../boards/es3c28p/include/boards/es3c28p/profile.h)'s copy,
   set `kId` to `es3c40p`, update the name, memory expectations, pin map and
   polarities. Start with touch and audio disabled, RGB and codec probe set
   to -1. Hold a fitted amplifier disabled using its verified pin and logic.
3. Add a minimal `[env:bringup_es3c40p]` following the **basic**
   [es3c28p environment](../apps/bringup/platformio.ini), not the full AV chain.
   Extend `board_es3c40p`, inherit its build flags, add `-Iapps/bringup/src`,
   and filter with `-<*>`, `+<apps/bringup/src/>`, `+<boards/es3c40p/src/>`.
   The [root project](../platformio.ini) discovers app INI files automatically.
   Check the verbose build for old forced includes or mixed board sources.
4. Later add matching [starter](../apps/starter/platformio.ini) and
   [provision](../apps/provision/platformio.ini) environments. Update the
   [isolation checker](../tests/host/application-isolation.sh) for their names
   and verify the selected board objects as well as the app entry point.

## 3. Bring up pixels first, then touch

- **Display:** In the new [TFT setup](../boards/es3c28p/include/boards/es3c28p/tft_setup.h)
  replace `ILI9341_DRIVER` with `ST7796_DRIVER` for the ST7796S. Use native
  portrait width 320 and height 480; select rotation separately. Verify SPI
  clock, inversion, RGB/BGR order and RGB565 transfer with the vendor demo.
  Replace the [panel hook](../boards/es3c28p/src/panel.cpp) in the new board:
  it runs **after** TFT_eSPI initialization and rotation. Start with an empty
  hook if the library handles initialization. Compare with the
  [vendor sequence](https://www.lcdwiki.com/res/ES3C40P/ST7796_Init.txt)
  before adding overrides. Never replay the old ILI9341 register table.
- **Touch:** Compare the [FT6336 reader](../shared/board_support/src/touch_input.cpp)
  with the [FT6336U datasheet](https://www.lcdwiki.com/res/ES3C40P/DFT6336UDataSheetV1.1.pdf).
  Verify the I²C address, reset, status register and point format before
  enabling touch. An ACK alone is insufficient. Supply a different adapter
  for an incompatible IC. Set raw width/height to the controller's coordinate
  counts (0…319 means 320), not automatically the rotated screen size.
  [Mapping](../shared/board_support/include/diagnostics/geometry.h) rejects
  out-of-range values, swaps axes, then inverts and scales. Check all four
  corners, center, drag and release before deciding which flags to change.
- **Memory and layout:** A 320 × 480 frame has twice the pixels of 240 × 320.
  The [LVGL buffer](../shared/ui/src/runtime.cpp) uses width × 48 × 2 bytes
  of internal RAM: 30,720 bytes portrait or 46,080 landscape. Budget the
  diagnostic sprite separately. Check largest free internal block, flush
  latency and loop gaps with Wi-Fi active. For asynchronous DMA, signal flush
  completion only after transfer in both the runtime and
  [diagnostic callback](../apps/bringup/src/diagnostics/lvgl_test.cpp).
  Inspect fixed-size fonts, navigation, dialogs and the [keyboard](../shared/ui/src/touch_keyboard.cpp)
  for clipping and usable touch targets. Geometry tests do not render widgets.

## 4. Verify in stages

Run [reference checks](architecture.md#validation) first. Once the new environment
exists, build explicitly; a bare PlatformIO run still selects ES3C28P.

```sh
bash tests/native/run.sh
.venv/bin/pio run -e bringup_es3c40p
# Only after checking the profile, USB port, backup and wiring:
.venv/bin/pio run -e bringup_es3c40p -t upload --upload-port /dev/ttyACM0
bash tests/host/run.sh /dev/ttyACM0 es3c40p report
```

1. Check board ID, flash, PSRAM and logical dimensions in the report. At
   115200 baud send one command per line: `c` colors, `d` border and corners,
   `b` brightness. Verify orientation, full extent and colors by eye.
2. Enable verified touch, rebuild and reflash. Use `p` for targets, `u` for
   controls and `w` for keyboard entry. Check physical taps and holds. The
   [native tests](../tests/native/geometry.cpp) cover 320 × 480 and 480 × 320
   layouts, not the physical controller. Add measured raw-range cases.
3. Check starter, Wi-Fi recovery and then optional peripherals individually.
   Test [provisioning retention](../apps/provision/tests/README.md) with
   disposable values. Record each result by PCB revision and firmware in a
   private [test report](results/TEMPLATE.md). A build, SKIP or passing host
   fixture is not a hardware pass.
