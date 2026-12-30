// bambu_display.ino
// Desk monitor for a Bambu Lab X1C: ESP32-C3 Super Mini + GC9A01 round TFT.
// Data comes from the printer's local MQTT broker (TLS, port 8883).
// NOTE: no templates and no default arguments here, because the Arduino IDE
// generates function prototypes automatically and those break on both.

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <LovyanGFX.hpp>      // only used for its off-screen sprite (shapes + fonts)

#include "config.h"
#include "round_display.h"

// ============================================================
// Display and colors
// ============================================================
RoundDisplay lcd(PIN_SCK, PIN_MOSI, PIN_DC, PIN_CS, PIN_RST, SPI_HZ);
LGFX_Sprite canvas;           // 240x240 frame buffer, RGB332 (57.6 KB)

constexpr int CX = 120, CY = 120;
constexpr int RING_IN = 104, RING_OUT = 118;

// uint32_t = RGB888 for LovyanGFX (plain int would be read as RGB565)
constexpr uint32_t C_BG     = 0x000000;
constexpr uint32_t C_TEXT   = 0xFFFFFF;
constexpr uint32_t C_DIM    = 0x9090A0;
constexpr uint32_t C_TRACK  = 0x303040;
constexpr uint32_t C_GREEN  = 0x00E040;
constexpr uint32_t C_YELLOW = 0xFFD000;
constexpr uint32_t C_BLUE   = 0x2080FF;
constexpr uint32_t C_RED    = 0xFF2020;
constexpr uint32_t C_GRAY   = 0x606060;

// ============================================================
// Printer state (last known value of every field)
// ============================================================
struct PrinterState {
  char     gcodeState[16] = "";
  char     jobName[64]    = "";
  int      percent        = 0;
  int      remainingMin   = 0;
  int      layer          = 0;
  int      totalLayers    = 0;
  int      nozzle         = 0;   // rounded to whole degrees
  int      bed            = 0;
  uint32_t printError     = 0;
  uint32_t mcErrorCode    = 0;
  int      hmsCount       = 0;
};
PrinterState st;

// ============================================================
// Connection
// ============================================================
WiFiClientSecure net;
PubSubClient     mqtt(net);
JsonDocument     filter;          // keeps only the fields we use
char     topicReport[64];
char     topicRequest[64];
uint32_t seqId       = 0;
uint32_t lastMqttTry = 0;

enum class Link { WIFI, MQTT, OK };
Link lastLink = Link::WIFI;

// ============================================================
// UI flags
// ============================================================
bool     dirty        = true;     // redraw needed
uint32_t lastDraw     = 0;
char     toastMsg[24] = "";
uint32_t toastUntil   = 0;
constexpr uint32_t MIN_FRAME_MS = 200;

// Standby and stale-state tracking
uint32_t stateSince     = 0;      // when gcode_state last changed
bool     standby        = false;  // panel in sleep
uint32_t offlineSince   = 0;      // 0 = link is OK
uint32_t quietSince     = 0;      // last time something was happening
uint32_t holdAwakeUntil = 0;      // no standby until then (after a button wake)
bool     prevLinkOk     = false;
bool     wasDone        = false;  // FINISH/FAILED already expired?

// ------------------------------------------------------------
// Small helpers
// ------------------------------------------------------------
bool stateIs(const char* s) { return strcmp(st.gcodeState, s) == 0; }

bool isCancelled() {
  return st.printError == CODE_CANCELLED || st.mcErrorCode == CODE_CANCELLED;
}

// Warning screen: error codes or HMS entries (cancel is ignored).
// FAILED alone is NOT an alert: it also means "cancelled / not acknowledged yet".
bool hasAlert() {
  if (ALERT_ON_HMS && st.hmsCount > 0) return true;
  if (isCancelled()) return false;
  //return stateIs("FAILED") || st.printError != 0 || st.mcErrorCode != 0;
  return st.printError != 0 || st.mcErrorCode != 0;
}

void showToast(const char* msg) {
  strlcpy(toastMsg, msg, sizeof(toastMsg));
  toastUntil = millis() + 2000;
  dirty = true;
}

// FINISH / FAILED are shown only for DONE_SHOW_MS, then treated as idle
bool doneExpired() {
  return (stateIs("FINISH") || stateIs("FAILED")) && millis() - stateSince > DONE_SHOW_MS;
}

