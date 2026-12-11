// ScreenCheck: based directly on the Hello World sketch that worked on the breadboard.
// Run this on the custom PCB before the full teleprompter firmware.
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>

#define PIN_LCD_SCLK 12
#define PIN_LCD_MOSI 11
#define PIN_LCD_CS   10
#define PIN_LCD_DC    9
#define PIN_LCD_RST   8
#define PIN_LCD_BL    7

Adafruit_ST7789 tft(&SPI, PIN_LCD_CS, PIN_LCD_DC, PIN_LCD_RST);

static void showColor(uint16_t color, const char* label) {
  tft.fillScreen(color);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(3);
  tft.setTextWrap(false);
  tft.setCursor(18, 104);
  tft.print(label);
  Serial.printf("Displayed color test: %s\n", label);
  delay(1800);
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n[ScreenCheck] boot");

  pinMode(PIN_LCD_BL, OUTPUT);
  digitalWrite(PIN_LCD_BL, HIGH);
  SPI.begin(PIN_LCD_SCLK, -1, PIN_LCD_MOSI, PIN_LCD_CS);

  Serial.println("[ScreenCheck] calling tft.init(240, 320)");
  tft.init(240, 320);
  tft.setRotation(1);
  tft.fillScreen(ST77XX_BLACK);
  Serial.printf("[ScreenCheck] panel size: %d x %d\n", tft.width(), tft.height());

  showColor(ST77XX_RED,   "RED");
  showColor(ST77XX_GREEN, "GREEN");
  showColor(ST77XX_BLUE,  "BLUE");
  showColor(ST77XX_WHITE, "WHITE");

  tft.fillScreen(ST77XX_BLACK);
  tft.fillRect(0, 0, 28, 28, ST77XX_RED);
  tft.fillRect(tft.width() - 28, 0, 28, 28, ST77XX_GREEN);
  tft.fillRect(0, tft.height() - 28, 28, 28, ST77XX_BLUE);
  tft.fillRect(tft.width() - 28, tft.height() - 28, 28, 28, ST77XX_YELLOW);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(2);
  tft.setCursor(34, 104);
  tft.print("PCB SPI OK");
  Serial.println("[ScreenCheck] corner and text test displayed");
}

void loop() {
  delay(1000);
}
