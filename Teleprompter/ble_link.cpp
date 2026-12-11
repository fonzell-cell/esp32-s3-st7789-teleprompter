#include "ble_link.h"

#include "board_config.h"

#include <Arduino.h>
#include <BLE2902.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <string>
#include <string.h>

namespace {

constexpr uint8_t OP_BEGIN_TEXT = 0x01;
constexpr uint8_t OP_END_TEXT = 0x02;
constexpr uint8_t OP_CANCEL_TEXT = 0x03;
constexpr uint8_t STATUS_READY = 0x80;
constexpr uint8_t STATUS_PROGRESS = 0x81;
constexpr uint8_t STATUS_DONE = 0x82;
constexpr uint8_t STATUS_ERROR = 0xFF;

static BLECharacteristic* s_statusCharacteristic = nullptr;
static QueueHandle_t s_commandQueue = nullptr;
static bool s_connected = false;

static uint8_t* s_rxBuffer = nullptr;
static size_t s_expectedLength = 0;
static size_t s_receivedLength = 0;
static uint32_t s_expectedCrc = 0;
static bool s_receivingText = false;

static portMUX_TYPE s_textMux = portMUX_INITIALIZER_UNLOCKED;
static char* s_completedText = nullptr;
static size_t s_completedLength = 0;
static bool s_completedReady = false;

static uint32_t readU32LE(const std::string& value, size_t offset) {
    return static_cast<uint32_t>(static_cast<uint8_t>(value[offset])) |
           (static_cast<uint32_t>(static_cast<uint8_t>(value[offset + 1])) << 8) |
           (static_cast<uint32_t>(static_cast<uint8_t>(value[offset + 2])) << 16) |
           (static_cast<uint32_t>(static_cast<uint8_t>(value[offset + 3])) << 24);
}

static uint32_t crc32Bytes(const uint8_t* data, size_t length) {
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
        }
    }
    return ~crc;
}

static void sendStatus(uint8_t code, uint32_t received, uint32_t total) {
    if (!s_statusCharacteristic) return;
    uint8_t packet[9] = {
        code,
        static_cast<uint8_t>(received),
        static_cast<uint8_t>(received >> 8),
        static_cast<uint8_t>(received >> 16),
        static_cast<uint8_t>(received >> 24),
        static_cast<uint8_t>(total),
        static_cast<uint8_t>(total >> 8),
        static_cast<uint8_t>(total >> 16),
        static_cast<uint8_t>(total >> 24)
    };
    s_statusCharacteristic->setValue(packet, sizeof(packet));
    if (s_connected) s_statusCharacteristic->notify();
}

static void sendDeviceState(uint32_t page, uint32_t pages, uint8_t seconds,
                            uint8_t fontSize, bool autoMode, bool running) {
    if (!s_statusCharacteristic) return;
    const uint8_t packet[9] = {
        0x83,
        static_cast<uint8_t>(page),
        static_cast<uint8_t>(page >> 8),
        static_cast<uint8_t>(pages),
        static_cast<uint8_t>(pages >> 8),
        seconds,
        fontSize,
        static_cast<uint8_t>(autoMode),
        static_cast<uint8_t>(running)
    };
    s_statusCharacteristic->setValue(packet, sizeof(packet));
    if (s_connected) s_statusCharacteristic->notify();
}

static void stopReceiving(bool freeBuffer) {
    s_receivingText = false;
    s_expectedLength = 0;
    s_receivedLength = 0;
    s_expectedCrc = 0;
    if (freeBuffer && s_rxBuffer) {
        heap_caps_free(s_rxBuffer);
        s_rxBuffer = nullptr;
    }
}

