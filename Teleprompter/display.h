#pragma once
#include <Arduino.h>
#include <Adafruit_ST7789.h>

extern Adafruit_ST7789 tft;

bool displayBegin();
void displaySetBacklight(uint8_t percent);
void displayPresent(uint16_t* rgb565Frame);