bool printActive() {
  return stateIs("RUNNING") || stateIs("PREPARE") || stateIs("PAUSE");
}

void wakeUp() {
  if (!standby) return;
  standby = false;
  lcd.wake();
  dirty = true;
  Serial.println("Standby: despertando");
}

// Screen off when the printer is unreachable (powered off) or nothing happens for a while
void updateStandby() {
  const uint32_t now = millis();
  const bool linkOk = (lastLink == Link::OK);

  if (linkOk) offlineSince = 0;
  else if (!offlineSince) offlineSince = now;
  if (linkOk && !prevLinkOk) quietSince = now;      // printer just came back
  prevLinkOk = linkOk;
  if (printActive() || hasAlert()) quietSince = now;

  bool want = false;
  if (offlineSince && now - offlineSince > STANDBY_OFFLINE_MS) want = true;
  if (STANDBY_IDLE_MS && linkOk && now - quietSince > STANDBY_IDLE_MS) want = true;
  if (now < holdAwakeUntil) want = false;

  if (want && !standby) {
    standby = true;
    lcd.sleep();
    Serial.println("Standby: pantalla apagada");
  } else if (!want && standby) {
    wakeUp();
  }
}

void formatTime(char* out, size_t n, int min) {
  if (min <= 0)      snprintf(out, n, "--");
  else if (min < 60) snprintf(out, n, "%d min", min);
  else               snprintf(out, n, "%dh %02dm", min / 60, min % 60);
}

// ============================================================
// Drawing
// ============================================================

// Centered text, truncated with "..." if wider than maxW (always pass maxW)
void drawText(const char* s, int y, const lgfx::IFont* font, uint32_t color, int maxW) {
  canvas.setFont(font);
  canvas.setTextColor(color);
  canvas.setTextDatum(textdatum_t::middle_center);

  String out = s;
  if (canvas.textWidth(out.c_str()) > maxW) {
    while (out.length() && canvas.textWidth((out + "...").c_str()) > maxW) {
      out.remove(out.length() - 1);
    }
    out += "...";
  }
  canvas.drawString(out.c_str(), CX, y);
}

// Outer ring: dark track + progress arc starting at 12 o'clock, clockwise.
// LovyanGFX angles: 0 deg = 3 o'clock, clockwise -> 270 deg = top.
void drawRing(float frac, uint32_t color) {
  frac = constrain(frac, 0.0f, 1.0f);
  canvas.fillCircle(CX, CY, RING_OUT, frac >= 0.999f ? color : C_TRACK);

  if (frac > 0.0f && frac < 0.999f) {
    const float end = 270.0f + 360.0f * frac;
    if (end <= 360.0f) {
      canvas.fillArc(CX, CY, RING_IN, RING_OUT, 270.0f, end, color);
    } else {                          // split at 0 deg to avoid wrap-around
      canvas.fillArc(CX, CY, RING_IN, RING_OUT, 270.0f, 360.0f, color);
      canvas.fillArc(CX, CY, RING_IN, RING_OUT, 0.0f, end - 360.0f, color);
    }
  }
  canvas.fillCircle(CX, CY, RING_IN - 1, C_BG);   // hollow center
}

void drawTemps(int y) {
  char line[32];
  snprintf(line, sizeof(line), "N %d   B %d", st.nozzle, st.bed);
  drawText(line, y, &fonts::FreeSans9pt7b, C_DIM, 160);
}

void drawOffline() {
  drawRing(1.0f, C_GRAY);
  drawText("SIN CONEXION", 108, &fonts::FreeSansBold12pt7b, C_TEXT, 200);
  drawText(lastLink == Link::WIFI ? "Buscando WiFi..." : "Conectando MQTT...",
           138, &fonts::FreeSans9pt7b, C_DIM, 200);
}

void drawAlert() {
  drawRing(1.0f, C_RED);
  // Yellow warning triangle with exclamation mark
  canvas.fillTriangle(CX, 48, CX - 50, 135, CX + 50, 135, C_YELLOW);
  canvas.fillRoundRect(CX - 5, 72, 10, 38, 4, C_BG);
  canvas.fillCircle(CX, 122, 6, C_BG);
  drawText("REVISAR",   158, &fonts::FreeSansBold12pt7b, C_TEXT, 200);
  drawText("IMPRESORA", 184, &fonts::FreeSansBold12pt7b, C_TEXT, 150);
}

