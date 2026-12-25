#include "display_test.h"
#include "board/touch_input.h"
#include "board.h"
#include "board/display.h"
#include "diagnostics/geometry.h"

#include <Arduino.h>
#include <TFT_eSPI.h>

namespace display_test {
namespace {

TFT_eSPI &lcd = board_display::panel();
TFT_eSprite touch_canvas(&lcd);
diagnostics::Layout layout{0, 0};
int kCanvasX, kCanvasY, kCanvasWidth, kCanvasHeight;
diagnostics::Point kTargets[5];
uint8_t visited_targets = 0;
bool touch_page = true;
bool canvas_available = false;
bool display_ready = false;
bool external_page = false;
uint32_t last_touch_revision = UINT32_MAX;
uint32_t last_touch_frame_ms = 0;
uint32_t last_touch_second = UINT32_MAX;
constexpr uint32_t kColorDurationMs = 900;
constexpr uint32_t kFrameIntervalMs = 40;
constexpr uint16_t kColors[] = {TFT_RED, TFT_GREEN, TFT_BLUE, TFT_WHITE, TFT_BLACK};
constexpr const char *kColorNames[] = {"RED", "GREEN", "BLUE", "WHITE", "BLACK"};
constexpr size_t kColorCount = sizeof(kColors) / sizeof(kColors[0]);
bool cycling = true;
size_t color_index = 0;
uint32_t color_started_ms = 0;
uint32_t last_frame_ms = 0;
uint32_t last_uptime_second = UINT32_MAX;
void drawPattern() {
    lcd.fillScreen(TFT_BLACK);
    lcd.drawRect(0, 0, lcd.width(), lcd.height(), TFT_WHITE);
    lcd.setTextSize(1);
    lcd.setTextColor(TFT_WHITE, TFT_BLACK);
    lcd.drawString("TL", 4, 4, 1);
    lcd.drawRightString("TR", lcd.width() - 4, 4, 1);
    lcd.drawString("BL", 4, lcd.height() - 12, 1);
    lcd.drawRightString("BR", lcd.width() - 4, lcd.height() - 12, 1);
    lcd.drawCentreString(board::kName, lcd.width() / 2, 25, 2);
    char dimensions[32];
    snprintf(dimensions, sizeof(dimensions), "%d x %d", lcd.width(), lcd.height());
    lcd.drawCentreString(dimensions, lcd.width() / 2, 47, 2);

    for (size_t i = 0; i < 4; ++i) {
        const int y = 76 + static_cast<int>(i) * 25;
        lcd.fillRect(8, y, lcd.width() - 16, 25, kColors[i]);
        const uint16_t ink = i == 1 || i == 3 ? TFT_BLACK : TFT_WHITE;
        lcd.setTextColor(ink, kColors[i]);
        lcd.drawCentreString(kColorNames[i], lcd.width() / 2, y + 4, 2);
    }
    for (int x = 0; x < lcd.width() - 16; ++x) {
        const auto level = static_cast<uint8_t>(x * 255 / (lcd.width() - 17));
        lcd.drawFastVLine(8 + x, 190, 18, lcd.color565(level, level, level));
    }
    lcd.setTextColor(TFT_WHITE, TFT_BLACK);
    lcd.drawCentreString("black -> white", lcd.width() / 2, 214, 1);
    lcd.drawCentreString("BOOT: brightness", lcd.width() / 2, lcd.height() - 88, 2);
    char label[40];
    snprintf(label, sizeof(label), "Backlight: %u%%",
             static_cast<unsigned>((board_display::brightness() * 100U + 127U) / 255U));
    lcd.drawCentreString(label, lcd.width() / 2, lcd.height() - 29, 1);
    last_frame_ms = millis() - kFrameIntervalMs;
    last_uptime_second = UINT32_MAX;
}

void drawTarget(TFT_eSPI &surface, size_t index, int origin_x = 0, int origin_y = 0) {
    const bool visited = (visited_targets & (1U << index)) != 0;
    const auto &target = kTargets[index];
    const int x = target.x - origin_x;
    const int y = target.y - origin_y;
    surface.fillCircle(x, y, 18, visited ? TFT_GREEN : TFT_BLACK);
    surface.drawCircle(x, y, 18, visited ? TFT_GREEN : TFT_YELLOW);
    surface.setTextColor(visited ? TFT_BLACK : TFT_WHITE, visited ? TFT_GREEN : TFT_BLACK);
    char label[2] = {static_cast<char>('1' + index), '\0'};
    surface.drawCentreString(label, x, y - 4, 1);
}

void drawTouchFrame() {
    const auto &touch = touch_input::state();
    if (touch.valid && touch.pressed) {
        for (size_t i = 0; i < 5; ++i) {
            const int dx = static_cast<int>(touch.x) - kTargets[i].x;
            const int dy = static_cast<int>(touch.y) - kTargets[i].y;
            if (dx * dx + dy * dy <= 22 * 22) {
                visited_targets |= 1U << i;
            }
        }
    }
    for (const size_t i : {0U, 1U, 3U, 4U}) {
        drawTarget(lcd, i);
    }
    lcd.fillRect(45, 31, lcd.width() - 90, 14, TFT_BLACK);
    lcd.setTextColor(touch.ready && touch.valid ? TFT_GREEN : TFT_ORANGE, TFT_BLACK);
    lcd.drawCentreString(!touch.ready ? "Touch not found" :
                         !touch.valid ? "I2C/read error" :
                         touch.pressed ? "PRESSED" : "RELEASED", layout.centerX(), 34, 1);
    lcd.fillRect(4, 50, lcd.width() - 8, 48, TFT_BLACK);
    lcd.setTextColor(TFT_WHITE, TFT_BLACK);
    char label[60];
    snprintf(label, sizeof(label), "X:%u  Y:%u", touch.x, touch.y);
    lcd.drawCentreString(label, layout.centerX(), 50, 2);
    snprintf(label, sizeof(label), "Raw: %u,%u  Fingers: %u", touch.raw_x, touch.raw_y, touch.points);
    lcd.drawCentreString(label, layout.centerX(), 72, 1);
    snprintf(label, sizeof(label), "Taps:%lu Up:%lu Errors:%lu",
             static_cast<unsigned long>(touch.presses), static_cast<unsigned long>(touch.releases),
             static_cast<unsigned long>(touch.errors));
    lcd.drawCentreString(label, layout.centerX(), 87, 1);

    if (canvas_available) {
        touch_canvas.fillSprite(TFT_BLACK);
        touch_canvas.drawRect(0, 0, kCanvasWidth, kCanvasHeight, TFT_DARKGREY);
        for (int x = 20; x < kCanvasWidth - 1; x += 24) {
            touch_canvas.drawFastVLine(x, 1, kCanvasHeight - 2, TFT_DARKGREY);
        }
        for (int y = 25; y < kCanvasHeight - 1; y += 24) {
            touch_canvas.drawFastHLine(1, y, kCanvasWidth - 2, TFT_DARKGREY);
        }
        drawTarget(touch_canvas, 2, kCanvasX, kCanvasY);
        if (touch.valid && touch.pressed) {
            const int x = static_cast<int>(touch.x) - kCanvasX;
            const int y = static_cast<int>(touch.y) - kCanvasY;
            if (x >= 0 && x < kCanvasWidth && y >= 0 && y < kCanvasHeight) {
                touch_canvas.drawCircle(x, y, 8, TFT_CYAN);
                touch_canvas.drawFastHLine(x - 12, y, 25, TFT_CYAN);
                touch_canvas.drawFastVLine(x, y - 12, 25, TFT_CYAN);
            }
        }
        touch_canvas.pushSprite(kCanvasX, kCanvasY);
    }
    unsigned checked = 0;
    for (size_t i = 0; i < 5; ++i) {
        checked += (visited_targets >> i) & 1U;
    }
    lcd.fillRect(47, lcd.height() - 35, lcd.width() - 94, 34, TFT_BLACK);
    lcd.setTextColor(checked == 5 ? TFT_GREEN : TFT_WHITE, TFT_BLACK);
    snprintf(label, sizeof(label), "Targets: %u/5", checked);
    lcd.drawCentreString(label, layout.centerX(), lcd.height() - 29, 1);
    snprintf(label, sizeof(label), "Brightness: %u%%", (board_display::brightness() * 100U + 127U) / 255U);
    lcd.drawCentreString(label, layout.centerX(), lcd.height() - 14, 1);
    last_touch_revision = touch.revision;
}

void drawTouchPage() {
    lcd.fillScreen(TFT_BLACK);
    lcd.setTextColor(TFT_WHITE, TFT_BLACK);
    lcd.drawCentreString("TOUCH TEST", layout.centerX(), 5, 2);
    lcd.drawCentreString("Tap 1-5, then drag in the grid", layout.centerX(), 103, 1);
    lcd.drawCentreString("BOOT: brightness", layout.centerX(), lcd.height() - 50, 1);
    if (!canvas_available) {
        lcd.drawCentreString("Touch canvas allocation failed", layout.centerX(), lcd.height() / 2, 1);
    }
    last_touch_second = UINT32_MAX;
    drawTouchFrame();
}

void drawCurrentPage() {
    if (touch_page) {
        drawTouchPage();
    } else {
        drawPattern();
    }
}

void startCycle() {
    cycling = true;
    color_index = 0;
    color_started_ms = millis();
    lcd.fillScreen(kColors[0]);
    Serial.println("Display cycle: RED");
}

void nextBrightness() {
    board_display::nextBrightness();
    cycling = false;
    if (!external_page) drawCurrentPage();
}

}  // namespace

void begin() {
    if (!board_display::begin()) return;
    layout = {lcd.width(), lcd.height()};
    if (!layout.supported()) {
        Serial.println("Display layout: FAIL (minimum logical size 240 x 320)");
        return;
    }
    const auto canvas = layout.canvas();
    kCanvasX = canvas.x; kCanvasY = canvas.y;
    kCanvasWidth = canvas.width; kCanvasHeight = canvas.height;
    for (unsigned i = 0; i < 5; ++i) kTargets[i] = layout.target(i);
    touch_page = board::kTouchEnabled;
    if (board::kTouchEnabled) {
        touch_canvas.setColorDepth(16);
        touch_canvas.setAttribute(PSRAM_ENABLE, board::kExpectedPsramBytes > 0);
        canvas_available = touch_canvas.createSprite(kCanvasWidth, kCanvasHeight) != nullptr;
    }
    Serial.printf("Touch canvas: %s (%d x %d RGB565)\n",
                  !board::kTouchEnabled ? "SKIP" : canvas_available ? "allocated" : "FAIL",
                  kCanvasWidth, kCanvasHeight);
    cycling = false;
    display_ready = true;
    drawCurrentPage();
    Serial.printf("Display initialized: %d x %d, SPI=%d Hz; visual check needed\n",
                  lcd.width(), lcd.height(), SPI_FREQUENCY);
    Serial.println("Display controls: BOOT/b = brightness, p = touch page, x = clear targets, c = colors, d = pattern");
}

void update() {
    const uint32_t now = millis();
    if (!layout.supported()) return;
    if (board_display::updateButton()) {
        cycling = false;
        if (!external_page) drawCurrentPage();
    }
    if (external_page) return;
    if (cycling) {
        if (now - color_started_ms >= kColorDurationMs) {
            color_started_ms = now;
            if (++color_index < kColorCount) {
                lcd.fillScreen(kColors[color_index]);
                Serial.printf("Display cycle: %s\n", kColorNames[color_index]);
            } else {
                cycling = false;
                drawCurrentPage();
                Serial.println("Display color cycle complete");
            }
        }
    } else if (touch_page) {
        if (now - last_touch_frame_ms >= kFrameIntervalMs &&
            touch_input::state().revision != last_touch_revision) {
            last_touch_frame_ms = now;
            drawTouchFrame();
        }
        const uint32_t uptime_second = now / 1000U;
        if (uptime_second != last_touch_second) {
            last_touch_second = uptime_second;
            lcd.fillRect(45, 18, lcd.width() - 90, 12, TFT_BLACK);
            lcd.setTextColor(TFT_WHITE, TFT_BLACK);
            char label[32];
            snprintf(label, sizeof(label), "Uptime: %lu s", static_cast<unsigned long>(uptime_second));
            lcd.drawCentreString(label, layout.centerX(), 22, 1);
        }
    } else if (now - last_frame_ms >= kFrameIntervalMs) {
        last_frame_ms = now;
        lcd.fillRect(8, lcd.height() - 70, lcd.width() - 16, 10, TFT_BLACK);
        const int x = 12 + static_cast<int>((now / 10U) % (lcd.width() - 24));
        lcd.fillCircle(x, lcd.height() - 65, 3, TFT_CYAN);
        const uint32_t uptime_second = now / 1000U;
        if (uptime_second != last_uptime_second) {
            last_uptime_second = uptime_second;
            lcd.fillRect(12, lcd.height() - 56, lcd.width() - 24, 20, TFT_BLACK);
            lcd.setTextColor(TFT_WHITE, TFT_BLACK);
            char label[32];
            snprintf(label, sizeof(label), "Uptime: %lu s", static_cast<unsigned long>(uptime_second));
            lcd.drawCentreString(label, lcd.width() / 2, lcd.height() - 56, 2);
        }
    }
}

bool handleCommand(char command) {
    if (!layout.supported()) return false;
    if (!board::kTouchEnabled && (command == 'p' || command == 'P' || command == 'x' || command == 'X')) {
        Serial.println("Touch: SKIP (disabled in board profile)");
        return true;
    }
    switch (command) {
        case 'b': case 'B': nextBrightness(); return true;
        case 'c': case 'C': external_page = false; startCycle(); return true;
        case 'd': case 'D': external_page = false; touch_page = false; cycling = false; drawPattern(); return true;
        case 'p': case 'P': external_page = false; touch_page = true; cycling = false; drawTouchPage(); return true;
        case 'x': case 'X': external_page = false; visited_targets = 0; touch_page = true; cycling = false; drawTouchPage(); return true;
        default: return false;
    }
}

void printReport() {
    Serial.printf("Display status: ready=%u width=%d height=%d canvas=%s\n",
                  display_ready, lcd.width(), lcd.height(),
                  !board::kTouchEnabled ? "SKIP" : canvas_available ? "PASS" : "FAIL");
}

int width() { return lcd.width(); }
int height() { return lcd.height(); }
bool ready() { return display_ready; }
void showExternalPage() { external_page = true; cycling = false; }
bool isExternalPage() { return external_page; }
void flushPixels(int x, int y, int width, int height, uint16_t *pixels) {
    if (!external_page || !display_ready) return;
    board_display::flushPixels(x, y, width, height, pixels);
}
void setBrightness(uint8_t value) { board_display::setBrightness(value); }
uint8_t getBrightness() { return board_display::brightness(); }

}  // namespace display_test
