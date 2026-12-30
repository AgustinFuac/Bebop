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
constexpr uint16_t MQTT_BUFFER = 16 * 1024;       // longest report measured: 12458 bytes. Bigger ones are lost, see "mensaje mas largo" in the log
constexpr uint32_t MQTT_RETRY_MS = 5000;            // wait between reconnect attempts

// ---------- Pins (ESP32-C3 Super Mini) ----------
constexpr int PIN_SCK = 4;    // display "SCL"
constexpr int PIN_MOSI = 6;    // display "SDA"
constexpr int PIN_DC = 3;
constexpr int PIN_CS = 7;
constexpr int PIN_RST = 10;
constexpr int PIN_BTN = 0;    // HW-763 (TTP223) touch sensor I/O, active high

constexpr uint32_t SPI_HZ = 20000000;   // 20 MHz; test passed at 4 MHz, try 40 MHz later

// ---------- Behaviour ----------
constexpr uint32_t LONG_PRESS_MS = 1000;      // hold time for pause/resume
constexpr uint32_t CODE_CANCELLED = 50348044;  // 0x0300400C = "task canceled" (UNVERIFIED)
constexpr bool     ALERT_ON_HMS = false;      // HMS = avisos, no fallos: ya no disparan el triángulo 

// ---------- Droid (voice and web page) ----------
constexpr int  PIN_BUZZER   = 1;          // MH-FMD passive buzzer, low level trigger, powered from 3V3
constexpr int  VOICE_DUTY   = 512;        // volume: 512 = maximum, lower = quieter
constexpr char DROID_HOST[] = "droide";   // http://droide.local

// ---------- Standby clock ----------
constexpr char     CLOCK_TZ[]  = "CET-1CEST,M3.5.0,M10.5.0/3";  // Spain (mainland), automatic DST
constexpr char     CLOCK_NTP[] = "pool.ntp.org";

// ---------- Standby / stale states (standby = clock screen) ----------
constexpr uint32_t STANDBY_OFFLINE_MS = 10000;//2UL * 60 * 1000;    // printer unreachable this long -> clock
constexpr uint32_t STANDBY_IDLE_MS    = 60UL * 1000;   // no print / alert this long -> clock (0 = never)
constexpr uint32_t WAKE_HOLD_MS       = 30UL * 1000;        // stay awake this long after a button wake
constexpr uint32_t DONE_SHOW_MS       = 15000;//10UL * 60 * 1000;   // FINISH / FAILED shown this long, then "EN REPOSO"

// ---------- Standby clock ----------
// ---------- Bebop's mind (Gemini, free tier) ----------
constexpr char AI_MODEL[]       = "gemini-3.5-flash-lite";
constexpr char AI_MODEL_SPARE[] = "gemini-3.1-flash-lite";   // used when the first one fails or is out of quota
constexpr char AI_KEY[] = "";

// ---------- Phone app (bebop-app/): Bebop asks this mailbox for messages ----------
constexpr char REMOTE_URL[] = "";   // "https://bebop.TU-CUENTA.workers.dev/api/bebop", or empty without the app
constexpr char REMOTE_KEY[] = "";   // CLAVE_BEBOP
constexpr char THINK_URL[]  = "";   // ".../api/pensar": Cloudflare talks to Gemini. Empty = straight to Google
constexpr uint32_t REMOTE_MS = 6000;       // the app says "sin conexion" after 30 s of silence