void drawStatus() {
  char line[32];

  // --- Active print: full layout ---
  if (stateIs("RUNNING") || stateIs("PREPARE") || stateIs("PAUSE")) {
    const bool paused = stateIs("PAUSE");
    const uint32_t color = paused ? C_YELLOW : C_GREEN;
    const char* label = paused ? "PAUSA" : stateIs("PREPARE") ? "PREPARANDO" : "IMPRIMIENDO";

    drawRing(st.percent / 100.0f, color);
    drawText(st.jobName, 64, &fonts::FreeSans9pt7b, C_DIM, 150);
    drawText(label, 88, &fonts::FreeSansBold9pt7b, color, 200);

    snprintf(line, sizeof(line), "%d%%", st.percent);
    drawText(line, 122, &fonts::FreeSansBold24pt7b, C_TEXT, 200);

    formatTime(line, sizeof(line), st.remainingMin);
    drawText(line, 156, &fonts::FreeSansBold12pt7b, C_TEXT, 200);

    drawTemps(180);

    snprintf(line, sizeof(line), "Capa %d/%d", st.layer, st.totalLayers);
    drawText(line, 202, &fonts::FreeSans9pt7b, C_DIM, 120);
    return;
  }

  // --- Finished (shown for DONE_SHOW_MS, then falls through to idle) ---
  if (stateIs("FINISH") && !doneExpired()) {
    drawRing(1.0f, C_BLUE);
    drawText(st.jobName, 80, &fonts::FreeSans9pt7b, C_DIM, 170);
    drawText("TERMINADO", 112, &fonts::FreeSansBold12pt7b, C_BLUE, 200);
    drawTemps(148);
    return;
  }

  // --- Cancelled (FAILED with the cancel code; real errors go to drawAlert) ---
  if (stateIs("FAILED") && !doneExpired()) {
    drawRing(0.0f, C_BLUE);
    drawText(st.jobName, 80, &fonts::FreeSans9pt7b, C_DIM, 170);
    drawText("CANCELADO", 112, &fonts::FreeSansBold12pt7b, C_TEXT, 200);
    drawTemps(148);
    return;
  }

  // --- Connected, but no report yet ---
  if (st.gcodeState[0] == '\0') {
    drawRing(0.0f, C_BLUE);
    drawText("ESPERANDO DATOS", 120, &fonts::FreeSansBold9pt7b, C_DIM, 200);
    return;
  }

  // --- IDLE or any other state ---
  drawRing(1.0f, C_BLUE);
  drawText("EN REPOSO", 108, &fonts::FreeSansBold12pt7b, C_TEXT, 200);
  drawTemps(140);
}

void drawToast() {
  canvas.fillRoundRect(30, 98, 180, 44, 12, C_TRACK);
  drawText(toastMsg, 120, &fonts::FreeSansBold12pt7b, C_TEXT, 170);
}

// Render the whole frame in RAM, then send it in one go (no flicker)
void drawScreen() {
  canvas.fillScreen(C_BG);
  if (lastLink != Link::OK) drawOffline();
  else if (hasAlert())      drawAlert();
  else                      drawStatus();
  if (toastUntil) drawToast();
  lcd.pushFrame332(static_cast<const uint8_t*>(canvas.getBuffer()));
}

// ============================================================
// MQTT: parsing (plain functions, no templates)
// ============================================================

// Copies a JSON string into a fixed buffer, if the value is a string
void copyStr(char* dst, size_t n, JsonVariantConst v) {
  if (v.is<const char*>()) strlcpy(dst, v.as<const char*>(), n);
}

// Reads an integer or float value, if present
void readInt(int& dst, JsonVariantConst v) {
  if (v.is<float>()) dst = lroundf(v.as<float>());
}

// Error codes may arrive as number or as decimal string
void readCode(uint32_t& dst, JsonVariantConst v) {
  if (v.is<const char*>())   dst = strtoul(v.as<const char*>(), nullptr, 10);
  else if (v.is<uint32_t>()) dst = v.as<uint32_t>();
}

