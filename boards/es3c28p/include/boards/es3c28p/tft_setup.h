#pragma once
// Passed to every translation unit, including TFT_eSPI's own compilation.
#define USER_SETUP_LOADED 1
#define ILI9341_DRIVER 1
#define TFT_WIDTH 240
#define TFT_HEIGHT 320
#define TFT_MISO 13
#define TFT_MOSI 11
#define TFT_SCLK 12
#define TFT_CS 10
#define TFT_DC 46
#define TFT_RST -1
#define TFT_BL 45
#define TFT_BACKLIGHT_ON 1
#define TFT_INVERSION_ON 1
#define USE_HSPI_PORT 1
#define SPI_FREQUENCY 27000000
#define SPI_READ_FREQUENCY 16000000
#define LOAD_GLCD 1
#define LOAD_FONT2 1
