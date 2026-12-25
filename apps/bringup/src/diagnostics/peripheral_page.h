#pragma once
#if APP_AV_TEST
#include <lvgl.h>
namespace peripheral_page {
lv_obj_t *create(lv_event_cb_t back);
void update();
bool layoutCheck();
}
#endif
