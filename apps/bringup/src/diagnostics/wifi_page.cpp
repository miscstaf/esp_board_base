#include "wifi_page.h"
#include "network/wifi_service.h"
#include "network/wifi_policy.h"
#include "network/wifi_settings.h"
#include <Arduino.h>
#include <cstring>
#include "ui/touch_keyboard.h"

namespace wifi_page {
namespace {
lv_obj_t *root = nullptr;
lv_obj_t *status_label = nullptr;
lv_obj_t *notice_label = nullptr;
lv_obj_t *networks = nullptr;
lv_obj_t *ssid = nullptr;
lv_obj_t *password = nullptr;
lv_obj_t *editor = nullptr;
lv_obj_t *editor_buttons = nullptr;
lv_obj_t *visibility_button = nullptr;
lv_obj_t *visibility_label = nullptr;
lv_obj_t *edit_field = nullptr;
lv_obj_t *keyboard = nullptr;
lv_obj_t *edit_target = nullptr;
uint32_t last_revision = UINT32_MAX;
uint32_t last_scan = UINT32_MAX;
uint32_t notice_started = 0;
bool local_notice = false;
bool draft_edited = false;

void restoreForm(const wifi_settings::Credentials &saved) {
    if (draft_edited || edit_target || !wifi_settings::valid(saved)) return;
    lv_textarea_set_text(ssid, saved.ssid);
    lv_textarea_set_password_mode(password, true);
    lv_textarea_set_text(password, saved.password);
}

lv_obj_t *text(lv_obj_t *parent, const char *value) {
    auto *obj = lv_label_create(parent);
    lv_obj_set_width(obj, lv_pct(100));
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(obj, value);
    return obj;
}
void notice(const char *message) {
    lv_label_set_text(notice_label, message);
    local_notice = true;
    notice_started = millis();
}
lv_obj_t *button(lv_obj_t *parent, const char *caption, lv_event_cb_t callback) {
    auto *obj = lv_button_create(parent);
    lv_obj_set_size(obj, lv_pct(48), lv_pct(100));
    lv_obj_set_style_pad_all(obj, 4, 0);
    auto *title = lv_label_create(obj);
    lv_label_set_text(title, caption);
    lv_obj_center(title);
    lv_obj_add_event_cb(obj, callback, LV_EVENT_CLICKED, nullptr);
    return obj;
}
lv_obj_t *row(lv_obj_t *parent, int height = 32) {
    auto *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, lv_pct(100), height);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(obj, false);
    return obj;
}

void closeEditor(bool accept) {
    if (accept && edit_target) {
        lv_textarea_set_text(edit_target, lv_textarea_get_text(edit_field));
        draft_edited = true;
    }
    lv_keyboard_set_textarea(keyboard, nullptr);
    lv_textarea_set_text(edit_field, "");
    lv_textarea_set_password_mode(edit_field, true);
    edit_target = nullptr;
    lv_obj_set_hidden(editor, true);
}
void onDone(lv_event_t *) { closeEditor(true); }
void onCancel(lv_event_t *) { closeEditor(false); }
void onVisibility(lv_event_t *) {
    const bool reveal = lv_textarea_get_password_mode(edit_field);
    lv_textarea_set_password_mode(edit_field, !reveal);
    lv_label_set_text(visibility_label, reveal ? "Hide" : "Show");
}
void onKeyboard(lv_event_t *event) {
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_READY) closeEditor(true);
    if (code == LV_EVENT_CANCEL) closeEditor(false);
}
void openEditor(lv_event_t *event) {
    edit_target = lv_event_get_target_obj(event);
    const bool secret = edit_target == password;
    lv_textarea_set_placeholder_text(edit_field, secret ? "Wi-Fi password" : "Network SSID");
    lv_obj_set_hidden(visibility_button, !secret);
    lv_label_set_text(visibility_label, "Show");
    lv_textarea_set_max_length(edit_field, secret ? 64 : 32);
    lv_textarea_set_password_mode(edit_field, secret);
    lv_textarea_set_text(edit_field, lv_textarea_get_text(edit_target));
    lv_textarea_set_cursor_pos(edit_field, LV_TEXTAREA_CURSOR_LAST);
    lv_keyboard_set_mode(keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_textarea(keyboard, edit_field);
    lv_obj_set_hidden(editor, false);
    lv_obj_add_state(edit_field, LV_STATE_FOCUSED);
}

lv_obj_t *field(lv_obj_t *parent, const char *placeholder, bool secret) {
    auto *obj = lv_textarea_create(parent);
    lv_obj_set_size(obj, lv_pct(100), 32);
    lv_obj_set_style_pad_all(obj, 5, 0);
    lv_textarea_set_one_line(obj, true);
    lv_textarea_set_max_length(obj, secret ? 64 : 32);
    lv_textarea_set_password_mode(obj, secret);
    lv_textarea_set_password_show_time(obj, 0);
    lv_textarea_set_placeholder_text(obj, placeholder);
    lv_obj_add_event_cb(obj, openEditor, LV_EVENT_CLICKED, nullptr);
    return obj;
}

void selectNetwork(lv_event_t *) {
    const unsigned selected = lv_dropdown_get_selected(networks);
    const auto &state = connectivity::state();
    if (selected == 0 || selected > state.network_count) return;
    const auto &network = state.networks[selected - 1];
    draft_edited = true;
    if (std::strcmp(lv_textarea_get_text(ssid), network.ssid) != 0)
        lv_textarea_set_text(password, "");
    lv_textarea_set_text(ssid, network.ssid);
    notice(network.secured ? "Tap password field to enter password" : "Open network; password may be empty");
}
void onScan(lv_event_t *) {
    notice(connectivity::requestScan() ? "Scan requested" : "Busy; try again");
}
void onConnect(lv_event_t *) {
    const char *error = connectivity::requestConnection(lv_textarea_get_text(ssid), lv_textarea_get_text(password));
    notice(error ? error : "Connection requested");
}
void onDisconnect(lv_event_t *) {
    notice(connectivity::requestDisconnect() ? "Disconnect requested" : "Busy; try again");
}
void onForget(lv_event_t *) {
    if (!connectivity::requestForget()) { notice("Busy; try again"); return; }
    draft_edited = true;
    lv_textarea_set_text(ssid, "");
    lv_textarea_set_text(password, "");
    notice("Forgetting saved network");
}

void createEditor() {
    // Child of the Wi-Fi screen: changing to another page hides it too.
    editor = lv_obj_create(root);
    lv_obj_set_floating(editor, true);
    lv_obj_set_size(editor, lv_display_get_horizontal_resolution(nullptr), lv_display_get_vertical_resolution(nullptr));
    lv_obj_set_pos(editor, -8, -8);
    lv_obj_set_style_radius(editor, 0, 0);
    lv_obj_set_style_border_width(editor, 0, 0);
    lv_obj_set_style_pad_all(editor, 4, 0);
    lv_obj_set_style_bg_color(editor, lv_color_hex(0x101820), 0);
    lv_obj_set_scrollable(editor, false);
    edit_field = lv_textarea_create(editor);
    lv_textarea_set_one_line(edit_field, true);
    lv_textarea_set_password_show_time(edit_field, 0);
    lv_obj_set_style_text_font(edit_field, &lv_font_montserrat_18, 0);
    lv_obj_set_style_pad_all(edit_field, 6, 0);
    lv_obj_set_size(edit_field, lv_pct(100), 40);
    lv_obj_set_pos(edit_field, 0, 0);
    editor_buttons = row(editor, 36);
    lv_obj_set_pos(editor_buttons, 0, 44);
    auto *cancel = button(editor_buttons, "Cancel", onCancel);
    visibility_button = button(editor_buttons, "Show", onVisibility);
    visibility_label = lv_obj_get_child(visibility_button, 0);
    auto *done = button(editor_buttons, "Done", onDone);
    for (auto *obj : {cancel, visibility_button, done}) lv_obj_set_width(obj, lv_pct(32));
    keyboard = lv_keyboard_create(editor);
    ui_runtime::configureTouchKeyboard(keyboard);
    lv_obj_set_size(keyboard, lv_pct(100), lv_display_get_vertical_resolution(nullptr) - 92);
    lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_event_cb(keyboard, onKeyboard, LV_EVENT_READY, nullptr);
    lv_obj_add_event_cb(keyboard, onKeyboard, LV_EVENT_CANCEL, nullptr);
    lv_obj_set_hidden(editor, true);
}
}  // namespace

