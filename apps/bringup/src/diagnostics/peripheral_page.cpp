#if APP_AV_TEST
#include "peripheral_page.h"
#include "rgb_test.h"
#include "audio_test.h"
#include <cstdio>
#include <cstring>
namespace peripheral_page {
namespace {
lv_obj_t *root, *status, *note, *rgb, *tone, *mic;
char last_status[160] = {}, last_note[64] = {};
void onRgb(lv_event_t *) { rgb_test::start(); }
void onTone(lv_event_t *) { audio_test::requestTone(); }
void onMic(lv_event_t *) { audio_test::requestMic(); }
void onStop(lv_event_t *) { rgb_test::stop(); audio_test::requestStop(); }
lv_obj_t *label(const char *text, int height) {
    auto *obj = lv_label_create(root);
    lv_obj_set_size(obj, lv_pct(100), height);
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(obj, text);
    return obj;
}
lv_obj_t *button(lv_obj_t *parent, const char *text, lv_event_cb_t callback) {
    auto *obj = lv_button_create(parent);
    lv_obj_set_size(obj, lv_pct(100), 36);
    auto *caption = lv_label_create(obj);
    lv_label_set_text(caption, text);
    lv_obj_center(caption);
    lv_obj_add_event_cb(obj, callback, LV_EVENT_CLICKED, nullptr);
    return obj;
}
void disabled(lv_obj_t *obj, bool value) {
    if (value == lv_obj_has_state(obj, LV_STATE_DISABLED)) return;
    if (value) lv_obj_add_state(obj, LV_STATE_DISABLED); else lv_obj_remove_state(obj, LV_STATE_DISABLED);
}
}
lv_obj_t *create(lv_event_cb_t back) {
    root = lv_obj_create(nullptr);
    lv_obj_set_style_pad_all(root, 8, 0);
    lv_obj_set_style_pad_row(root, 4, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_bg_color(root, lv_color_hex(0x101820), 0);
    lv_obj_set_style_text_color(root, lv_color_hex(0xF5F7FA), 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(root, false);
    auto *title = label("RGB LED + Audio", 29);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_24, 0);
    status = label("Starting diagnostics", 54);
    note = label("Tests run only when requested", 32);
    rgb = button(root, "RGB: red / green / blue", onRgb);
    tone = button(root, "Speaker: 3 quiet tones", onTone);
    mic = button(root, "Microphone: 10 s level", onMic);
    auto *navigation = lv_obj_create(root);
    lv_obj_remove_style_all(navigation);
    lv_obj_set_size(navigation, lv_pct(100), 36);
    lv_obj_set_flex_flow(navigation, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(navigation, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_width(button(navigation, "Stop", onStop), lv_pct(48));
    lv_obj_set_width(button(navigation, "Controls", back), lv_pct(48));
    return root;
}
void update() {
    if (!root) return;
    const auto &r = rgb_test::state();
    const auto &a = audio_test::state();
    char text[160];
    snprintf(text, sizeof(text), "LED: %s | runs %lu\nAudio: %s | amp %s\nMic RMS %lu | peak %lu", r.color,
        (unsigned long)r.completed, a.pending ? "running" : "idle", a.amplifier ? "on" : "off",
        (unsigned long)a.rms, (unsigned long)a.peak);
    if (std::strcmp(last_status, text)) { lv_label_set_text(status, text); std::strcpy(last_status, text); }
    if (std::strcmp(last_note, a.note)) { lv_label_set_text(note, a.note); std::strcpy(last_note, a.note); }
    disabled(rgb, !r.ready || r.running);
    disabled(tone, !a.ready || a.pending);
    disabled(mic, !a.ready || a.pending);
}
bool layoutCheck() {
    lv_obj_update_layout(root);
    lv_area_t viewport; lv_obj_get_coords(root, &viewport);
    for (unsigned i = 0; i < lv_obj_get_child_count(root); ++i) {
        lv_area_t area; lv_obj_get_coords(lv_obj_get_child(root, i), &area);
        if (area.x1 < viewport.x1 || area.y1 < viewport.y1 || area.x2 > viewport.x2 || area.y2 > viewport.y2) return false;
    }
    // Layout tests must never play sound, record, or start a light sequence.
    return true;
}
}
#endif
