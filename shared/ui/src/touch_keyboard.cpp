#include "ui/touch_keyboard.h"

#include <array>
#include <cstring>

namespace ui_runtime {
namespace {
// Seven columns leave finger-sized targets on the 240-pixel panel. Five
// rows and all printable ASCII characters are retained across four pages.
const char *const lower_keys[] = {
    "a", "b", "c", "d", "e", "f", "g", "\n",
    "h", "i", "j", "k", "l", "m", "n", "\n",
    "o", "p", "q", "r", "s", "t", "u", "\n",
    "v", "w", "x", "y", "z", LV_SYMBOL_BACKSPACE, " ", "\n",
    "ABC", "1#", LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, ""};
const char *const upper_keys[] = {
    "A", "B", "C", "D", "E", "F", "G", "\n",
    "H", "I", "J", "K", "L", "M", "N", "\n",
    "O", "P", "Q", "R", "S", "T", "U", "\n",
    "V", "W", "X", "Y", "Z", LV_SYMBOL_BACKSPACE, " ", "\n",
    "abc", "1#", LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, ""};
const char *const number_keys[] = {
    "1", "2", "3", "4", "5", "6", "7", "\n",
    "8", "9", "0", "!", "@", "#", "$", "\n",
    "%", "^", "&", "*", "(", ")", "-", "\n",
    "_", "=", "+", ".", ",", "/", LV_SYMBOL_BACKSPACE, "\n",
    "abc", "More", LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, ""};
const char *const symbol_keys[] = {
    "[", "]", "{", "}", "\\", "|", "~", "\n",
    "`", "'", "\"", ":", ";", "<", ">", "\n",
    "?", "!", "@", "#", "$", "%", "&", "\n",
    "0", "1", "2", "3", "4", "5", LV_SYMBOL_BACKSPACE, "\n",
    "abc", "1#", LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, ""};
const auto key_controls = [] {
    std::array<lv_buttonmatrix_ctrl_t, 33> controls{};
    for (auto &control : controls)
        control = static_cast<lv_buttonmatrix_ctrl_t>(LV_KEYBOARD_CTRL_BUTTON_FLAGS | 1);
    return controls;
}();

// Replace LVGL's default handler so the extra symbol page is a command,
// never text accidentally appended to the password.
void onKeyValue(lv_event_t *event) {
    auto *keyboard = lv_event_get_target_obj(event);
    const char *key = lv_keyboard_get_button_text(keyboard, lv_keyboard_get_selected_button(keyboard));
    if (key && std::strcmp(key, "More") == 0)
        lv_keyboard_set_mode(keyboard, LV_KEYBOARD_MODE_USER_1);
    else
        lv_keyboard_def_event_cb(event);
}
}  // namespace

void configureTouchKeyboard(lv_obj_t *keyboard) {
    lv_keyboard_set_map(keyboard, LV_KEYBOARD_MODE_TEXT_LOWER, lower_keys, key_controls.data());
    lv_keyboard_set_map(keyboard, LV_KEYBOARD_MODE_TEXT_UPPER, upper_keys, key_controls.data());
    lv_keyboard_set_map(keyboard, LV_KEYBOARD_MODE_SPECIAL, number_keys, key_controls.data());
    lv_keyboard_set_map(keyboard, LV_KEYBOARD_MODE_USER_1, symbol_keys, key_controls.data());
    lv_obj_remove_event_cb(keyboard, lv_keyboard_def_event_cb);
    lv_obj_add_event_cb(keyboard, onKeyValue, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_keyboard_set_popovers(keyboard, false);
    lv_obj_set_style_pad_all(keyboard, 2, 0);
    lv_obj_set_style_pad_row(keyboard, 3, 0);
    lv_obj_set_style_pad_column(keyboard, 3, 0);
    // Flat keys avoid repeated rounded-corner blending during full keyboard
    // repaints on this SPI display; keep the pressed-state color feedback.
    lv_obj_set_style_radius(keyboard, 0, LV_PART_ITEMS);
    lv_obj_set_style_border_width(keyboard, 0, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(keyboard, 0, LV_PART_ITEMS);
    lv_obj_set_style_text_font(keyboard, &lv_font_montserrat_18, LV_PART_ITEMS);
}
}
