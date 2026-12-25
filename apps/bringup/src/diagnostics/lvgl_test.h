#pragma once

namespace lvgl_test {
bool begin();
void show();
void showWifi();
#if APP_AV_TEST
void showPeripherals();
#endif
#if APP_BACKEND_TEST
void showBackend();
#endif
#if APP_HTTPS_TEST
void showHttps();
#endif
void update();
void printReport();
bool selfCheck();
}
