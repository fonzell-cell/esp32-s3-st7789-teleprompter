// ESP32-S3 teleprompter, 2.4-inch ST7789, 320x240 landscape.
// Display init is based on ScreenCheck and the previously working Hello World sketch.
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <esp_heap_caps.h>

#include "board_config.h"
#include "ble_link.h"
#include "display.h"
#include "text_engine.h"
#include "web_ui.h"

static WebServer server(80);
static Preferences preferences;

static uint8_t g_pageSeconds = DEFAULT_PAGE_SECONDS;
static bool g_autoMode = true;
static bool g_running = false;
static uint32_t g_lastFlipMs = 0;

static void drawCurrentPage() {
    textEngineDrawPage(textEngineCurrentPage());
}

static void notifyDeviceState() {
    const uint32_t page = textEnginePageCount()
        ? textEngineCurrentPage() + 1U : 0U;
    bleLinkSendDeviceState(page, textEnginePageCount(), g_pageSeconds,
                           textEngineFontSize(), g_autoMode, g_running);
}

static void commandNext() {
    g_lastFlipMs = millis();
    const uint32_t page = textEngineCurrentPage();
    if (page + 1 < textEnginePageCount()) {
        textEngineSetCurrentPage(page + 1);
        drawCurrentPage();
    }
}

static void commandPrevious() {
    g_lastFlipMs = millis();
    const uint32_t page = textEngineCurrentPage();
    if (page > 0) {
        textEngineSetCurrentPage(page - 1);
        drawCurrentPage();
    }
}

static void commandHome() {
    textEngineSetCurrentPage(0);
    g_running = false;
    drawCurrentPage();
}

static void setMode(bool automatic) {
    g_autoMode = automatic;
    if (!g_autoMode) g_running = false;
    preferences.putBool("auto", g_autoMode);
    g_lastFlipMs = millis();
}

static bool loadNewText(const char* utf8, size_t length) {
    if (!textEngineLoad(utf8, length)) return false;
    g_running = false;
    textEngineSetCurrentPage(0);
    drawCurrentPage();
    preferences.putUInt("page", 0);
    return true;
}

static void sendStatus() {
    String json = "{";
    json += "\"pages\":" + String(textEnginePageCount());
    json += ",\"page\":" + String(textEnginePageCount()
                                    ? textEngineCurrentPage() + 1U : 0U);
    json += ",\"seconds\":" + String(g_pageSeconds);
    json += ",\"font\":" + String(textEngineFontSize());
    json += ",\"running\":" + String(g_running ? "true" : "false");
    json += ",\"mode\":\"" + String(g_autoMode ? "auto" : "manual") + "\"";
    json += ",\"chars\":" + String(textEngineCharCount());
    json += "}";
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json; charset=utf-8", json);
}

static void handleRoot() {
    server.send_P(200, "text/html; charset=utf-8", WEB_UI);
}

static void handleApiText() {
    if (!server.hasArg("plain")) {
        server.send(400, "application/json", "{\"ok\":false,\"error\":\"empty body\"}");
        return;
    }
    const String& body = server.arg("plain");
    if (!body.length() || body.length() > MAX_TEXT_BYTES) {
        server.send(413, "application/json",
                    "{\"ok\":false,\"error\":\"text must be 1 to 120 KB\"}");
        return;
    }
    if (!loadNewText(body.c_str(), body.length())) {
        server.send(507, "application/json", "{\"ok\":false,\"error\":\"PSRAM full\"}");
        return;
    }
    server.send(200, "application/json", "{\"ok\":true}");
}

static void handleApiCommand() {
    const String command = server.arg("cmd");
    if (command == "next") {
        commandNext();
    } else if (command == "prev") {
        commandPrevious();
    } else if (command == "home") {
        commandHome();
    } else if (command == "start") {
        if (g_autoMode && textEnginePageCount()) {
            g_running = true;
            g_lastFlipMs = millis();
        }
    } else if (command == "pause") {
        g_running = false;
    } else if (command == "mode") {
        setMode(server.arg("value") == "auto");
    } else if (command == "seconds") {
        int value = server.arg("value").toInt();
        value = constrain(value, MIN_PAGE_SECONDS, MAX_PAGE_SECONDS);
        g_pageSeconds = static_cast<uint8_t>(value);
        preferences.putUChar("seconds", g_pageSeconds);
        g_lastFlipMs = millis();
    } else if (command == "font") {
        const int value = server.arg("value").toInt();
        if (textEngineSetFontSize(static_cast<uint8_t>(value))) {
            preferences.putUChar("font", static_cast<uint8_t>(value));
            textEngineSetCurrentPage(0);
            drawCurrentPage();
        }
    } else {
        server.send(400, "application/json", "{\"ok\":false,\"error\":\"unknown command\"}");
        return;
    }
    server.send(200, "application/json", "{\"ok\":true}");
}

