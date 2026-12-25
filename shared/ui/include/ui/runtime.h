#pragma once
#include <lvgl.h>
#include <stdint.h>
namespace ui_runtime {
constexpr unsigned kBufferRows = 48;
// Call once, from the same task that will own all later LVGL calls.
bool begin(lv_display_flush_cb_t flush = nullptr, lv_indev_read_cb_t read = nullptr);
lv_display_t *display();
lv_indev_t *pointer();
uint32_t bufferBytes();
}