lv_obj_t *create(lv_event_cb_t back) {
    root = lv_obj_create(nullptr);
    lv_obj_set_style_pad_all(root, 8, 0);
    lv_obj_set_style_pad_row(root, 4, 0);
    lv_obj_set_style_bg_color(root, lv_color_hex(0x101820), 0);
    lv_obj_set_style_text_color(root, lv_color_hex(0xF5F7FA), 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(root, false);
    auto *title = text(root, "Wi-Fi test");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_24, 0);
    status_label = text(root, "Starting Wi-Fi\nIP: --\nScan: waiting");
    networks = lv_dropdown_create(root);
    lv_obj_set_size(networks, lv_pct(100), 32);
    lv_dropdown_set_options(networks, "Select network...");
    lv_obj_add_event_cb(networks, selectNetwork, LV_EVENT_VALUE_CHANGED, nullptr);
    ssid = field(root, "SSID (select or tap to type)", false);
    password = field(root, "Password (empty for open Wi-Fi)", true);
    auto *actions = row(root);
    button(actions, "Scan", onScan);
    button(actions, "Connect", onConnect);
    auto *navigation = row(root);
    for (auto *obj : {button(navigation, "Stop", onDisconnect),
                      button(navigation, "Forget", onForget),
                      button(navigation, "Back", back)})
        lv_obj_set_width(obj, lv_pct(32));
    notice_label = text(root, "Connect saves a working network");
    lv_obj_set_height(notice_label, 16);
    lv_label_set_long_mode(notice_label, LV_LABEL_LONG_MODE_DOTS);
    createEditor();
    return root;
}

