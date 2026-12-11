#include "display.h"
#include "board_config.h"

#include <SPI.h>

Adafruit_ST7789 tft(&SPI, PIN_LCD_CS, PIN_LCD_DC, PIN_LCD_RST);

bool displayBegin() {
    pinMode(PIN_LCD_BL, OUTPUT);
    digitalWrite(PIN_LCD_BL, HIGH);  // Same active-high BL behavior as ScreenCheck.

    SPI.begin(PIN_LCD_SCLK, -1, PIN_LCD_MOSI, PIN_LCD_CS);
    Serial.println("[LCD] Adafruit_ST7789 init(240, 320)");
    tft.init(LCD_NATIVE_W, LCD_NATIVE_H);
    tft.setRotation(LCD_ROTATION);
    tft.setSPISpeed(20000000UL);    // Start lower than default for PCB signal margin.
    tft.setTextWrap(false);
    tft.fillScreen(ST77XX_BLACK);

    Serial.printf("[LCD] active size: %u x %u\n", tft.width(), tft.height());
    return tft.width() == LCD_WIDTH && tft.height() == LCD_HEIGHT;
}

void displaySetBacklight(uint8_t percent) {
    // The original verified test uses a digital HIGH for full backlight.
    // Keep that known-good wiring behavior for now; do not PWM a BL pin
    // until the custom PCB's backlight circuit is verified.
    (void)percent;
    digitalWrite(PIN_LCD_BL, HIGH);
}

void displayPresent(uint16_t* rgb565Frame) {
    if (!rgb565Frame) return;
    // Adafruit_GFX handles RGB565 byte order and blocks until rows are sent.
    tft.drawRGBBitmap(0, 0, rgb565Frame, LCD_WIDTH, LCD_HEIGHT);
}
