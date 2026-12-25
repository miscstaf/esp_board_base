# ES3C28P hardware

> **4.0-inch ESP32-S3:** Read the [board porting guide](./bringup-4inch.md) first. The ES3C28P upload examples target only the 2.8-inch board.

The [manufacturer board page](https://www.lcdwiki.com/2.8inch_ESP32-S3_Display) identifies the touchscreen variant as ES3C28P and confirms the ESP32-S3, 16 MB flash, 8 MB OPI PSRAM, 240 × 320 ILI9341V display, FT6336G touch, and 2.4 GHz Wi-Fi. Match the actual PCB revision before using these assignments.

Use the [official Arduino demo manual, pin table on pages 3–5](https://www.lcdwiki.com/res/ES3C28P/2.8inch_ES3C28P_ES3N28P_arduino_Demo_Instructions.pdf) for the following implementation details:

| Function | Assignment | Bring up note |
| --- | --- | --- |
| LCD SPI | MOSI 11, MISO 13, SCK 12, CS 10, DC 46 | Keep all settings in one board adapter. |
| LCD reset | Shared with ESP32 reset | No separate software reset GPIO; display drivers normally use `-1`. |
| Backlight | GPIO 45, active high | Test on/off before PWM dimming. |
| Touch I2C | SDA 16, SCL 15 | Shared with the audio codec and expansion connector. |
| Touch control | Reset 18, interrupt 17 | Reset is active low. Polling is sufficient initially. |
| RGB LED | GPIO 42 | Addressable LED, requiring a suitable protocol driver. |
| Battery sense | GPIO 9 | Convert the divided ADC voltage, not the raw reading. |
| MicroSD | CLK 38, CMD 40, D0 39, D1 41, D2 48, D3 47 | Use `SD_MMC` with explicit pins for the first test. |
| Audio | Enable 1, MCLK 4, BCLK 5, LRCK 7, data 6 and 8 | Enable is active low; see [audio wiring](../examples/peripherals/README.md). |
| USB | D− 19, D+ 20 | Preserve these pins for native USB. |
| BOOT button | GPIO 0 | Also selects ROM download mode. |

The [schematic dated 2025-06-11](https://www.lcdwiki.com/res/ES3C28P/2.8inch_ESP32-S3_Display_Schematic.pdf) identifies an ES8311 codec, TP4054 charger, and two 200 kΩ battery divider resistors. A matching divider implies `battery_mV ≈ 2 × calibrated_ADC_mV`; confirm the assembled board and compare with a multimeter before relying on this value. The schematic lists touch at I2C address `0x38` and the codec at `0x18`.
