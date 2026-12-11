#pragma once
#include <Arduino.h>

struct BleCommand {
    uint8_t opcode;
    uint8_t length;
    uint8_t data[8];
};

bool bleLinkBegin();
bool bleLinkPopCommand(BleCommand& command);
bool bleLinkTakeText(char*& utf8, size_t& length);
void bleLinkSendStatus(uint8_t code, uint32_t received, uint32_t total);
void bleLinkSendDeviceState(uint32_t page, uint32_t pages, uint8_t seconds,
                            uint8_t fontSize, bool autoMode, bool running);
