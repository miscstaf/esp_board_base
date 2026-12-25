#include "board/shared_i2c.h"
#include "board.h"
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
namespace shared_i2c {
namespace { SemaphoreHandle_t mutex = nullptr; bool ready = false; }
bool begin() {
    // Called from setup only, before any worker uses the bus.
    if (ready) return true;
    if (!mutex) mutex = xSemaphoreCreateMutex();
    if (!mutex || !Wire.begin(board::kTouchSdaPin, board::kTouchSclPin, 400000)) return false;
    Wire.setTimeOut(5);
    ready = true;
    return true;
}
Lock::Lock() : acquired_(mutex && xSemaphoreTake(mutex, pdMS_TO_TICKS(10)) == pdTRUE) {}
Lock::~Lock() { if (acquired_) xSemaphoreGive(mutex); }
}
