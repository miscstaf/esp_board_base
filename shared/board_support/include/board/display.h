#pragma once
#include <stdint.h>
class TFT_eSPI;
namespace board_display {
TFT_eSPI &panel();
bool begin();
bool ready();
int width();
int height();
void flushPixels(int x, int y, int width, int height, uint16_t *pixels);
void setBrightness(uint8_t value);
uint8_t brightness();
void nextBrightness();
// Poll from the UI owner; returns true when BOOT changed brightness.
bool updateButton();
}