void update() {
    if (!root) return;
    if (!edit_target) {
        wifi_settings::Credentials saved;
        if (connectivity::takeSavedForm(saved)) restoreForm(saved);
        memset(&saved, 0, sizeof(saved));
    }
    const auto &state = connectivity::state();
    if (local_notice && wifi_policy::elapsed(millis(), notice_started, 4000)) {
        local_notice = false;
        last_revision = UINT32_MAX;
    }
    if (state.revision == last_revision) return;
    last_revision = state.revision;
    if (state.connected) {
        lv_label_set_text_fmt(status_label, "%s\nIP: %s\nRSSI: %ld dBm",
                             state.using_saved ? "Connected (saved)" : "Connected",
                             state.ip, static_cast<long>(state.rssi));
    } else if (state.phase == connectivity::Phase::Retrying) {
        lv_label_set_text_fmt(status_label, "Offline | retry in %lu s\nIP: --\nReason code: %u",
                             static_cast<unsigned long>(state.retry_seconds), state.reason);
    } else {
        lv_label_set_text_fmt(status_label, "%s%s\nIP: --\nScan: %s (%u networks)",
                             connectivity::phaseName(state.phase), state.using_saved ? " (saved)" : "",
                             state.scanning ? "running" : "idle", state.network_count);
    }
    if (!local_notice) lv_label_set_text(notice_label, state.note);
    if (state.scan_runs != last_scan) {
        last_scan = state.scan_runs;
        char options[512] = "Select network...";
        for (unsigned i = 0; i < state.network_count; ++i) {
            char name[33];
            strlcpy(name, state.networks[i].ssid, sizeof(name));
            for (char &c : name) if (c && static_cast<unsigned char>(c) < 32) c = '?';
            char line[60];
            snprintf(line, sizeof(line), "\n%s (%ld)%s", name, static_cast<long>(state.networks[i].rssi), state.networks[i].secured ? " *" : "");
            strlcat(options, line, sizeof(options));
        }
        lv_dropdown_set_options(networks, options);
        lv_dropdown_set_selected(networks, 0);
    }
}

