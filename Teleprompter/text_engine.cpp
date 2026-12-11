#include "text_engine.h"

#include "board_config.h"
#include "display.h"
#include "font24_data.h"

#include <esp_heap_caps.h>
#include <string.h>

namespace {

constexpr uint32_t kFontHeaderBytes = 16;
constexpr uint16_t kBackground = 0x0000;
constexpr uint16_t kForeground = 0xFFFF;
constexpr uint16_t kProgressTrack = 0x4208;
constexpr uint16_t kProgressFill = 0x5DDF;

struct TextLine {
    uint32_t start;
    uint32_t length;
};

static const uint8_t* s_font = FONT24_DATA;
static uint8_t s_glyphHeight = 0;
static uint8_t s_rowBytes = 0;
static uint16_t s_glyphCount = 0;
static uint32_t s_bitmapOffset = 0;

static uint16_t* s_frame = nullptr;
static char* s_text = nullptr;
static uint32_t s_textLength = 0;
static TextLine* s_lines = nullptr;
static uint32_t s_lineCount = 0;
static uint32_t s_lineCapacity = 0;
static uint32_t s_charCount = 0;
static uint32_t s_pageCount = 0;
static uint32_t s_currentPage = 0;
static uint8_t s_fontSize = DEFAULT_FONT_SIZE;
static uint16_t s_linesPerPage = 7;

static uint8_t fontByte(uint32_t offset) {
    return pgm_read_byte(s_font + offset);
}

static uint16_t fontWord(uint32_t offset) {
    return static_cast<uint16_t>(fontByte(offset) |
                                 (static_cast<uint16_t>(fontByte(offset + 1)) << 8));
}

static uint32_t decodeUtf8(const char*& p, const char* end) {
    if (p >= end) return 0;
    const uint8_t c = static_cast<uint8_t>(*p++);
    if (c < 0x80) return c;

    if ((c & 0xE0) == 0xC0 && p < end) {
        const uint8_t c2 = static_cast<uint8_t>(*p++);
        return ((c & 0x1F) << 6) | (c2 & 0x3F);
    }
    if ((c & 0xF0) == 0xE0 && end - p >= 2) {
        const uint8_t c2 = static_cast<uint8_t>(*p++);
        const uint8_t c3 = static_cast<uint8_t>(*p++);
        return ((c & 0x0F) << 12) | ((c2 & 0x3F) << 6) | (c3 & 0x3F);
    }
    if ((c & 0xF8) == 0xF0 && end - p >= 3) {
        const uint8_t c2 = static_cast<uint8_t>(*p++);
        const uint8_t c3 = static_cast<uint8_t>(*p++);
        const uint8_t c4 = static_cast<uint8_t>(*p++);
        return ((c & 0x07) << 18) | ((c2 & 0x3F) << 12) |
               ((c3 & 0x3F) << 6) | (c4 & 0x3F);
    }
    return 0xFFFD;
}

static int characterWidth(uint32_t codepoint) {
    if (codepoint < 0x80) return max(1, s_fontSize / 2);
    if (codepoint < 0x2E80 && !(codepoint >= 0xFF01 && codepoint <= 0xFF60)) {
        return max(1, s_fontSize / 2);
    }
    return s_fontSize;
}

static const uint8_t* findGlyph(uint32_t codepoint) {
    if (codepoint > 0xFFFF || !s_glyphCount) return nullptr;
    int low = 0;
    int high = static_cast<int>(s_glyphCount) - 1;
    while (low <= high) {
        const int mid = (low + high) / 2;
        const uint16_t value = fontWord(kFontHeaderBytes + static_cast<uint32_t>(mid) * 2U);
        if (value == codepoint) {
            return s_font + s_bitmapOffset +
                   static_cast<uint32_t>(mid) * s_glyphHeight * s_rowBytes;
        }
        if (value < codepoint) low = mid + 1;
        else high = mid - 1;
    }
    return nullptr;
}

static bool appendLine(uint32_t start, uint32_t length) {
    if (s_lineCount == s_lineCapacity) {
        const uint32_t newCapacity = s_lineCapacity ? s_lineCapacity * 2U : 256U;
        TextLine* grown = static_cast<TextLine*>(
            heap_caps_realloc(s_lines, newCapacity * sizeof(TextLine),
                              MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!grown) return false;
        s_lines = grown;
        s_lineCapacity = newCapacity;
    }
    s_lines[s_lineCount++] = {start, length};
    return true;
}

static bool rebuildLayout() {
    s_lineCount = 0;
    s_pageCount = 0;
    s_currentPage = 0;
    if (!s_text || !s_textLength) return true;

    const int usableWidth = LCD_WIDTH - PAGE_MARGIN_X * 2;
    const int lineHeight = s_fontSize + LINE_GAP;
    const int usableHeight = LCD_HEIGHT - PAGE_MARGIN_Y * 2 - PROGRESS_BAR_H - 4;
    s_linesPerPage = static_cast<uint16_t>(max(1, usableHeight / lineHeight));

    size_t pos = 0;
    while (pos < s_textLength) {
        bool heading = s_text[pos] == '#';
        size_t paragraphStart = pos + (heading ? 1U : 0U);
        while (paragraphStart < s_textLength &&
               (s_text[paragraphStart] == ' ' || s_text[paragraphStart] == '\t')) {
            paragraphStart++;
        }
        size_t paragraphEnd = paragraphStart;
        while (paragraphEnd < s_textLength &&
               s_text[paragraphEnd] != '\n' && s_text[paragraphEnd] != '\r') {
            paragraphEnd++;
        }

        if (paragraphStart == paragraphEnd) {
            if (!appendLine(static_cast<uint32_t>(paragraphStart), 0)) return false;
        } else {
            size_t current = paragraphStart;
            while (current < paragraphEnd) {
                const char* p = s_text + current;
                int width = 0;
                size_t fit = current;
                while (p < s_text + paragraphEnd) {
                    const char* probe = p;
                    const uint32_t cp = decodeUtf8(probe, s_text + paragraphEnd);
                    const int advance = characterWidth(cp);
                    if (width + advance > usableWidth) break;
                    width += advance;
                    fit = static_cast<size_t>(probe - s_text);
                    p = probe;
                }
                if (fit <= current) {
                    const char* next = s_text + current;
                    decodeUtf8(next, s_text + paragraphEnd);
                    fit = static_cast<size_t>(next - s_text);
                }
                if (!appendLine(static_cast<uint32_t>(current),
                                static_cast<uint32_t>(fit - current))) {
                    return false;
                }
                current = fit;
            }
        }

        pos = paragraphEnd;
        while (pos < s_textLength && (s_text[pos] == '\n' || s_text[pos] == '\r')) pos++;
    }

    if (s_lineCount) {
        s_pageCount = (s_lineCount + s_linesPerPage - 1U) / s_linesPerPage;
    }
    return true;
}

static inline void putPixel(int x, int y, uint16_t color) {
    if (x < 0 || y < 0 || x >= LCD_WIDTH || y >= LCD_HEIGHT) return;
    s_frame[static_cast<size_t>(y) * LCD_WIDTH + x] = color;
}

static void fillFrame(uint16_t color) {
    const size_t count = static_cast<size_t>(LCD_WIDTH) * LCD_HEIGHT;
    for (size_t i = 0; i < count; ++i) s_frame[i] = color;
}

static void fillRect(int x, int y, int width, int height, uint16_t color) {
    const int x0 = max(0, x);
    const int y0 = max(0, y);
    const int x1 = min(LCD_WIDTH, x + width);
    const int y1 = min(LCD_HEIGHT, y + height);
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) putPixel(px, py, color);
    }
}

