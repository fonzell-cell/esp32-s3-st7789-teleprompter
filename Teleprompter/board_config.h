#pragma once

// 2.4-inch ST7789 module, native 240x320, landscape rotation 1.
#define PIN_LCD_SCLK 12
#define PIN_LCD_MOSI 11
#define PIN_LCD_CS   10
#define PIN_LCD_DC    9
#define PIN_LCD_RST   8
#define PIN_LCD_BL    7

#define LCD_NATIVE_W  240
#define LCD_NATIVE_H  320
#define LCD_WIDTH     320
#define LCD_HEIGHT    240
#define LCD_ROTATION    1

#define AP_SSID "PROMPTER"
#define AP_PASSWORD "prompter123"

#define MAX_TEXT_BYTES (120U * 1024U)
#define DEFAULT_PAGE_SECONDS 10
#define MIN_PAGE_SECONDS 1
#define MAX_PAGE_SECONDS 100
#define DEFAULT_FONT_SIZE 24
#define MIN_FONT_SIZE 16
#define MAX_FONT_SIZE 32
#define FONT_SIZE_STEP 4
#define PAGE_MARGIN_X 10
#define PAGE_MARGIN_Y 8
#define LINE_GAP 6
#define PROGRESS_BAR_H 4

// BLE GATT UUIDs shared with the companion app.
#define BLE_SERVICE_UUID "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define BLE_CONTROL_UUID "6e400002-b5a3-f393-e0a9-e50e24dcca9e"
#define BLE_DATA_UUID    "6e400003-b5a3-f393-e0a9-e50e24dcca9e"
#define BLE_STATUS_UUID  "6e400004-b5a3-f393-e0a9-e50e24dcca9e"