static void beginTextTransfer(const std::string& value) {
    if (value.size() != 9) {
        sendStatus(STATUS_ERROR, 0, 0);
        return;
    }
    const size_t length = readU32LE(value, 1);
    const uint32_t expectedCrc = readU32LE(value, 5);
    if (!length || length > MAX_TEXT_BYTES) {
        sendStatus(STATUS_ERROR, 0, static_cast<uint32_t>(length));
        return;
    }

    stopReceiving(true);
    s_rxBuffer = static_cast<uint8_t*>(
        heap_caps_malloc(length + 1U, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_rxBuffer) {
        Serial.printf("[BLE] no PSRAM for text (%u bytes)\n",
                      static_cast<unsigned>(length));
        sendStatus(STATUS_ERROR, 0, static_cast<uint32_t>(length));
        return;
    }
    s_expectedLength = length;
    s_receivedLength = 0;
    s_expectedCrc = expectedCrc;
    s_receivingText = true;
    Serial.printf("[BLE] text transfer started: %u bytes\n",
                  static_cast<unsigned>(length));
    sendStatus(STATUS_READY, 0, static_cast<uint32_t>(length));
}

static void receiveTextChunk(const std::string& value) {
    if (!s_receivingText || !s_rxBuffer || value.empty()) {
        sendStatus(STATUS_ERROR, static_cast<uint32_t>(s_receivedLength),
                   static_cast<uint32_t>(s_expectedLength));
        return;
    }
    if (s_receivedLength + value.size() > s_expectedLength) {
        stopReceiving(true);
        sendStatus(STATUS_ERROR, 0, 0);
        return;
    }

    memcpy(s_rxBuffer + s_receivedLength, value.data(), value.size());
    s_receivedLength += value.size();
    if ((s_receivedLength & 0x0FFFU) < value.size()) {
        sendStatus(STATUS_PROGRESS, static_cast<uint32_t>(s_receivedLength),
                   static_cast<uint32_t>(s_expectedLength));
    }
}

static void endTextTransfer() {
    if (!s_receivingText || !s_rxBuffer || s_receivedLength != s_expectedLength) {
        stopReceiving(true);
        sendStatus(STATUS_ERROR, static_cast<uint32_t>(s_receivedLength),
                   static_cast<uint32_t>(s_expectedLength));
        return;
    }

    const uint32_t actualCrc = crc32Bytes(s_rxBuffer, s_receivedLength);
    if (actualCrc != s_expectedCrc) {
        Serial.printf("[BLE] CRC mismatch expected=%08lX actual=%08lX\n",
                      static_cast<unsigned long>(s_expectedCrc),
                      static_cast<unsigned long>(actualCrc));
        stopReceiving(true);
        sendStatus(STATUS_ERROR, 0, 0);
        return;
    }

    s_rxBuffer[s_receivedLength] = 0;
    char* previousCompleted = nullptr;
    portENTER_CRITICAL(&s_textMux);
    previousCompleted = s_completedText;
    s_completedText = reinterpret_cast<char*>(s_rxBuffer);
    s_completedLength = s_receivedLength;
    s_completedReady = true;
    portEXIT_CRITICAL(&s_textMux);
    if (previousCompleted) heap_caps_free(previousCompleted);

    const size_t length = s_receivedLength;
    s_rxBuffer = nullptr;
    stopReceiving(false);
    Serial.printf("[BLE] text transfer complete: %u bytes\n",
                  static_cast<unsigned>(length));
    sendStatus(STATUS_DONE, static_cast<uint32_t>(length),
               static_cast<uint32_t>(length));
}

static void queueCommand(const std::string& value) {
    if (value.empty() || !s_commandQueue) return;
    BleCommand command = {};
    command.opcode = static_cast<uint8_t>(value[0]);
    command.length = static_cast<uint8_t>(
        min(static_cast<size_t>(value.size() - 1), sizeof(command.data)));
    if (command.length) memcpy(command.data, value.data() + 1, command.length);
    if (xQueueSend(s_commandQueue, &command, 0) != pdTRUE) {
        Serial.println("[BLE] command queue full");
    }
}

class ServerCallbacks final : public BLEServerCallbacks {
    void onConnect(BLEServer*) override {
        s_connected = true;
        Serial.println("[BLE] phone connected");
    }
    void onDisconnect(BLEServer*) override {
        s_connected = false;
        Serial.println("[BLE] phone disconnected");
        BLEDevice::startAdvertising();
    }
};

class ControlCallbacks final : public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic* characteristic) override {
        const String raw = characteristic->getValue();
        const std::string value(raw.c_str(), raw.length());
        if (value.empty()) return;
        const uint8_t opcode = static_cast<uint8_t>(value[0]);
        if (opcode == OP_BEGIN_TEXT) beginTextTransfer(value);
        else if (opcode == OP_END_TEXT && value.size() == 1) endTextTransfer();
        else if (opcode == OP_CANCEL_TEXT) {
            stopReceiving(true);
            sendStatus(STATUS_ERROR, 0, 0);
        } else {
            queueCommand(value);
        }
    }
};

class DataCallbacks final : public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic* characteristic) override {
        const String raw = characteristic->getValue();
        const std::string value(raw.c_str(), raw.length());
        receiveTextChunk(value);
    }
};

}  // namespace

bool bleLinkBegin() {
    s_commandQueue = xQueueCreate(16, sizeof(BleCommand));
    if (!s_commandQueue) {
        Serial.println("[BLE] command queue allocation failed");
        return false;
    }

    BLEDevice::init("PROMPTER");
    BLEDevice::setMTU(247);
    BLEServer* server = BLEDevice::createServer();
    if (!server) return false;
    server->setCallbacks(new ServerCallbacks());

    BLEService* service = server->createService(BLE_SERVICE_UUID);
    if (!service) return false;

    BLECharacteristic* control = service->createCharacteristic(
        BLE_CONTROL_UUID, BLECharacteristic::PROPERTY_WRITE);
    control->setCallbacks(new ControlCallbacks());

    BLECharacteristic* data = service->createCharacteristic(
        BLE_DATA_UUID, BLECharacteristic::PROPERTY_WRITE);
    data->setCallbacks(new DataCallbacks());

    s_statusCharacteristic = service->createCharacteristic(
        BLE_STATUS_UUID,
        BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
    s_statusCharacteristic->addDescriptor(new BLE2902());
    const uint8_t initialStatus[] = {STATUS_READY, 0, 0, 0, 0, 0, 0, 0, 0};
    s_statusCharacteristic->setValue(initialStatus, sizeof(initialStatus));
    service->start();

    BLEAdvertising* advertising = BLEDevice::getAdvertising();
    advertising->addServiceUUID(BLE_SERVICE_UUID);
    advertising->setScanResponse(true);
    advertising->start();
    Serial.println("[BLE] PROMPTER service advertising");
    return true;
}

bool bleLinkPopCommand(BleCommand& command) {
    return s_commandQueue &&
           xQueueReceive(s_commandQueue, &command, 0) == pdTRUE;
}

bool bleLinkTakeText(char*& utf8, size_t& length) {
    bool ready = false;
    portENTER_CRITICAL(&s_textMux);
    if (s_completedReady) {
        utf8 = s_completedText;
        length = s_completedLength;
        s_completedText = nullptr;
        s_completedLength = 0;
        s_completedReady = false;
        ready = true;
    }
    portEXIT_CRITICAL(&s_textMux);
    return ready;
}

void bleLinkSendStatus(uint8_t code, uint32_t received, uint32_t total) {
    sendStatus(code, received, total);
}

void bleLinkSendDeviceState(uint32_t page, uint32_t pages, uint8_t seconds,
                            uint8_t fontSize, bool autoMode, bool running) {
    sendDeviceState(page, pages, seconds, fontSize, autoMode, running);
}
