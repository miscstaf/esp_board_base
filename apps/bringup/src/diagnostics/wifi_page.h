#pragma once
#include <lvgl.h>

namespace wifi_page {
lv_obj_t *create(lv_event_cb_t back);
void update();
bool layoutCheck();
}
