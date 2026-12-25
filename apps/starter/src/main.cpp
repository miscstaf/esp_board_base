#include <Arduino.h>
#include "board/display.h"
#include "board/touch_input.h"
#include "network/wifi_service.h"
#include "ui/runtime.h"

namespace {
lv_obj_t *status = nullptr;
lv_obj_t *counter = nullptr;
unsigned count = 0;
void increment(lv_event_t *) { lv_label_set_text_fmt(counter, "Count: %u", ++count); }
}
void setup() {
    Serial.setTxBufferSize(4096);
    Serial.setTxTimeoutMs(0);
    Serial.begin(115200);
    touch_input::begin();
    if (!board_display::begin() || !ui_runtime::begin()) {
        Serial.println("Starter initialization failed");
        return;
    }
    auto *screen = lv_screen_active();
    lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(screen, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    auto *title = lv_label_create(screen);
    lv_label_set_text(title, "Application starter");
    counter = lv_label_create(screen);
    lv_label_set_text(counter, "Count: 0");
    auto *button = lv_button_create(screen);
    lv_obj_set_size(button, 180, 56);
    lv_obj_add_event_cb(button, increment, LV_EVENT_CLICKED, nullptr);
    auto *caption = lv_label_create(button);
    lv_label_set_text(caption, "Tap +1"); lv_obj_center(caption);
    status = lv_label_create(screen);
    lv_obj_set_width(status, lv_pct(95));
    lv_obj_set_style_text_align(status, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(status, "Starting Wi-Fi");
    lv_timer_handler();
    connectivity::begin();
    Serial.println("Starter ready; provision Wi-Fi once using provision_es3c28p");
}
void loop() {
    touch_input::update();
    board_display::updateButton();
    connectivity::update();
    static uint32_t previous = UINT32_MAX;
    const auto &wifi = connectivity::state();
    if (status && previous != wifi.revision) {
        previous = wifi.revision;
        lv_label_set_text_fmt(status, "Wi-Fi: %s\n%s", connectivity::phaseName(wifi.phase), wifi.ip);
    }
    if (status) lv_timer_handler();
    delay(10);
}
