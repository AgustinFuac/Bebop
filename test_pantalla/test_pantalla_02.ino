/*
  Prueba de pantalla GC9A01 1.28" 240x240 + ESP32-C3 Super Mini
  Libreria: LovyanGFX
  Placa: ESP32C3 Dev Module, USB CDC On Boot: Enabled

  Pantalla  VCC -> 3V3 | GND -> GND | SCL -> GPIO4 | SDA -> GPIO6
            CS  -> GPIO7 | DC -> GPIO3 | RST -> GPIO10 | BL -> 3V3 (si existe)
*/
#define LGFX_USE_V1
#include <LovyanGFX.hpp>

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_GC9A01 _panel;
  lgfx::Bus_SPI      _bus;
public:
  LGFX() {
    {
      auto cfg = _bus.config();
      cfg.spi_host = SPI2_HOST; cfg.spi_mode = 0;
      cfg.freq_write = 10000000; cfg.freq_read = 10000000;   // baja velocidad para descartar problemas de cable
      cfg.spi_3wire = true; cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = 4; cfg.pin_mosi = 6; cfg.pin_miso = -1; cfg.pin_dc = 3;
      _bus.config(cfg); _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs = 7; cfg.pin_rst = 10; cfg.pin_busy = -1;
      cfg.panel_width = 240; cfg.panel_height = 240;
      cfg.offset_x = 0; cfg.offset_y = 0;
      cfg.readable = false;
      cfg.invert = true;       // si los colores salen invertidos (negro<->blanco), pon false
      cfg.rgb_order = false;   // si rojo y azul salen cambiados, pon true
      cfg.bus_shared = false;
      _panel.config(cfg);
    }
    setPanel(&_panel);
  }
};

LGFX tft;

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("ARRANQUE (si ves esto repetido, la placa se reinicia)");
  tft.init();
  Serial.println("tft.init() OK");
  tft.setRotation(0);
}

void loop() {
  // 1) Pantallas de color: deben verse ROJO, VERDE, AZUL en ese orden
  uint32_t cols[] = { TFT_RED, TFT_GREEN, TFT_BLUE };
  const char* names[] = { "ROJO", "VERDE", "AZUL" };
  for (int i = 0; i < 3; i++) {
    Serial.printf("Dibujando %s\n", names[i]);
    tft.fillScreen(cols[i]);
    tft.setTextColor(TFT_WHITE, cols[i]);
    tft.setTextDatum(textdatum_t::middle_center);
    tft.setFont(&fonts::FreeSansBold18pt7b);
    tft.drawString(names[i], 120, 120);
    delay(1200);
  }

  // 2) Mini demo del diseno final: anillo, porcentaje y triangulo
  for (int p = 0; p <= 100; p += 4) {
    tft.fillScreen(TFT_BLACK);
    tft.fillArc(120, 120, 104, 118, 0, 360, tft.color565(38, 38, 38));
    if (p > 0) {
      float a1 = 270 + 3.6f * p;
      if (a1 <= 360) tft.fillArc(120, 120, 104, 118, 270, a1, tft.color565(0, 210, 90));
      else { tft.fillArc(120, 120, 104, 118, 270, 360, tft.color565(0, 210, 90));
             tft.fillArc(120, 120, 104, 118, 0, a1 - 360, tft.color565(0, 210, 90)); }
    }
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setFont(&fonts::FreeSansBold24pt7b);
    tft.drawString(String(p) + "%", 120, 120);
    delay(60);
  }
  delay(800);

  tft.fillScreen(TFT_BLACK);
  tft.fillArc(120, 120, 104, 118, 0, 360, tft.color565(235, 40, 40));
  tft.fillTriangle(120, 50, 74, 130, 166, 130, tft.color565(255, 200, 0));
  tft.fillRoundRect(115, 76, 10, 32, 4, TFT_BLACK);
  tft.fillCircle(120, 119, 6, TFT_BLACK);
  tft.setFont(&fonts::FreeSansBold9pt7b);
  tft.setTextColor(tft.color565(255, 200, 0), TFT_BLACK);
  tft.drawString("REVISAR IMPRESORA", 120, 160);
  delay(2500);
}
