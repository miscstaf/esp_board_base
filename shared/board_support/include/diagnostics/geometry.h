#pragma once
#include <stdint.h>

namespace diagnostics {
struct Point { int x; int y; };
struct Rect { int x; int y; int width; int height; };

// Keep text and finger targets legible; enlarge the drawing area on big panels.
// Coordinates are logical display pixels after the board's selected rotation.
struct Layout {
    int width;
    int height;
    bool supported() const { return width >= 240 && height >= 320; }
    int centerX() const { return width / 2; }
    Rect canvas() const { return {4, 116, width - 8, height - 172}; }
    Point target(unsigned index) const {
        const auto grid = canvas();
        switch (index) {
            case 0: return {22, 24};
            case 1: return {width - 22, 24};
            case 2: return {centerX(), grid.y + grid.height / 2};
            case 3: return {22, height - 24};
            default: return {width - 22, height - 24};
        }
    }
};

// Reject out-of-range samples, then swap/invert and map to logical pixels.
// Raw ranges are controller-specific and may differ from display dimensions.
inline bool mapTouch(uint16_t raw_x, uint16_t raw_y, int raw_width, int raw_height,
                     int width, int height, bool swap, bool invert_x, bool invert_y,
                     Point &mapped) {
    if (raw_width < 2 || raw_height < 2 || width < 2 || height < 2 ||
        raw_x >= raw_width || raw_y >= raw_height) return false;
    int x = swap ? raw_y : raw_x;
    int y = swap ? raw_x : raw_y;
    const int range_x = swap ? raw_height : raw_width;
    const int range_y = swap ? raw_width : raw_height;
    if (invert_x) x = range_x - 1 - x;
    if (invert_y) y = range_y - 1 - y;
    mapped = {static_cast<int>(int64_t(x) * (width - 1) / (range_x - 1)),
              static_cast<int>(int64_t(y) * (height - 1) / (range_y - 1))};
    return true;
}
}
