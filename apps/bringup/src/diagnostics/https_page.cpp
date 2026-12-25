#if APP_HTTPS_TEST
#include "https_page.h"
#include "https_test.h"
#include "network/wifi_service.h"
#include <Arduino.h>
#include <cstdio>
#include <cstring>

namespace https_page {
namespace {
lv_obj_t *root, *clock_label, *dns_label, *tls_label, *expired_label, *note_label, *run;
uint32_t last_generation = UINT32_MAX;
bool last_connected = false;
void setText(lv_obj_t *obj, const char *text) {
    if (std::strcmp(lv_label_get_text(obj), text)) lv_label_set_text(obj, text);
}
lv_obj_t *label(const char *text) {
    auto *obj = lv_label_create(root);
    lv_obj_set_width(obj, lv_pct(100));
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(obj, text);
    return obj;
}
lv_obj_t *button(lv_obj_t *parent, const char *text, lv_event_cb_t callback) {
    auto *obj = lv_button_create(parent);
    lv_obj_set_size(obj, lv_pct(100), 38);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    auto *caption = lv_label_create(obj);
    lv_label_set_text(caption, text);
    lv_obj_center(caption);
    lv_obj_add_event_cb(obj, callback, LV_EVENT_CLICKED, nullptr);
    return obj;
}
void onRun(lv_event_t *) { https_test::requestRun(); }
}
lv_obj_t *create(lv_event_cb_t backend, lv_event_cb_t controls) {
    root = lv_obj_create(nullptr);
    lv_obj_set_style_pad_all(root, 8, 0);
    lv_obj_set_style_pad_row(root, 4, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_bg_color(root, lv_color_hex(0x101820), 0);
    lv_obj_set_style_text_color(root, lv_color_hex(0xF5F7FA), 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(root, false);
    auto *title = label("Internet HTTPS");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_24, 0);
    clock_label = label("Clock: waiting");
    dns_label = label("DNS: waiting");
    tls_label = label("Verified HTTPS: waiting");
    expired_label = label("Expired certificate: waiting");
    note_label = label("Waiting for Wi-Fi");
    lv_label_set_long_mode(note_label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_height(note_label, 36);
    run = button(root, "Run again", onRun);
    auto *navigation = lv_obj_create(root);
    lv_obj_remove_style_all(navigation);
    lv_obj_set_size(navigation, lv_pct(100), 38);
    lv_obj_set_flex_flow(navigation, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(navigation, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_width(button(navigation, "Backend", backend), lv_pct(48));
    lv_obj_set_width(button(navigation, "Controls", controls), lv_pct(48));
    return root;
}
void update() {
    if (!root) return;
    const auto &s = https_test::state();
    const bool connected = connectivity::state().connected;
    if (last_generation == s.generation && last_connected == connected) return;
    last_generation = s.generation;
    last_connected = connected;
    setText(clock_label, s.clock_valid ? "Clock: ready (UTC)" : "Clock: waiting");
    setText(dns_label, s.dns ? "Internet DNS: OK" : "Internet DNS: waiting");
    char text[64];
    if (s.verified) snprintf(text, sizeof(text), "HTTPS: 200 | %lu bytes", static_cast<unsigned long>(s.bytes));
    else snprintf(text, sizeof(text), "Verified HTTPS: waiting");
    setText(tls_label, text);
    setText(expired_label, s.rejected ? "Expired certificate: rejected" : "Expired certificate: waiting");
    setText(note_label, connected ? s.note : "Wi-Fi offline; connect via Backend");
    const bool disabled = !connected || s.pending;
    if (disabled != lv_obj_has_state(run, LV_STATE_DISABLED)) {
        if (disabled) lv_obj_add_state(run, LV_STATE_DISABLED);
        else lv_obj_remove_state(run, LV_STATE_DISABLED);
    }
}
bool layoutCheck() {
    lv_obj_update_layout(root);
    lv_area_t screen;
    lv_obj_get_coords(root, &screen);
    bool passed = true;
    for (unsigned i = 0; i < lv_obj_get_child_count(root); ++i) {
        lv_area_t area;
        lv_obj_get_coords(lv_obj_get_child(root, i), &area);
        passed = area.x1 >= screen.x1 && area.y1 >= screen.y1 && area.x2 <= screen.x2 && area.y2 <= screen.y2 && passed;
    }
    // Do not start a network operation from an injected layout check.
    Serial.printf("HTTPS layout check: %s\n", passed ? "PASS" : "FAIL");
    return passed;
}
}
#endif
