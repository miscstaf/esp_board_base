# RGB LED and sound diagnostics

Select environment `es3c28p_av`. It extends the existing HTTPS/backend example,
uses provisioned/saved Wi-Fi and opens **RGB LED + Audio**. Compiled defaults
are now an explicit opt-in via `bringup_es3c28p_defaults`; see
[provisioning](../../tools/provisioning/README.md).
Tests run only on request, and the amplifier starts disabled. The original
diagnostic and application environments remain independently selectable.

```sh
.venv/bin/pio run -e es3c28p_av -t upload --upload-port /dev/ttyACM0
bash tests/host/peripherals.sh /dev/ttyACM0 es3c28p all
```

The host runner also accepts `rgb`, `speaker`, or `mic`, and has a 90-second
deadline. Use environment
`es3c28p_av` for build/upload/monitor and board profile `es3c28p` for host tests.
The fixture environment `es3c28p_av_buildcheck` uses dummy defaults and refuses
uploads. Do not copy real credentials into source or logs.

## Board wiring

Verified against the [manufacturer schematic](https://www.lcdwiki.com/res/ES3C28P/2.8inch_ESP32-S3_Display_Schematic.pdf)
and [Arduino pin table, pages 4–5](https://www.lcdwiki.com/res/ES3C28P/2.8inch_ES3C28P_ES3N28P_arduino_Demo_Instructions.pdf).

| Device / signal | ES3C28P assignment |
| --- | --- |
| RGB | One WS2812B, GRB order, GPIO 42 |
| Codec | ES8311, I²C `0x18`, shared SDA 16 / SCL 15 |
| Amplifier | GPIO 1, active LOW |
| MCLK / BCLK / WS | GPIO 4 / 5 / 7 |
| ESP32 audio output | GPIO 8 → codec DSDIN |
| ESP32 audio input | GPIO 6 ← codec ASDOUT |

The schematic net names DO/DI describe the codec's data direction; keep the
ESP32 directions above. Profile values live in
[profile.h](../../boards/es3c28p/include/boards/es3c28p/profile.h). Other boards must explicitly
declare their RGB/audio capabilities and provide a matching codec adapter;
changing GPIOs does not make an unrelated codec an ES8311.

## Driver checks and human verification

- **RGB** sends dim red → green → blue → white → off, 800 ms per step, brightness
  12/255 per channel. RMT sends the WS2812 stream and a 300 µs low latch. The
  automated result checks successful transmissions and returning off. It cannot
  measure light or establish color order; watch the LED separately.
- **Speaker** sends three ascending 440/660/880 Hz tones, 250 ms each, with
  10 ms fades and quiet gaps. PCM peak is limited to 2048/32767 and the codec
  DAC is attenuated by 7.5 dB (`0x32=0xB0`, where `0xBF` is unity gain). The amplifier is enabled only for the short test, then
  disabled and the DAC muted, including on failure/Stop. A supplied speaker
  must be connected. Successful PCM transfer does not prove audible output;
  listen for three clean, quiet tones.
- **Microphone** samples for ten seconds with the amplifier disabled. Speak
  or clap while watching RMS and peak. The DC-rejected RMS and peak values
  are raw PCM units, not calibrated sound-pressure levels. The automated test
  requires 160,000 frames, nonconstant samples, no new audio/touch errors and
  continued UI progress. Physical response to sound remains a human check.
  PCM is processed in a small buffer and discarded; no audio file or PCM payload
  is written to storage or serial.

Gain settings follow the [ES8311 register definitions](https://www.lcdwiki.com/res/PublicFile/ES8311_DS.pdf),
including `0x16=0x24` for standard-clock synchronization and 24 dB ADC gain.
The ADC also uses 30 dB analogue PGA gain and `0x17=0xC8` digital volume.
Watch the clipping counter when testing loud sounds.

**Stop** cancels the current test. **Controls → Status → RGB/audio** returns to
this page. Serial commands require Enter: `1` RGB, `2` speaker, `3` microphone,
`4` peripheral page, `5` Stop. Public reports show counters, codec ID/readback,
transfer sizes, microphone levels and amplifier state.

The audio worker uses modern IDF I2S at 16 kHz, 16-bit stereo slots and
4.096 MHz MCLK. Each run allocates and releases its I2S channels; individual
transfers have 25 ms timeouts. Both codec and touch transactions hold a shared
mutex through reading Wire's RX buffer, with bounded acquisition/transfer
timeouts. LVGL stays in the main loop. Microphone metrics publish four times
per second and unchanged text is not redrawn.

The fixed codec configuration adapts the Apache-2.0
[Espressif ES8311 driver](https://github.com/espressif/esp-bsp/blob/master/components/es8311/es8311.c),
using its 4.096 MHz / 16 kHz clock coefficient and register sequence. The adapter
checks the `0x8311` chip identity and reads back its configuration. Reference
retrieved December 1, 2026; source SHA-256
`066b70987fcc4e44e140702263bd6b88557f3505e10cfa4d7f0163e32a638072`.
See [license](../../LICENSES/Apache-2.0.txt). This uses the project's pinned
Arduino/IDF drivers and adds no downloaded runtime library dependency.

Run the [native signal tests](../../tests/native/audio_signal.cpp) via
`bash tests/native/run.sh`. They check tone amplitude/fades/frequency, DC
rejection and full-scale arithmetic. Keep physical observations per unit in
[results](../../docs/results/) and finish the [manual checklist](../../docs/manual-checks.md).