static void executeBleCommand(const BleCommand& command) {
    switch (command.opcode) {
        case 0x10:  // start
            if (g_autoMode && textEnginePageCount()) {
                g_running = true;
                g_lastFlipMs = millis();
            }
            break;
        case 0x11:  // pause
            g_running = false;
            break;
        case 0x12:  // next page
            commandNext();
            break;
        case 0x13:  // previous page
            commandPrevious();
            break;
        case 0x14:  // first page
            commandHome();
            break;
        case 0x15:  // report current device state
            break;
        case 0x20:  // mode: 0 manual, 1 auto
            if (command.length) setMode(command.data[0] != 0);
            break;
        case 0x21:  // page interval, seconds
            if (command.length) {
                g_pageSeconds = constrain(command.data[0],
                                          MIN_PAGE_SECONDS, MAX_PAGE_SECONDS);
                preferences.putUChar("seconds", g_pageSeconds);
                g_lastFlipMs = millis();
            }
            break;
        case 0x22:  // font size
            if (command.length &&
                textEngineSetFontSize(command.data[0])) {
                preferences.putUChar("font", command.data[0]);
                textEngineSetCurrentPage(0);
                drawCurrentPage();
            }
            break;
        default:
            break;
    }
    notifyDeviceState();
}

static void startNetworkServices() {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASSWORD);
    Serial.printf("[WiFi] AP %s, address %s\n", AP_SSID,
                  WiFi.softAPIP().toString().c_str());

    server.on("/", HTTP_GET, handleRoot);
    server.on("/api/status", HTTP_GET, sendStatus);
    server.on("/api/text", HTTP_POST, handleApiText);
    server.on("/api/cmd", HTTP_GET, handleApiCommand);
    server.begin();
    Serial.println("[WiFi] web control ready");
}

void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.println("\n=== PROMPTER rebuild boot ===");
    Serial.printf("[BOOT] free heap=%u, free PSRAM=%u\n",
                  static_cast<unsigned>(ESP.getFreeHeap()),
                  static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));

    if (!psramFound()) {
        Serial.println("[BOOT] PSRAM not enabled. Select OPI PSRAM for ESP32-S3-N16R8.");
    }
    if (!displayBegin()) {
        Serial.println("[BOOT] LCD init/size failed; check J1 and SPI pins.");
        while (true) delay(1000);
    }
    if (!textEngineBegin()) {
        Serial.println("[BOOT] text engine init failed; see memory/font message above.");
        while (true) delay(1000);
    }

    preferences.begin("prompter2", false);
    g_pageSeconds = constrain(preferences.getUChar("seconds", DEFAULT_PAGE_SECONDS),
                              MIN_PAGE_SECONDS, MAX_PAGE_SECONDS);
    g_autoMode = preferences.getBool("auto", true);
    textEngineSetFontSize(preferences.getUChar("font", DEFAULT_FONT_SIZE));
    displaySetBacklight(100);

    startNetworkServices();
    if (!bleLinkBegin()) Serial.println("[BLE] start failed; WiFi remains available.");

    textEngineDrawPage(0);
    g_lastFlipMs = millis();
    Serial.println("[BOOT] ready; open http://192.168.4.1");
}

void loop() {
    server.handleClient();

    BleCommand command = {};
    while (bleLinkPopCommand(command)) executeBleCommand(command);

    char* incomingText = nullptr;
    size_t incomingLength = 0;
    if (bleLinkTakeText(incomingText, incomingLength)) {
        const bool loaded = loadNewText(incomingText, incomingLength);
        heap_caps_free(incomingText);
        bleLinkSendStatus(loaded ? 0x82 : 0xFF,
                          loaded ? static_cast<uint32_t>(incomingLength) : 0,
                          loaded ? static_cast<uint32_t>(incomingLength) : 0);
        notifyDeviceState();
        Serial.printf("[BLE] document %s\n", loaded ? "loaded" : "rejected");
    }

    const uint32_t now = millis();
    if (g_autoMode && g_running && textEnginePageCount() &&
        now - g_lastFlipMs >= static_cast<uint32_t>(g_pageSeconds) * 1000U) {
        g_lastFlipMs = now;
        if (textEngineCurrentPage() + 1U < textEnginePageCount()) {
            textEngineSetCurrentPage(textEngineCurrentPage() + 1U);
            drawCurrentPage();
            notifyDeviceState();
        } else {
            g_running = false;
        }
    }

    delay(2);
}
