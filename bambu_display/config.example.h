// Copia este archivo como config.h y rellena tus datos. config.h no se sube a GitHub.
// config.h - all user settings in one place
#pragma once
#include <Arduino.h>

// ---------- WiFi ----------
constexpr char WIFI_SSID[] = "";
constexpr char WIFI_PASS[] = "";
// Some ESP32-C3 Super Mini boards have a weak antenna design and fail to
// connect at full TX power. Set to true if WiFi never connects.
constexpr bool WIFI_LOW_TX_POWER = false;

// ---------- Printer (local MQTT broker) ----------
constexpr char     PRINTER_IP[] = "";
constexpr char     PRINTER_SN[] = "";
constexpr char     ACCESS_CODE[] = "";      // shown on the printer screen (network settings)
constexpr char     MQTT_USER[] = "bblp";
constexpr uint16_t MQTT_PORT = 8883;            // TLS
constexpr uint16_t MQTT_BUFFER = 24 * 1024;       // full "pushall" report can exceed 10 KB
constexpr uint32_t MQTT_RETRY_MS = 5000;            // wait between reconnect attempts

// ---------- Pins (ESP32-C3 Super Mini) ----------
constexpr int PIN_SCK = 4;    // display "SCL"
constexpr int PIN_MOSI = 6;    // display "SDA"
constexpr int PIN_DC = 3;
constexpr int PIN_CS = 7;
constexpr int PIN_RST = 10;
constexpr int PIN_BTN = 0;    // button to GND, internal pull-up

constexpr uint32_t SPI_HZ = 20000000;   // 20 MHz; test passed at 4 MHz, try 40 MHz later

// ---------- Behaviour ----------
constexpr uint32_t LONG_PRESS_MS = 1000;      // hold time for pause/resume
constexpr uint32_t CODE_CANCELLED = 50348044;  // 0x0300400C = "task canceled" (UNVERIFIED)
constexpr bool     ALERT_ON_HMS = false;      // HMS = avisos, no fallos: ya no disparan el triángulo 

// ---------- Standby / stale states ----------
constexpr uint32_t STANDBY_OFFLINE_MS = 10000;//2UL * 60 * 1000;    // printer unreachable this long -> screen off
constexpr uint32_t STANDBY_IDLE_MS    = 10UL * 60 * 1000;   // no print / alert this long -> screen off (0 = never)
constexpr uint32_t WAKE_HOLD_MS       = 30UL * 1000;        // stay awake this long after a button wake
constexpr uint32_t DONE_SHOW_MS       = 15000;//10UL * 60 * 1000;   // FINISH / FAILED shown this long, then "EN REPOSO"
