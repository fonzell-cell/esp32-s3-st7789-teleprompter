#pragma once
#include <Arduino.h>

bool textEngineBegin();
bool textEngineLoad(const char* utf8, size_t length);
void textEngineClear();
bool textEngineSetFontSize(uint8_t pixels);
void textEngineDrawPage(uint32_t page);

uint32_t textEnginePageCount();
uint32_t textEngineCharCount();
uint32_t textEngineCurrentPage();
void textEngineSetCurrentPage(uint32_t page);
uint8_t textEngineFontSize();
bool textEngineHasText();
