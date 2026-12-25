#include "lvgl_test.h"
#include "ui/runtime.h"
#include "display_test.h"
#include "wifi_page.h"
#if APP_AV_TEST
#include "peripheral_page.h"
#endif
#if APP_BACKEND_TEST
#include "backend_page.h"
#endif
#if APP_HTTPS_TEST
#include "https_page.h"
#endif
#include "board/touch_input.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <lvgl.h>
#include <cstring>

namespace lvgl_test {
namespace {
// Fewer rendering passes through the large credential keyboard. Still a
// partial internal buffer: 23,040 bytes on the 240-pixel-wide panel.
constexpr unsigned kBufferRows = ui_runtime::kBufferRows;
lv_display_t *display = nullptr;
lv_indev_t *pointer = nullptr;
lv_obj_t *screens[6] = {};
lv_obj_t *counter_label = nullptr;
lv_obj_t *brightness_label = nullptr;
lv_obj_t *slider = nullptr;
lv_obj_t *increment_button = nullptr;
lv_obj_t *status_button = nullptr;
lv_obj_t *back_button = nullptr;
lv_obj_t *reset_button = nullptr;
lv_obj_t *uptime_labels[2] = {};
lv_obj_t *status_label = nullptr;
uint32_t draw_buffer_bytes = 0;
bool initialized = false;
bool ignore_until_release = false;
uint32_t count = 0;
uint32_t page_changes = 0;
uint32_t flushes = 0;
uint32_t max_flush_us = 0;
uint32_t handlers = 0;
uint32_t max_handler_us = 0;
uint32_t self_checks = 0;
bool self_check_passed = false;
bool defer_render_once = false;
uint32_t last_second = UINT32_MAX;
uint8_t last_brightness = 0;
unsigned page = 0;


void flush(lv_display_t *disp, const lv_area_t *area, uint8_t *pixels) {
    const uint32_t started = micros();
    display_test::flushPixels(area->x1, area->y1, area->x2 - area->x1 + 1,
                              area->y2 - area->y1 + 1,
                              reinterpret_cast<uint16_t *>(pixels));
    const uint32_t elapsed = micros() - started;
    if (elapsed > max_flush_us) max_flush_us = elapsed;
    ++flushes;
    // SPI transfer is synchronous; this buffer is safe to reuse now.
    lv_display_flush_ready(disp);
}

void readPointer(lv_indev_t *, lv_indev_data_t *data) {
    const auto &touch = touch_input::state();
    if (!touch.pressed) ignore_until_release = false;
    data->point.x = touch.x;
    data->point.y = touch.y;
    data->state = touch.ready && touch.valid && touch.pressed && !ignore_until_release
                      ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

lv_obj_t *label(lv_obj_t *parent, const char *text, bool large = false) {
    auto *obj = lv_label_create(parent);
    lv_label_set_text(obj, text);
    lv_obj_set_width(obj, lv_pct(100));
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    if (large) lv_obj_set_style_text_font(obj, &lv_font_montserrat_24, 0);
    return obj;
}

lv_obj_t *button(lv_obj_t *parent, const char *text, lv_event_cb_t callback, int height = 38) {
    auto *obj = lv_button_create(parent);
    lv_obj_set_size(obj, lv_pct(100), height);
    lv_obj_set_style_max_width(obj, 500, 0);
    auto *caption = lv_label_create(obj);
    lv_label_set_text(caption, text);
    lv_obj_center(caption);
    lv_obj_add_event_cb(obj, callback, LV_EVENT_CLICKED, nullptr);
    return obj;
}

void updateCounter() {
    lv_label_set_text_fmt(counter_label, "Count: %lu", static_cast<unsigned long>(count));
}

void syncBrightness() {
    last_brightness = display_test::getBrightness();
    const unsigned percent = (last_brightness * 100U + 127U) / 255U;
    lv_slider_set_value(slider, percent, LV_ANIM_OFF);
    lv_label_set_text_fmt(brightness_label, "Brightness: %u%%", percent);
}

void changePage(unsigned next) {
    page = next;
    ++page_changes;
    lv_screen_load(screens[page]);
    last_second = UINT32_MAX;
}

void onIncrement(lv_event_t *) { ++count; updateCounter(); }
void onReset(lv_event_t *) { count = 0; updateCounter(); last_second = UINT32_MAX; }
void onStatus(lv_event_t *) { changePage(1); }
void onBack(lv_event_t *) { changePage(0); }
void onWifi(lv_event_t *) { changePage(2); }
#if APP_AV_TEST
void onPeripherals(lv_event_t *) { changePage(5); }
#endif
#if APP_BACKEND_TEST
void onBackend(lv_event_t *) { changePage(3); }
#endif
#if APP_HTTPS_TEST
void onHttps(lv_event_t *) { changePage(4); }
#endif
void onBrightness(lv_event_t *) {
    const unsigned percent = lv_slider_get_value(slider);
    display_test::setBrightness((percent * 255U + 50U) / 100U);
    syncBrightness();
}

lv_obj_t *makeScreen() {
    auto *screen = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x101820), 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(0xF5F7FA), 0);
    lv_obj_set_style_pad_all(screen, 10, 0);
    lv_obj_set_style_pad_row(screen, 4, 0);
    lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(screen, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                         LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(screen, false);
    return screen;
}

void createScreens() {
    screens[0] = makeScreen();
    label(screens[0], "LVGL controls", true);
    label(screens[0], "Local controls work offline");
    counter_label = label(screens[0], "Count: 0", true);
    increment_button = button(screens[0], "Tap +1", onIncrement, 44);
    brightness_label = label(screens[0], "Brightness");
    slider = lv_slider_create(screens[0]);
    lv_obj_set_size(slider, lv_pct(88), 22);
    lv_obj_set_style_max_width(slider, 450, 0);
    lv_slider_set_range(slider, 0, 100);
    lv_obj_add_event_cb(slider, onBrightness, LV_EVENT_VALUE_CHANGED, nullptr);
    status_button = button(screens[0], "Status / Wi-Fi / reset", onStatus);
    uptime_labels[0] = label(screens[0], "Uptime: 0 s");
    label(screens[0], "BOOT restores a dark screen");

    screens[1] = makeScreen();
    label(screens[1], "Status", true);
    label(screens[1], "Local controls work offline");
    status_label = label(screens[1], "Touch / memory status");
    reset_button = button(screens[1], "Reset count", onReset, 44);
#if APP_AV_TEST
    auto *network_row = lv_obj_create(screens[1]);
    lv_obj_remove_style_all(network_row);
    lv_obj_set_size(network_row, lv_pct(100), 38);
    lv_obj_set_flex_flow(network_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(network_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_width(button(network_row, "Internet", onHttps), lv_pct(48));
    lv_obj_set_width(button(network_row, "RGB/audio", onPeripherals), lv_pct(48));
#elif APP_HTTPS_TEST
    button(screens[1], "Internet HTTPS", onHttps);
#elif APP_BACKEND_TEST
    button(screens[1], "Backend test", onBackend);
#else
    button(screens[1], "Wi-Fi test", onWifi);
#endif
    back_button = button(screens[1], "Back", onBack, 44);
    uptime_labels[1] = label(screens[1], "Uptime: 0 s");
    label(screens[1], "BOOT: cycle brightness");
    syncBrightness();
    screens[2] = wifi_page::create(onBack);
#if APP_BACKEND_TEST
    screens[3] = backend_page::create(onWifi, onBack);
#endif
#if APP_HTTPS_TEST
    screens[4] = https_page::create(onBackend, onBack);
#endif
#if APP_AV_TEST
    screens[5] = peripheral_page::create(onBack);
#endif
}
}  // namespace

bool begin() {
    if (!display_test::ready()) {
        Serial.println("LVGL initialization: FAIL (display unavailable)");
        return false;
    }
    if (!ui_runtime::begin(flush, readPointer)) {
        Serial.println("LVGL initialization: FAIL (shared UI runtime)");
        return false;
    }
    display = ui_runtime::display();
    pointer = ui_runtime::pointer();
    draw_buffer_bytes = ui_runtime::bufferBytes();
    createScreens();
    initialized = true;
    page = 2;
#if APP_BACKEND_TEST
    page = 3;
#endif
#if APP_HTTPS_TEST
    page = 4;
#endif
#if APP_AV_TEST
    page = 5;
#endif
    show();
    Serial.printf("LVGL initialized: %d.%d.%d; partial buffer=%lu bytes (%u rows)\n",
                  lv_version_major(), lv_version_minor(), lv_version_patch(),
                  static_cast<unsigned long>(draw_buffer_bytes), kBufferRows);
    return true;
}

void show() {
    if (!initialized) return;
    display_test::showExternalPage();
    ignore_until_release = touch_input::state().pressed;
    lv_indev_reset(pointer, nullptr);
    lv_screen_load(screens[page]);
    lv_obj_invalidate(screens[page]);
    last_second = UINT32_MAX;
}

void showWifi() {
    if (!initialized) return;
    page = 2;
    show();
}
#if APP_AV_TEST
void showPeripherals() { if (initialized) { page = 5; show(); } }
#endif
#if APP_BACKEND_TEST
void showBackend() { if (initialized) { page = 3; show(); } }
#endif
#if APP_HTTPS_TEST
void showHttps() { if (initialized) { page = 4; show(); } }
#endif

void update() {
    if (!initialized || !display_test::isExternalPage()) return;
    // Keep an injected event/layout check and its full-screen repaint in
    // separate iterations. Both remain measured by the ordinary loop timer.
    if (defer_render_once) { defer_render_once = false; return; }
    if (last_brightness != display_test::getBrightness()) syncBrightness();
    wifi_page::update();
#if APP_AV_TEST
    peripheral_page::update();
#endif
#if APP_BACKEND_TEST
    backend_page::update();
#endif
#if APP_HTTPS_TEST
    https_page::update();
#endif
    const uint32_t second = millis() / 1000U;
    if (second != last_second) {
        last_second = second;
        for (auto *obj : uptime_labels) {
            lv_label_set_text_fmt(obj, "Uptime: %lu s", static_cast<unsigned long>(second));
        }
        lv_label_set_text_fmt(status_label, "Count: %lu\nTouch errors: %lu\nFree heap: %u B",
                               static_cast<unsigned long>(count),
                               static_cast<unsigned long>(touch_input::state().errors),
                               static_cast<unsigned>(ESP.getFreeHeap()));
    }
    const uint32_t started = micros();
    lv_timer_handler();
    const uint32_t elapsed = micros() - started;
    if (elapsed > max_handler_us) max_handler_us = elapsed;
    ++handlers;
}

bool selfCheck() {
    if (!initialized) {
        Serial.println("LVGL self-check: FAIL (not initialized)");
        return false;
    }
    const uint32_t saved_count = count;
    const unsigned saved_page = page;
    const uint8_t saved_brightness = display_test::getBrightness();
    // Inject LVGL events, not fake controller reads. Physical touch is separate.
    lv_obj_send_event(increment_button, LV_EVENT_CLICKED, nullptr);
    bool passed = count == saved_count + 1;
    char expected[32];
    snprintf(expected, sizeof(expected), "Count: %lu", static_cast<unsigned long>(count));
    passed = passed && std::strcmp(lv_label_get_text(counter_label), expected) == 0;
    lv_slider_set_value(slider, 25, LV_ANIM_OFF);
    lv_obj_send_event(slider, LV_EVENT_VALUE_CHANGED, nullptr);
    passed = passed && display_test::getBrightness() == 64;
    lv_obj_send_event(status_button, LV_EVENT_CLICKED, nullptr);
    passed = passed && page == 1 && lv_screen_active() == screens[1];
    lv_obj_send_event(reset_button, LV_EVENT_CLICKED, nullptr);
    passed = passed && count == 0 && std::strcmp(lv_label_get_text(counter_label), "Count: 0") == 0;
    lv_obj_send_event(back_button, LV_EVENT_CLICKED, nullptr);
    passed = passed && page == 0 && lv_screen_active() == screens[0];
    passed = wifi_page::layoutCheck() && passed;
#if APP_BACKEND_TEST
    passed = backend_page::layoutCheck() && passed;
#endif
#if APP_HTTPS_TEST
    passed = https_page::layoutCheck() && passed;
#endif
#if APP_AV_TEST
    passed = peripheral_page::layoutCheck() && passed;
#endif
    count = saved_count;
    updateCounter();
    display_test::setBrightness(saved_brightness);
    syncBrightness();
    changePage(saved_page);
    defer_render_once = true;
    self_check_passed = passed;
    ++self_checks;
    Serial.printf("LVGL self-check: %s (controls, navigation, Wi-Fi layout, keyboard input and password visibility; injected events)\n",
                  passed ? "PASS" : "FAIL");
    return passed;
}

void printReport() {
    Serial.printf("LVGL status: ready=%u active=%u page=%u count=%lu buffer=%lu bytes\n",
                  initialized, initialized && display_test::isExternalPage(), page,
                  static_cast<unsigned long>(count), static_cast<unsigned long>(draw_buffer_bytes));
    Serial.printf("LVGL timing: handlers=%lu max_handler=%lu us flushes=%lu max_flush=%lu us\n",
                  static_cast<unsigned long>(handlers), static_cast<unsigned long>(max_handler_us),
                  static_cast<unsigned long>(flushes), static_cast<unsigned long>(max_flush_us));
    Serial.printf("LVGL checks: runs=%lu result=%s page_changes=%lu\n",
                  static_cast<unsigned long>(self_checks),
                  self_checks == 0 ? "NOT_RUN" : self_check_passed ? "PASS" : "FAIL",
                  static_cast<unsigned long>(page_changes));
}
}  // namespace lvgl_test
