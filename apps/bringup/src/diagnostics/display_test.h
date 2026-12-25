#pragma once
#include <stdint.h>

namespace display_test {

void begin();
void update();
bool handleCommand(char command);
void printReport();

// Shared display transport: only the selected page may draw to the panel.
int width();
int height();
bool ready();
void showExternalPage();
bool isExternalPage();
void flushPixels(int x, int y, int width, int height, uint16_t *pixels);
void setBrightness(uint8_t value);
uint8_t getBrightness();

}  // namespace display_test
