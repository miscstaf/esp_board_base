#include "ui/runtime.h"
#include "board/display.h"
#include "board/touch_input.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
namespace ui_runtime {
namespace {
lv_display_t *screen = nullptr;
lv_indev_t *input = nullptr;
uint8_t *buffer = nullptr;
uint32_t bytes = 0;
uint32_t tick() { return millis(); }
void flushDefault(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) {
    board_display::flushPixels(area->x1, area->y1, area->x2-area->x1+1,
                              area->y2-area->y1+1, reinterpret_cast<uint16_t *>(pixels));
    lv_display_flush_ready(display);
}
void readDefault(lv_indev_t *, lv_indev_data_t *data) {
    const auto &touch = touch_input::state();
    data->point.x = touch.x; data->point.y = touch.y;
    data->state = touch.ready && touch.valid && touch.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}
}
bool begin(lv_display_flush_cb_t flush, lv_indev_read_cb_t read) {
    if (screen) return true;
    if (!board_display::ready()) return false;
    bytes = board_display::width() * kBufferRows * sizeof(uint16_t);
    buffer = static_cast<uint8_t *>(heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!buffer) return false;
    lv_init();
    lv_tick_set_cb(tick);
    screen = lv_display_create(board_display::width(), board_display::height());
    if (screen) {
        lv_display_set_color_format(screen, LV_COLOR_FORMAT_RGB565);
        lv_display_set_buffers(screen, buffer, nullptr, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
        lv_display_set_flush_cb(screen, flush ? flush : flushDefault);
        input = lv_indev_create();
    }
    if (!screen || !input) {
        if (screen) lv_display_delete(screen);
        screen = nullptr;
        heap_caps_free(buffer); buffer = nullptr; bytes = 0;
        return false;
    }
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(input, screen);
    lv_indev_set_read_cb(input, read ? read : readDefault);
    lv_timer_set_period(lv_indev_get_read_timer(input), 10);
    return true;
}
lv_display_t *display() { return screen; }
lv_indev_t *pointer() { return input; }
uint32_t bufferBytes() { return bytes; }
}