// Reports are partial: only fields present in the message are updated
void applyReport(JsonObjectConst p) {
  copyStr(st.gcodeState, sizeof(st.gcodeState), p["gcode_state"]);
  copyStr(st.jobName,    sizeof(st.jobName),    p["subtask_name"]);
  readInt(st.percent,      p["mc_percent"]);
  readInt(st.remainingMin, p["mc_remaining_time"]);
  readInt(st.layer,        p["layer_num"]);
  readInt(st.totalLayers,  p["total_layer_num"]);
  readInt(st.nozzle,       p["nozzle_temper"]);
  readInt(st.bed,          p["bed_temper"]);
  readCode(st.printError,  p["print_error"]);
  readCode(st.mcErrorCode, p["mc_print_error_code"]);
  if (p["hms"].is<JsonArrayConst>()) st.hmsCount = p["hms"].as<JsonArrayConst>().size();
}

void logState() {
  Serial.printf("[%s] %d%%  capa %d/%d  N%d B%d  err=%lu/%lu  hms=%d  '%s'\n",
                st.gcodeState, st.percent, st.layer, st.totalLayers, st.nozzle, st.bed,
                (unsigned long)st.printError, (unsigned long)st.mcErrorCode,
                st.hmsCount, st.jobName);
}

void onMqttMessage(char* topic, byte* payload, unsigned int len) {
  JsonDocument doc;
  DeserializationError err =
      deserializeJson(doc, payload, len, DeserializationOption::Filter(filter));
  if (err) {
    Serial.printf("JSON error: %s (%u bytes)\n", err.c_str(), len);
    return;
  }

  JsonObjectConst p = doc["print"].as<JsonObjectConst>();
  if (p.isNull()) return;

  const PrinterState before = st;
  applyReport(p);
  if (strcmp(before.gcodeState, st.gcodeState) != 0) stateSince = millis();
  // Plain struct: memcmp detects whether anything changed
  if (memcmp(&before, &st, sizeof(st)) != 0) {
    dirty = true;
    logState();
  }
}

// ============================================================
// MQTT: connection and commands
// ============================================================
void requestPushall() {
  char msg[96];
  snprintf(msg, sizeof(msg),
           "{\"pushing\":{\"sequence_id\":\"%lu\",\"command\":\"pushall\"}}",
           (unsigned long)++seqId);
  mqtt.publish(topicRequest, msg);
}

void sendPrintCommand(const char* cmd) {
  char msg[128];
  snprintf(msg, sizeof(msg),
           "{\"print\":{\"sequence_id\":\"%lu\",\"command\":\"%s\",\"param\":\"\"}}",
           (unsigned long)++seqId, cmd);
  const bool ok = mqtt.publish(topicRequest, msg);
  Serial.printf("Comando '%s': %s\n", cmd, ok ? "enviado" : "ERROR al publicar");
}

void connectMqtt() {
  char clientId[32];
  snprintf(clientId, sizeof(clientId), "deskmon-%06lX",
           (unsigned long)(ESP.getEfuseMac() & 0xFFFFFF));

  Serial.printf("MQTT: conectando a %s:%u ...\n", PRINTER_IP, MQTT_PORT);
  if (!mqtt.connect(clientId, MQTT_USER, ACCESS_CODE)) {
    // rc 4/5 = wrong access code, -2 = TCP/TLS failed (IP, LAN, too many clients)
    Serial.printf("MQTT: fallo, rc=%d\n", mqtt.state());
    return;
  }
  mqtt.subscribe(topicReport);
  requestPushall();
  Serial.printf("MQTT: conectado. Heap libre %u, bloque max %u\n",
                ESP.getFreeHeap(), ESP.getMaxAllocHeap());
}

void handleConnection() {
  if (WiFi.status() != WL_CONNECTED) return;      // auto-reconnect handles WiFi
  if (mqtt.connected()) { mqtt.loop(); return; }
  if (lastMqttTry && millis() - lastMqttTry < MQTT_RETRY_MS) return;
  lastMqttTry = millis();
  connectMqtt();
}

// Redraw when WiFi/MQTT status changes
void updateLink() {
  Link now = (WiFi.status() != WL_CONNECTED) ? Link::WIFI
           : (!mqtt.connected())             ? Link::MQTT
           :                                   Link::OK;
  if (now != lastLink) {
    lastLink = now;
    dirty = true;
    Serial.printf("Enlace: %s\n", now == Link::OK ? "OK" : now == Link::MQTT ? "sin MQTT" : "sin WiFi");
  }
}

