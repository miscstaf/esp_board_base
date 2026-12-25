#pragma once

#ifndef BOARD_PROFILE_HEADER
#error "Select a board profile in its PlatformIO environment"
#endif
#include BOARD_PROFILE_HEADER

class TFT_eSPI;
namespace board {
// Implement this in boards/<profile>/src/panel.cpp. Run after TFT_eSPI::init().
void configureDisplay(TFT_eSPI &lcd);
}
