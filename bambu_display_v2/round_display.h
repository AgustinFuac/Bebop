// round_display.h - minimal GC9A01 driver without any display library.
// Same init sequence as test_gc9a01.ino, which is proven on this hardware.
// v2: the frame is not kept in RAM. pushBands() asks a callback for 20 lines at a
// time (RGB565, native byte order), swaps the bytes and sends them.
#pragma once
#include <Arduino.h>
#include <SPI.h>

// GC9A01 init table. Format: cmd, len, data...
// Bit 0x80 in len = wait 150 ms afterwards. 0x00 as cmd ends the table.
static const uint8_t GC9A01_INIT[] = {
  0xEF, 0, 0xEB, 1, 0x14, 0xFE, 0, 0xEF, 0, 0xEB, 1, 0x14,
  0x84, 1, 0x40, 0x85, 1, 0xFF, 0x86, 1, 0xFF, 0x87, 1, 0xFF,
  0x88, 1, 0x0A, 0x89, 1, 0x21, 0x8A, 1, 0x00, 0x8B, 1, 0x80,
  0x8C, 1, 0x01, 0x8D, 1, 0x01, 0x8E, 1, 0xFF, 0x8F, 1, 0xFF,
  0xB6, 2, 0x00, 0x00,
  0x36, 1, 0x48,                    // MADCTL: orientation + BGR (verified with quadrant test)
  0x3A, 1, 0x05,                    // 16 bit RGB565
  0x90, 4, 0x08, 0x08, 0x08, 0x08,
  0xBD, 1, 0x06, 0xBC, 1, 0x00, 0xFF, 3, 0x60, 0x01, 0x04,
  0xC3, 1, 0x13, 0xC4, 1, 0x13, 0xC9, 1, 0x22, 0xBE, 1, 0x11,
  0xE1, 2, 0x10, 0x0E, 0xDF, 3, 0x21, 0x0C, 0x02,
  0xF0, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,
  0xF1, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,
  0xF2, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,
  0xF3, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,
  0xED, 2, 0x1B, 0x0B, 0xAE, 1, 0x77, 0xCD, 1, 0x63,
  0x70, 9, 0x07, 0x07, 0x04, 0x0E, 0x0F, 0x09, 0x07, 0x08, 0x03,
  0xE8, 1, 0x34,
  0x62, 12, 0x18, 0x0D, 0x71, 0xED, 0x70, 0x70, 0x18, 0x0F, 0x71, 0xEF, 0x70, 0x70,
  0x63, 12, 0x18, 0x11, 0x71, 0xF1, 0x70, 0x70, 0x18, 0x13, 0x71, 0xF3, 0x70, 0x70,
  0x64, 7, 0x28, 0x29, 0xF1, 0x01, 0xF1, 0x00, 0x07,
  0x66, 10, 0x3C, 0x00, 0xCD, 0x67, 0x45, 0x45, 0x10, 0x00, 0x00, 0x00,
  0x67, 10, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x01, 0x54, 0x10, 0x32, 0x98,
  0x74, 7, 0x10, 0x85, 0x80, 0x00, 0x00, 0x4E, 0x00,
  0x98, 2, 0x3E, 0x07,
  0x35, 0,                          // tearing effect on
  0x21, 0,                          // inversion on (verified)
  0x11, 0x80,                       // sleep out + wait
  0x29, 0x80,                       // display on + wait
  0x00
};

// Fills `lines` lines starting at y0 into dst (lines * 240 pixels, native RGB565)
typedef void (*BandFn)(int y0, int lines, uint16_t* dst);

class RoundDisplay {
public:
    static constexpr int WIDTH = 240;
    static constexpr int HEIGHT = 240;
    static constexpr int BAND_LINES = 20;      // 240 is divisible by 20; must match UI_BAND in ui.h

    RoundDisplay(int sck, int mosi, int dc, int cs, int rst, uint32_t hz)
        : sck_(sck), mosi_(mosi), dc_(dc), cs_(cs), rst_(rst),
        spi_(hz, MSBFIRST, SPI_MODE0) {}

    // Configure pins, reset the panel and send the init table
    void begin() {
        pinMode(cs_, OUTPUT);  digitalWrite(cs_, HIGH);
        pinMode(dc_, OUTPUT);  digitalWrite(dc_, HIGH);
        pinMode(rst_, OUTPUT);
        SPI.begin(sck_, -1, mosi_, -1);   // no MISO, CS handled manually

        // Hardware reset pulse
        digitalWrite(rst_, HIGH); delay(10);
        digitalWrite(rst_, LOW);  delay(20);
        digitalWrite(rst_, HIGH); delay(150);

        // Walk through the init table
        const uint8_t* p = GC9A01_INIT;
        while (*p) {
            const uint8_t cmd = *p++;
            const uint8_t lenByte = *p++;
            const uint8_t len = lenByte & 0x7F;
            sendCmd(cmd, p, len);
            p += len;
            if (lenByte & 0x80) delay(150);
        }
    }

    // Draw a full frame band by band. The callback returns native-order RGB565;
    // the panel wants the high byte first, so each word is swapped before sending.
    void pushBands(BandFn fn) {
        setWindow(0, 0, WIDTH - 1, HEIGHT - 1);

        SPI.beginTransaction(spi_);
        digitalWrite(cs_, LOW);
        digitalWrite(dc_, LOW);
        SPI.write(0x2C);                  // memory write
        digitalWrite(dc_, HIGH);

        constexpr int N = WIDTH * BAND_LINES;
        for (int y = 0; y < HEIGHT; y += BAND_LINES) {
            fn(y, BAND_LINES, band_);
            for (int i = 0; i < N; i++) band_[i] = __builtin_bswap16(band_[i]);
            SPI.writeBytes(reinterpret_cast<const uint8_t*>(band_), N * 2);
        }

        digitalWrite(cs_, HIGH);
        SPI.endTransaction();
    }

private:
    int sck_, mosi_, dc_, cs_, rst_;
    SPISettings spi_;
    uint16_t band_[WIDTH * BAND_LINES];        // 9.6 KB band buffer (the only RAM used for the image)

    // One command byte (DC low) + optional data bytes (DC high)
    void sendCmd(uint8_t cmd, const uint8_t* data = nullptr, size_t len = 0) {
        SPI.beginTransaction(spi_);
        digitalWrite(cs_, LOW);
        digitalWrite(dc_, LOW);
        SPI.write(cmd);
        if (len) {
            digitalWrite(dc_, HIGH);
            SPI.writeBytes(data, len);
        }
        digitalWrite(cs_, HIGH);
        SPI.endTransaction();
    }

    // Drawing window, inclusive coordinates
    void setWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
        const uint8_t col[4] = { uint8_t(x0 >> 8), uint8_t(x0), uint8_t(x1 >> 8), uint8_t(x1) };
        const uint8_t row[4] = { uint8_t(y0 >> 8), uint8_t(y0), uint8_t(y1 >> 8), uint8_t(y1) };
        sendCmd(0x2A, col, 4);
        sendCmd(0x2B, row, 4);
    }
};