// ============================================================
// Button: short = refresh, long = pause / resume, any press wakes the screen
// ============================================================
void onLongPress() {
  if (lastLink != Link::OK)  { showToast("SIN CONEXION");  return; }
  if (stateIs("RUNNING"))    { sendPrintCommand("pause");  showToast("PAUSANDO..."); }
  else if (stateIs("PAUSE")) { sendPrintCommand("resume"); showToast("REANUDANDO..."); }
  else                       { showToast("SIN IMPRESION"); }
}

// Short press = refresh (asks the printer for a full report).
// Long press (1 s) = pause / resume, as before.
void onShortPress() {
  if (lastLink != Link::OK) { showToast("SIN CONEXION"); return; }
  requestPushall();
  showToast("REFRESCANDO...");
}

void handleButton() {
  static bool     down     = false;
  static bool     longDone = false;
  static bool     consumed = false;     // this press was only used to wake the screen
  static uint32_t since    = 0;

  const bool pressed = digitalRead(PIN_BTN) == LOW;

  if (pressed && !down) {                       // button just pressed
    down = true;
    longDone = false;
    since = millis();
    consumed = standby;
    if (standby) {
      holdAwakeUntil = millis() + WAKE_HOLD_MS;
      wakeUp();
    }
  }
  if (pressed && down && !consumed && !longDone && millis() - since >= LONG_PRESS_MS) {
    longDone = true;                            // long press fires while still held
    onLongPress();
  }
  if (!pressed && down) {                       // button released
    down = false;
    if (!longDone && !consumed) onShortPress(); // released before 1 s = short press
  }
}

// ============================================================
// Setup / loop
// ============================================================
void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 2000) delay(10);   // USB CDC: wait briefly
  Serial.println("\n=== bambu_display ===");

  pinMode(PIN_BTN, INPUT_PULLUP);
  stateSince = quietSince = millis();

  // Display first: allocate the frame buffer while RAM is still unfragmented
  lcd.begin();
  canvas.setPsram(false);
  canvas.setColorDepth(8);                        // RGB332
  if (!canvas.createSprite(RoundDisplay::WIDTH, RoundDisplay::HEIGHT)) {
    Serial.println("ERROR: sin memoria para el frame buffer");
    while (true) delay(1000);
  }
  drawScreen();                                   // shows "SIN CONEXION" immediately

  // JSON filter: only these fields of "print" are kept in memory
  const char* fields[] = { "gcode_state", "subtask_name", "mc_percent", "mc_remaining_time",
                           "layer_num", "total_layer_num", "nozzle_temper", "bed_temper",
                           "print_error", "mc_print_error_code", "hms" };
  for (const char* f : fields) filter["print"][f] = true;

  snprintf(topicReport,  sizeof(topicReport),  "device/%s/report",  PRINTER_SN);
  snprintf(topicRequest, sizeof(topicRequest), "device/%s/request", PRINTER_SN);

  net.setInsecure();                              // printer uses a self-signed certificate
  mqtt.setServer(PRINTER_IP, MQTT_PORT);
  mqtt.setCallback(onMqttMessage);
  if (!mqtt.setBufferSize(MQTT_BUFFER)) Serial.println("ERROR: no cabe el buffer MQTT");

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  if (WIFI_LOW_TX_POWER) WiFi.setTxPower(WIFI_POWER_8_5dBm);

  Serial.printf("Heap libre %u, bloque max %u\n", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
}

void loop() {
  handleConnection();
  handleButton();
  updateLink();
  updateStandby();

  // FINISH / FAILED just expired -> redraw as idle
  const bool doneNow = doneExpired();
  if (doneNow != wasDone) { wasDone = doneNow; dirty = true; }

  // Toast expired -> redraw without it
  if (toastUntil && millis() > toastUntil) { toastUntil = 0; dirty = true; }

  // Limit frame rate; only redraw when something changed (never while in standby)
  if (dirty && !standby && millis() - lastDraw >= MIN_FRAME_MS) {
    dirty = false;
    lastDraw = millis();
    drawScreen();
  }
  delay(2);
}
