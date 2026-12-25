#pragma once
#include <lvgl.h>

namespace backend_page {
lv_obj_t *create(lv_event_cb_t wifi, lv_event_cb_t controls);
void update();
bool layoutCheck();
}
