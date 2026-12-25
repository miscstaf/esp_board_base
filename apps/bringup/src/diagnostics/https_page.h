#pragma once
#include <lvgl.h>
namespace https_page {
lv_obj_t *create(lv_event_cb_t backend, lv_event_cb_t controls);
void update();
bool layoutCheck();
}