static void drawGlyph(int x, int y, uint32_t codepoint, uint16_t color) {
    const uint8_t* glyph = findGlyph(codepoint);
    if (!glyph) glyph = findGlyph('?');
    if (!glyph) return;

    const int dstWidth = characterWidth(codepoint);
    for (int dy = 0; dy < s_fontSize; ++dy) {
        const int srcY = dy * s_glyphHeight / s_fontSize;
        for (int dx = 0; dx < dstWidth; ++dx) {
            const int srcX = dx * s_glyphHeight / dstWidth;
            const uint8_t bits = pgm_read_byte(
                glyph + srcY * s_rowBytes + (srcX >> 3));
            if (bits & (0x80U >> (srcX & 7))) {
                putPixel(x + dx, y + dy, color);
            }
        }
    }
}

static void drawLine(uint32_t lineIndex, int y) {
    if (lineIndex >= s_lineCount) return;
    const TextLine& line = s_lines[lineIndex];
    if (!line.length) return;

    const char* p = s_text + line.start;
    const char* end = p + line.length;
    int x = PAGE_MARGIN_X;
    while (p < end && x < LCD_WIDTH - PAGE_MARGIN_X) {
        const uint32_t cp = decodeUtf8(p, end);
        drawGlyph(x, y, cp, kForeground);
        x += characterWidth(cp);
    }
}

}  // namespace

