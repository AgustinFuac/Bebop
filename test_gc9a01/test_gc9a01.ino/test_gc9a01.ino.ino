// test_gc9a01.ino
// Minimal GC9A01 test WITHOUT any display library (only SPI.h).
// Goal: find out whether the problem is the library or the wiring.

#include <SPI.h>

// ---------- Pin mapping (ESP32-C3 Super Mini) ----------
constexpr int PIN_SCK  = 4;   // display pin "SCL"
constexpr int PIN_MOSI = 6;   // display pin "SDA"
constexpr int PIN_DC   = 3;   // data/command select
constexpr int PIN_CS   = 7;   // chip select (active low)
constexpr int PIN_RST  = 10;  // hardware reset (active low)

constexpr uint32_t SPI_HZ = 4000000;  // 4 MHz: deliberately slow
constexpr int W = 240;
constexpr int H = 240;

SPISettings spiCfg(SPI_HZ, MSBFIRST, SPI_MODE0);

// ---------- GC9A01 init sequence ----------
// Format: command, data length, data bytes...
// If bit 0x80 is set in the length byte -> wait 150 ms after the command.
// 0x00 as command marks the end of the table.
static const uint8_t INIT_SEQ[] = {
  0xEF, 0,
  0xEB, 1, 0x14,
  0xFE, 0,
  0xEF, 0,
  0xEB, 1, 0x14,
  0x84, 1, 0x40,
  0x85, 1, 0xFF,
  0x86, 1, 0xFF,
  0x87, 1, 0xFF,
  0x88, 1, 0x0A,
  0x89, 1, 0x21,
  0x8A, 1, 0x00,
  0x8B, 1, 0x80,
  0x8C, 1, 0x01,
  0x8D, 1, 0x01,
  0x8E, 1, 0xFF,
  0x8F, 1, 0xFF,
  0xB6, 2, 0x00, 0x00,              // display function control
  0x36, 1, 0x48,                    // MADCTL: orientation + BGR order
  0x3A, 1, 0x05,                    // pixel format: 16 bit RGB565
  0x90, 4, 0x08, 0x08, 0x08, 0x08,
  0xBD, 1, 0x06,
  0xBC, 1, 0x00,
  0xFF, 3, 0x60, 0x01, 0x04,
  0xC3, 1, 0x13,                    // power control 2
  0xC4, 1, 0x13,                    // power control 3
  0xC9, 1, 0x22,                    // power control 4
  0xBE, 1, 0x11,
  0xE1, 2, 0x10, 0x0E,
  0xDF, 3, 0x21, 0x0C, 0x02,
  0xF0, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,   // gamma
  0xF1, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,
  0xF2, 6, 0x45, 0x09, 0x08, 0x08, 0x26, 0x2A,
  0xF3, 6, 0x43, 0x70, 0x72, 0x36, 0x37, 0x6F,
  0xED, 2, 0x1B, 0x0B,
  0xAE, 1, 0x77,
  0xCD, 1, 0x63,
  0x70, 9, 0x07, 0x07, 0x04, 0x0E, 0x0F, 0x09, 0x07, 0x08, 0x03,
  0xE8, 1, 0x34,
  0x62, 12, 0x18, 0x0D, 0x71, 0xED, 0x70, 0x70, 0x18, 0x0F, 0x71, 0xEF, 0x70, 0x70,
  0x63, 12, 0x18, 0x11, 0x71, 0xF1, 0x70, 0x70, 0x18, 0x13, 0x71, 0xF3, 0x70, 0x70,
  0x64, 7, 0x28, 0x29, 0xF1, 0x01, 0xF1, 0x00, 0x07,
  0x66, 10, 0x3C, 0x00, 0xCD, 0x67, 0x45, 0x45, 0x10, 0x00, 0x00, 0x00,
  0x67, 10, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x01, 0x54, 0x10, 0x32, 0x98,
  0x74, 7, 0x10, 0x85, 0x80, 0x00, 0x00, 0x4E, 0x00,
  0x98, 2, 0x3E, 0x07,
  0x35, 0,                          // tearing effect line on
  0x21, 0,                          // display inversion ON (needed by most GC9A01 modules)
  0x11, 0x80,                       // sleep out + wait
  0x29, 0x80,                       // display on + wait
  0x00                              // end of table
};

// ---------- Low level SPI helpers ----------