bool layoutCheck() {
    if (!root) return false;
    const bool was_hidden = lv_obj_is_hidden(editor);
    lv_obj_set_hidden(editor, false);
    lv_obj_update_layout(root);
    lv_area_t viewport;
    lv_obj_get_coords(root, &viewport);
    auto inside = [&](lv_obj_t *obj) {
        lv_area_t area;
        lv_obj_get_coords(obj, &area);
        return area.x1 >= viewport.x1 && area.y1 >= viewport.y1 &&
               area.x2 <= viewport.x2 && area.y2 <= viewport.y2;
    };
    bool passed = true;
    for (unsigned i = 0; i < lv_obj_get_child_count(root); ++i)
        passed = inside(lv_obj_get_child(root, i)) && passed;
    passed = inside(edit_field) && inside(editor_buttons) && inside(keyboard) && passed;
    // Five rows, at most seven equal-width keys: minimum target 29 x 40 px.
    passed = lv_obj_get_width(keyboard) >= 228 && lv_obj_get_height(keyboard) >= 220 && passed;
    // Exercise the real key callback and visibility control using a disposable
    // field. An in-progress user draft and its cursor never leave their field.
    auto *saved_field = edit_field;
    auto *saved_binding = lv_keyboard_get_textarea(keyboard);
    const auto saved_mode = lv_keyboard_get_mode(keyboard);
    const bool saved_mask = lv_textarea_get_password_mode(saved_field);
    edit_field = lv_textarea_create(editor);
    lv_obj_set_hidden(edit_field, true);
    lv_textarea_set_text(edit_field, "");
    lv_textarea_set_password_mode(edit_field, true);
    lv_textarea_set_password_show_time(edit_field, 0);
    lv_keyboard_set_textarea(keyboard, edit_field);
    lv_keyboard_set_mode(keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
    auto press = [&](const char *caption) {
        for (uint32_t id = 0; const char *key = lv_keyboard_get_button_text(keyboard, id); ++id) {
            if (std::strcmp(key, caption) != 0) continue;
            lv_buttonmatrix_set_selected_button(keyboard, id);
            lv_obj_send_event(keyboard, LV_EVENT_VALUE_CHANGED, nullptr);
            return true;
        }
        return false;
    };
    for (const char *key : {"a", "ABC", "Z", "1#", "!", "More", "\\", "abc", " ", "b", LV_SYMBOL_BACKSPACE})
        passed = press(key) && passed;
    passed = std::strcmp(lv_textarea_get_text(edit_field), "aZ!\\ ") == 0 && passed;
    onVisibility(nullptr);
    passed = !lv_textarea_get_password_mode(edit_field) &&
             std::strcmp(lv_textarea_get_text(edit_field), "aZ!\\ ") == 0 && passed;
    onVisibility(nullptr);
    passed = lv_textarea_get_password_mode(edit_field) && passed;
    bool printable[95]{};
    for (const auto mode : {LV_KEYBOARD_MODE_TEXT_LOWER, LV_KEYBOARD_MODE_TEXT_UPPER,
                            LV_KEYBOARD_MODE_SPECIAL, LV_KEYBOARD_MODE_USER_1}) {
        lv_keyboard_set_mode(keyboard, mode);
        const auto *map = lv_keyboard_get_map_array(keyboard);
        unsigned columns = 0, rows = 1, buttons = 0;
        for (unsigned i = 0; map[i][0]; ++i) {
            if (std::strcmp(map[i], "\n") == 0) { columns = 0; ++rows; continue; }
            passed = ++columns <= 7 && passed;
            ++buttons;
            const unsigned char ch = map[i][0];
            if (ch >= 32 && ch <= 126 && map[i][1] == '\0') printable[ch - 32] = true;
        }
        passed = rows == 5 && buttons == 33 && passed;
    }
    for (bool present : printable) passed = present && passed;
    // Test saved-form restoration on disposable fields, preserving real secrets
    // and any in-progress user draft. Restoration must keep passwords masked.
    auto *real_ssid = ssid;
    auto *real_password = password;
    auto *real_target = edit_target;
    const bool real_dirty = draft_edited;
    ssid = lv_textarea_create(editor);
    password = lv_textarea_create(editor);
    lv_obj_set_hidden(ssid, true);
    lv_obj_set_hidden(password, true);
    edit_target = nullptr;
    draft_edited = false;
    wifi_settings::Credentials fixture;
    std::strcpy(fixture.ssid, "restored-network");
    std::strcpy(fixture.password, "restored-password");
    restoreForm(fixture);
    passed = std::strcmp(lv_textarea_get_text(ssid), fixture.ssid) == 0 &&
             std::strcmp(lv_textarea_get_text(password), fixture.password) == 0 &&
             lv_textarea_get_password_mode(password) && passed;
    draft_edited = true;
    lv_textarea_set_text(password, "new-user-draft");
    restoreForm(fixture);
    passed = std::strcmp(lv_textarea_get_text(password), "new-user-draft") == 0 && passed;
    lv_obj_delete(ssid);
    lv_obj_delete(password);
    ssid = real_ssid;
    password = real_password;
    edit_target = real_target;
    draft_edited = real_dirty;
    lv_keyboard_set_textarea(keyboard, saved_binding);
    lv_keyboard_set_mode(keyboard, saved_mode);
    lv_obj_delete(edit_field);
    edit_field = saved_field;
    lv_label_set_text(visibility_label, saved_mask ? "Show" : "Hide");
    lv_obj_set_hidden(editor, was_hidden);
    return passed;
}
}
