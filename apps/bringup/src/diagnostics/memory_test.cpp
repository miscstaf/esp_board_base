#include "memory_test.h"
#include "board.h"
#include <Arduino.h>
#include <esp_heap_caps.h>

namespace memory_test {
namespace { constexpr size_t kTestBytes = 64U * 1024U; }
using board::kExpectedPsramBytes;

bool run() {
    if (kExpectedPsramBytes == 0) {
        Serial.println("PSRAM test: SKIP (profile declares no PSRAM)");
        return true;
    }
    Serial.println("Testing a 64 KiB PSRAM allocation (not a full-memory test)...");
    if (ESP.getPsramSize() == 0) {
        Serial.println("PSRAM test: FAIL (PSRAM unavailable)");
        return false;
    }
    auto *allocation = static_cast<uint8_t *>(
        heap_caps_malloc(kTestBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (allocation == nullptr) {
        Serial.println("PSRAM test: FAIL (allocation failed)");
        return false;
    }

    // Volatile forces reads back from the allocated buffer. Each pass fills the
    // whole region before verification, exercising more than an immediate read.
    volatile uint8_t *buffer = allocation;
    constexpr uint8_t patterns[] = {0x00, 0xFF, 0xAA, 0x55};
    bool passed = true;
    for (const uint8_t pattern : patterns) {
        for (size_t i = 0; i < kTestBytes; ++i) {
            buffer[i] = pattern;
        }
        for (size_t i = 0; i < kTestBytes; ++i) {
            if (buffer[i] != pattern) {
                Serial.printf("PSRAM mismatch: offset=%u, pattern=0x%02X\n",
                              static_cast<unsigned>(i), static_cast<unsigned>(pattern));
                passed = false;
                break;
            }
        }
        if (!passed) {
            break;
        }
        delay(1);
    }
    if (passed) {
        // Include high address bits so adjacent 256-byte blocks differ.
        for (size_t i = 0; i < kTestBytes; ++i) {
            buffer[i] = static_cast<uint8_t>((i * 31U) ^ (i >> 8U));
        }
        for (size_t i = 0; i < kTestBytes; ++i) {
            const auto expected = static_cast<uint8_t>((i * 31U) ^ (i >> 8U));
            if (buffer[i] != expected) {
                Serial.printf("PSRAM address pattern mismatch: offset=%u\n",
                              static_cast<unsigned>(i));
                passed = false;
                break;
            }
        }
    }
    heap_caps_free(allocation);
    Serial.printf("PSRAM test: %s (65536 bytes, five patterns)\n", passed ? "PASS" : "FAIL");
    return passed;
}
}