// Send one command byte (DC low) plus optional data bytes (DC high)
void sendCmd(uint8_t cmd, const uint8_t* data = nullptr, size_t len = 0) {
  SPI.beginTransaction(spiCfg);
  digitalWrite(PIN_CS, LOW);
  digitalWrite(PIN_DC, LOW);           // command mode
  SPI.write(cmd);
  if (len > 0) {
    digitalWrite(PIN_DC, HIGH);        // data mode
    SPI.writeBytes(data, len);
  }
  digitalWrite(PIN_CS, HIGH);
  SPI.endTransaction();
}

// Hardware reset + run the init table
void initDisplay() {
  pinMode(PIN_CS, OUTPUT);
  digitalWrite(PIN_CS, HIGH);
  pinMode(PIN_DC, OUTPUT);
  digitalWrite(PIN_DC, HIGH);
  pinMode(PIN_RST, OUTPUT);

  // SCK, MISO (unused), MOSI, SS (handled manually)
  SPI.begin(PIN_SCK, -1, PIN_MOSI, -1);

  // Reset pulse
  digitalWrite(PIN_RST, HIGH);
  delay(10);
  digitalWrite(PIN_RST, LOW);
  delay(20);
  digitalWrite(PIN_RST, HIGH);
  delay(150);

  // Walk through the init table
  const uint8_t* p = INIT_SEQ;
  while (true) {
    uint8_t cmd = *p++;
    if (cmd == 0x00) break;            // end marker
    uint8_t lenByte = *p++;
    uint8_t len = lenByte & 0x7F;
    sendCmd(cmd, p, len);
    p += len;
    if (lenByte & 0x80) delay(150);
  }
}

// Define the drawing area (inclusive coordinates)
void setWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
  uint8_t col[4] = { uint8_t(x0 >> 8), uint8_t(x0), uint8_t(x1 >> 8), uint8_t(x1) };
  uint8_t row[4] = { uint8_t(y0 >> 8), uint8_t(y0), uint8_t(y1 >> 8), uint8_t(y1) };
  sendCmd(0x2A, col, 4);               // column address set
  sendCmd(0x2B, row, 4);               // row address set
}

// Fill a rectangle with one RGB565 color
void fillRect(int x, int y, int w, int h, uint16_t color) {
  static uint8_t line[W * 2];          // one line of pixels
  for (int i = 0; i < w; i++) {
    line[2 * i]     = color >> 8;      // high byte first
    line[2 * i + 1] = color & 0xFF;
  }
  setWindow(x, y, x + w - 1, y + h - 1);

  SPI.beginTransaction(spiCfg);
  digitalWrite(PIN_CS, LOW);
  digitalWrite(PIN_DC, LOW);
  SPI.write(0x2C);                     // memory write
  digitalWrite(PIN_DC, HIGH);
  for (int r = 0; r < h; r++) {
    SPI.writeBytes(line, w * 2);
  }
  digitalWrite(PIN_CS, HIGH);
  SPI.endTransaction();
}

// ---------- RGB565 colors ----------
constexpr uint16_t RED   = 0xF800;
constexpr uint16_t GREEN = 0x07E0;
constexpr uint16_t BLUE  = 0x001F;
constexpr uint16_t WHITE = 0xFFFF;
constexpr uint16_t BLACK = 0x0000;

// Show a full screen color and log it
void showColor(const char* name, uint16_t color) {
  Serial.printf("Pantalla: %s\n", name);
  fillRect(0, 0, W, H, color);
  delay(1500);
}

void setup() {
  Serial.begin(115200);
  // Wait up to 3 s for the USB CDC serial port to open
  while (!Serial && millis() < 3000) { delay(10); }

  Serial.println();
  Serial.println("=== ARRANQUE test_gc9a01 ===");
  Serial.printf("SCK=%d MOSI=%d DC=%d CS=%d RST=%d  SPI=%lu Hz\n",
                PIN_SCK, PIN_MOSI, PIN_DC, PIN_CS, PIN_RST, (unsigned long)SPI_HZ);

  initDisplay();
  Serial.println("Init GC9A01 enviado");
}

void loop() {
  showColor("ROJO", RED);
  showColor("VERDE", GREEN);
  showColor("AZUL", BLUE);
  showColor("BLANCO", WHITE);

  // Quadrants: checks orientation and color order at once
  Serial.println("Pantalla: CUADRANTES (arriba-izq ROJO, arriba-der VERDE, abajo-izq AZUL, abajo-der BLANCO)");
  fillRect(0,   0,   120, 120, RED);
  fillRect(120, 0,   120, 120, GREEN);
  fillRect(0,   120, 120, 120, BLUE);
  fillRect(120, 120, 120, 120, WHITE);
  delay(3000);

  showColor("NEGRO", BLACK);
}