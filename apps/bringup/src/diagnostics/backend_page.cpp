#if APP_BACKEND_TEST
#include "backend_page.h"
#include "backend_test.h"
#include "network/wifi_service.h"
#include <Arduino.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace backend_page {
namespace {
lv_obj_t *root, *link_label, *value_label, *state_label, *note_label, *toggle, *toggle_label, *age_label;
uint32_t last_generation = UINT32_MAX, last_second = UINT32_MAX;
bool last_command_pending = false;
void setText(lv_obj_t *obj, const char *value) {
    if (std::strcmp(lv_label_get_text(obj), value) != 0) lv_label_set_text(obj, value);
}
void setTextf(lv_obj_t *obj, const char *format, ...) {
    char buffer[96];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    setText(obj, buffer);
}
void renderToggle(const backend_test::State &s, bool connected, bool command_pending) {
    setText(toggle_label, command_pending ? "Waiting for confirmation..." :
            s.valid ? (s.enabled ? "Turn OFF" : "Turn ON") : "Waiting for backend");
    const bool disabled = !s.online || !connected || command_pending;
    if (disabled != lv_obj_has_state(toggle, LV_STATE_DISABLED)) {
        if (disabled) lv_obj_add_state(toggle, LV_STATE_DISABLED);
        else lv_obj_remove_state(toggle, LV_STATE_DISABLED);
    }
}
lv_obj_t *label(lv_obj_t *parent, const char *text) {
    auto *obj = lv_label_create(parent);
    lv_obj_set_width(obj, lv_pct(100));
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(obj, text);
    return obj;
}
lv_obj_t *button(const char *title, lv_event_cb_t callback) {
    auto *obj = lv_button_create(root);
    lv_obj_set_size(obj, lv_pct(100), 36);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    auto *caption = lv_label_create(obj);
    lv_label_set_text(caption, title);
    lv_obj_center(caption);
    lv_obj_add_event_cb(obj, callback, LV_EVENT_CLICKED, nullptr);
    return obj;
}
void onToggle(lv_event_t *) { backend_test::requestEnabled(!backend_test::state().enabled); }
void onRefresh(lv_event_t *) { backend_test::requestRefresh(); }
}
lv_obj_t *create(lv_event_cb_t wifi, lv_event_cb_t controls) {
    root = lv_obj_create(nullptr);
    lv_obj_set_style_pad_all(root, 8, 0);
    lv_obj_set_style_pad_row(root, 3, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_bg_color(root, lv_color_hex(0x101820), 0);
    lv_obj_set_style_text_color(root, lv_color_hex(0xF5F7FA), 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(root, false);
    auto *title = label(root, "Backend test");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_24, 0);
    link_label = label(root, "Wi-Fi: waiting");
    value_label = label(root, "Value: --");
    lv_obj_set_style_text_font(value_label, &lv_font_montserrat_24, 0);
    state_label = label(root, "Confirmed: --");
    age_label = label(root, "No response yet");
    note_label = label(root, "Starting backend");
    lv_label_set_long_mode(note_label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_height(note_label, 34);
    toggle = button("Waiting for backend", onToggle);
    toggle_label = lv_obj_get_child(toggle, 0);
    button("Refresh", onRefresh);
    // Keep navigation compact enough for 240x320.
    auto *navigation = lv_obj_create(root);
    lv_obj_remove_style_all(navigation);
    lv_obj_set_size(navigation, lv_pct(100), 32);
    lv_obj_set_flex_flow(navigation, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(navigation, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    for (unsigned i = 0; i < 2; ++i) {
        auto *obj = lv_button_create(navigation);
        lv_obj_set_size(obj, lv_pct(48), 32);
        auto *caption = lv_label_create(obj);
        lv_label_set_text(caption, i == 0 ? "Wi-Fi" : "Controls");
        lv_obj_center(caption);
        lv_obj_add_event_cb(obj, i == 0 ? wifi : controls, LV_EVENT_CLICKED, nullptr);
    }
    return root;
}
void update() {
    if (!root) return;
    const auto &s = backend_test::state();
    const auto &w = connectivity::state();
    const bool command_pending = backend_test::commandPending();
    const uint32_t second = millis() / 1000;
    if (s.generation == last_generation && second == last_second && command_pending == last_command_pending) return;
    last_generation = s.generation;
    last_second = second;
    last_command_pending = command_pending;
    if (w.connected) setTextf(link_label, "Wi-Fi: connected (%ld dBm)", static_cast<long>(w.rssi));
    else setTextf(link_label, "Wi-Fi: %s", connectivity::phaseName(w.phase));
    if (s.valid) {
        setTextf(value_label, "Value: %.1f", static_cast<double>(s.value));
        setTextf(state_label, "Confirmed: %s | rev %lu", s.enabled ? "ON" : "OFF", static_cast<unsigned long>(s.revision));
        setTextf(age_label, "%s | updated %lu s ago", s.online && w.connected ? "Online" : "Stale", static_cast<unsigned long>((millis() - s.last_success_ms) / 1000));
    } else setText(age_label, "No response yet");
    setText(note_label, s.note);
    renderToggle(s, w.connected, command_pending);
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
    // Regression: a GET may be in flight while an already-online command
    // button stays enabled with the same caption. Only a PUT changes it.
    backend_test::State sample;
    sample.valid = sample.online = true;
    bool button_passed = true;
    for (bool fetching : {false, true, false, true, false}) {
        sample.pending = fetching;
        renderToggle(sample, true, false);
        button_passed = std::strcmp(lv_label_get_text(toggle_label), "Turn ON") == 0 &&
                        !lv_obj_has_state(toggle, LV_STATE_DISABLED) && button_passed;
    }
    renderToggle(sample, true, true);
    button_passed = lv_obj_has_state(toggle, LV_STATE_DISABLED) &&
                    std::strcmp(lv_label_get_text(toggle_label), "Waiting for confirmation...") == 0 && button_passed;
    sample.enabled = true;
    renderToggle(sample, true, false);
    button_passed = !lv_obj_has_state(toggle, LV_STATE_DISABLED) &&
                    std::strcmp(lv_label_get_text(toggle_label), "Turn OFF") == 0 && button_passed;
    renderToggle(sample, false, false);
    button_passed = lv_obj_has_state(toggle, LV_STATE_DISABLED) && button_passed;
    renderToggle(backend_test::state(), connectivity::state().connected, backend_test::commandPending());
    Serial.printf("Backend button check: %s (stable during GET; command and offline states)\n", button_passed ? "PASS" : "FAIL");
    passed = passed && button_passed;
    return passed;
}
}
#endif