bool textEngineBegin() {
    if (memcmp(s_font, "ARKF", 4) != 0) {
        Serial.println("[FONT] missing ARKF header");
        return false;
    }
    s_glyphHeight = fontByte(12);
    s_rowBytes = fontByte(13);
    s_glyphCount = fontWord(14);
    s_bitmapOffset = kFontHeaderBytes + static_cast<uint32_t>(s_glyphCount) * 2U;
    if (s_glyphHeight != 24 || !s_rowBytes || !s_glyphCount) {
        Serial.printf("[FONT] invalid table h=%u stride=%u count=%u\n",
                      s_glyphHeight, s_rowBytes, s_glyphCount);
        return false;
    }

    const size_t framePixels = static_cast<size_t>(LCD_WIDTH) * LCD_HEIGHT;
    s_frame = static_cast<uint16_t*>(heap_caps_malloc(
        framePixels * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_frame) {
        Serial.printf("[FRAME] PSRAM allocation failed, free PSRAM=%u bytes\n",
                      static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
        return false;
    }
    Serial.printf("[FRAME] PSRAM frame allocated: %u bytes\n",
                  static_cast<unsigned>(framePixels * sizeof(uint16_t)));
    return true;
}

bool textEngineLoad(const char* utf8, size_t length) {
    if (!utf8 || !length || length > MAX_TEXT_BYTES) return false;
    textEngineClear();

    s_text = static_cast<char*>(
        heap_caps_malloc(length + 1U, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_text) {
        Serial.println("[TEXT] PSRAM allocation failed");
        return false;
    }
    memcpy(s_text, utf8, length);
    s_text[length] = '\0';
    s_textLength = static_cast<uint32_t>(length);

    const char* p = s_text;
    const char* end = s_text + s_textLength;
    while (p < end) {
        decodeUtf8(p, end);
        s_charCount++;
    }
    if (!rebuildLayout()) {
        Serial.println("[TEXT] line table allocation failed");
        textEngineClear();
        return false;
    }
    Serial.printf("[TEXT] loaded %u bytes, %u chars, %u pages\n",
                  static_cast<unsigned>(s_textLength),
                  static_cast<unsigned>(s_charCount),
                  static_cast<unsigned>(s_pageCount));
    return true;
}

void textEngineClear() {
    if (s_text) heap_caps_free(s_text);
    if (s_lines) heap_caps_free(s_lines);
    s_text = nullptr;
    s_lines = nullptr;
    s_textLength = 0;
    s_lineCount = 0;
    s_lineCapacity = 0;
    s_charCount = 0;
    s_pageCount = 0;
    s_currentPage = 0;
}

bool textEngineSetFontSize(uint8_t pixels) {
    if (pixels < MIN_FONT_SIZE || pixels > MAX_FONT_SIZE ||
        (pixels - MIN_FONT_SIZE) % FONT_SIZE_STEP != 0) return false;
    if (pixels == s_fontSize) return true;
    s_fontSize = pixels;
    if (!rebuildLayout()) return false;
    return true;
}

void textEngineDrawPage(uint32_t page) {
    if (!s_frame) return;
    fillFrame(kBackground);

    if (!s_pageCount) {
        const char* ready = "PROMPTER READY";
        int x = 18;
        const char* p = ready;
        while (*p) {
            const uint32_t cp = static_cast<uint8_t>(*p++);
            drawGlyph(x, 82, cp, kForeground);
            x += characterWidth(cp);
        }
        displayPresent(s_frame);
        return;
    }

    if (page >= s_pageCount) page = s_pageCount - 1U;
    s_currentPage = page;
    const uint32_t firstLine = page * s_linesPerPage;
    int y = PAGE_MARGIN_Y;
    for (uint16_t row = 0; row < s_linesPerPage; ++row) {
        const uint32_t index = firstLine + row;
        if (index >= s_lineCount) break;
        if (s_lines[index].length == 0) {
            y += (s_fontSize + LINE_GAP) / 2;
        } else {
            drawLine(index, y);
            y += s_fontSize + LINE_GAP;
        }
    }

    const int barX = PAGE_MARGIN_X;
    const int barY = LCD_HEIGHT - PAGE_MARGIN_Y;
    const int barWidth = LCD_WIDTH - PAGE_MARGIN_X * 2;
    fillRect(barX, barY, barWidth, PROGRESS_BAR_H, kProgressTrack);
    const int filled = static_cast<int>(
        static_cast<uint64_t>(barWidth) * (page + 1U) / s_pageCount);
    fillRect(barX, barY, filled, PROGRESS_BAR_H, kProgressFill);
    displayPresent(s_frame);
}

uint32_t textEnginePageCount() { return s_pageCount; }
uint32_t textEngineCharCount() { return s_charCount; }
uint32_t textEngineCurrentPage() { return s_currentPage; }
void textEngineSetCurrentPage(uint32_t page) {
    if (s_pageCount) s_currentPage = min(page, s_pageCount - 1U);
}
uint8_t textEngineFontSize() { return s_fontSize; }
bool textEngineHasText() { return s_pageCount > 0; }
