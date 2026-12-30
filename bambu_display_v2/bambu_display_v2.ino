// bambu_display_v2.ino  (v2: own layouts, no LovyanGFX)
// Desk monitor for a Bambu Lab X1C: ESP32-C3 Super Mini + GC9A01 round TFT.
// Data comes from the printer's local MQTT broker (TLS, port 8883).
// NOTE: no templates and no default arguments here, because the Arduino IDE
// generates function prototypes automatically and those break on both.
// Layouts and drawing live in ui.h; the graphics in src/assets_*.h (generated).

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

#include "config.h"
#include "round_display.h"
#include "ui.h"
#include "clock.h"
#include "droid.h"

// ============================================================
// Display
// ============================================================
// Twice SPI_HZ (config.h): a frame is sent in half the time. Garbled picture? Go back to SPI_HZ
RoundDisplay lcd(PIN_SCK, PIN_MOSI, PIN_DC, PIN_CS, PIN_RST, 2 * SPI_HZ);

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
  bool     lightOn        = false;  // chamber light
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
int      framesLogged = 0;        // log the first frame times to the Serial Monitor

// Standby and stale-state tracking
uint32_t stateSince     = 0;      // when gcode_state last changed
volatile bool standby   = false;  // clock on screen (drawn by clockTask)
SemaphoreHandle_t lcdLock;        // the display is shared by loop() and clockTask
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

// Warning triangle: error codes or HMS entries (cancel is ignored).
// FAILED alone is NOT an alert: it also means "cancelled / not acknowledged yet".
bool hasAlert() {
  if (ALERT_ON_HMS && st.hmsCount > 0) return true;
  if (isCancelled()) return false;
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

bool printerBusy() {
  return lastLink == Link::OK && (printActive() || hasAlert());
}

void wakeUp() {
  if (!standby) return;
  g_quote.on = false;                             // a subtitle goes on over the printer screen
  standby = false;
  dirty = true;
  Serial.println("Standby: despertando");
}

// Clock when the printer is unreachable (powered off) or nothing happens for a while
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
  // Words from Bebop bring the clock up, unless the printer screen is needed: then they go over it
  if (quotePending() && !printerBusy()) want = true;

  if (want && !standby) {
    standby = true;
    Serial.println("Standby: reloj");
  } else if (!want && standby) {
    wakeUp();
  }
}

// Phrase and subtitle being taken from their queues (only while holding lcdLock)
static QuoteMsg q;
static char said[sizeof(BrainReply::text)];

// Own task: connecting to a printer that is off blocks loop() for seconds
void clockTask(void*) {
  uint32_t frames[5] = {}, spent[5] = {}, stepped[5] = {};   // cost of every phase of a phrase; 4 = clock alone
  clockInit();
  for (;;) {
    if (standby) {
      xSemaphoreTake(lcdLock, portMAX_DELAY);
      if (standby) {                              // may have changed while waiting
        struct tm t;
        const bool ok = getLocalTime(&t, 0);      // false until the first NTP answer
        // Both leave their queue once they are on: see quotePending. The subtitle is looked at
        // first, so its phrase (sent before it) is never missed; it waits until the phrase ends
        const bool hasSaid = xQueuePeek(g_subQueue, said, 0) == pdTRUE;
        if (xQueuePeek(g_quoteQueue, &q, 0) == pdTRUE) {
          g_sub.on = false;
          quoteStart(q.text, q.author, millis());
          xQueueReceive(g_quoteQueue, &q, 0);
        } else if (hasSaid && !g_quote.on) {
          subStart(said, millis());
          xQueueReceive(g_subQueue, said, 0);
        }
        const uint32_t t0 = millis();
        const bool was = g_quote.on;
        clockStep(ok ? t.tm_hour : -1, ok ? t.tm_min : 0, t0);
        const int phase = g_quote.on ? g_quote.phase : 4;
        stepped[phase] += millis() - t0;
        lcd.pushBands(clockRenderBand);
        spent[phase] += millis() - t0;
        ++frames[phase];
        if (was && !g_quote.on) {
          Serial.print("Frase, ms por fotograma (calculo/total):");
          for (int i = 0; i < 5; ++i)
            if (frames[i]) Serial.printf(" %d:%lu/%lu", i, (unsigned long)(stepped[i] / frames[i]), (unsigned long)(spent[i] / frames[i]));
          Serial.println();
          memset(frames, 0, sizeof(frames));  memset(spent, 0, sizeof(spent));  memset(stepped, 0, sizeof(stepped));
        }
      }
      xSemaphoreGive(lcdLock);
    }
    delay(5);
  }
}

// ============================================================
// Drawing (layouts are in ui.h)
// ============================================================
int pickScreen() {
  if (lastLink == Link::WIFI)          return UI_NO_WIFI;
  if (lastLink == Link::MQTT)          return UI_NO_MQTT;
  if (st.gcodeState[0] == '\0')        return UI_WAITING;
  if (stateIs("RUNNING"))              return UI_PRINT;
  if (stateIs("PAUSE"))                return UI_PAUSE;
  if (stateIs("PREPARE"))              return UI_PREPARE;
  if (stateIs("FINISH") && !doneExpired()) return UI_FINISH;
  if (stateIs("FAILED") && !doneExpired()) return UI_CANCEL;
  return UI_IDLE;
}

// Printer screen with what Bebop is saying over its lower half
void printRenderBand(int y0, int lines, uint16_t* dst) {
  uiRenderBand(y0, lines, dst);
  subPlate(y0, lines, dst);
  subRenderBand(y0, lines, dst);
}

// Subtitle while the printer screen is up (clockTask does it on the clock). No fading:
// that screen is only redrawn when the text changes
void updatePrintSubtitle() {
  static bool     was   = false;
  static uint32_t shown = 0;
  if (standby) { was = false; return; }
  xSemaphoreTake(lcdLock, portMAX_DELAY);
  const uint32_t now = millis();
  if (xQueueReceive(g_subQueue, said, 0) == pdTRUE) {
    subStart(said, now);
  } else if (!g_sub.on && xQueueReceive(g_quoteQueue, &q, 0) == pdTRUE) {
    snprintf(said, sizeof(said), "\"%s\" %s", q.text, q.author);   // no dust here: the phrase as text
    subStart(said, now);
  }
  subStep(now);
  if (g_sub.on) g_sub.alpha = 255;
  if (g_sub.on != was || (g_sub.on && g_sub.start != shown)) dirty = true;
  was = g_sub.on;
  shown = g_sub.start;
  xSemaphoreGive(lcdLock);
}

void drawScreen() {
  UiData d;
  memset(&d, 0, sizeof(d));
  d.screen       = pickScreen();
  d.percent      = st.percent;
  d.remainingMin = st.remainingMin;
  d.layer        = st.layer;
  d.nozzle       = st.nozzle;
  d.bed          = st.bed;
  strlcpy(d.job, st.jobName, sizeof(d.job));
  d.alert        = (lastLink == Link::OK) && hasAlert();      // triangle on top of the screen
  if (toastUntil) strlcpy(d.toast, toastMsg, sizeof(d.toast));

  const uint32_t t0 = millis();
  xSemaphoreTake(lcdLock, portMAX_DELAY);
  uiBuild(d);
  lcd.pushBands(printRenderBand);
  xSemaphoreGive(lcdLock);
  if (framesLogged < 5) {
    framesLogged++;
    Serial.printf("Frame %d: %lu ms\n", framesLogged, (unsigned long)(millis() - t0));
  }
}

// What Bebop knows about the world, for brain.h (called from webTask)
void droidContext(char* out, size_t n) {
  char when[40] = "hora desconocida";
  struct tm t;
  if (getLocalTime(&t, 0)) strftime(when, sizeof(when), "%H:%M del %d/%m/%Y", &t);

  char printer[160] = "apagada o sin conexion";
  if (lastLink == Link::OK && st.gcodeState[0]) {
    const char* what = hasAlert() ? "con un error" : stateIs("RUNNING") ? "imprimiendo" : stateIs("PAUSE") ? "en pausa"
                     : stateIs("PREPARE") ? "preparandose" : stateIs("FAILED") ? "ultima impresion cancelada o fallida"
                     : stateIs("FINISH") ? "en reposo, ultima impresion terminada" : "en reposo";
    char job[64];
    brainCopy(job, st.jobName, sizeof(job));
    if (printActive())
      snprintf(printer, sizeof(printer), "%s '%s', %d%%, quedan %d min, boquilla %d C, cama %d C",
               what, job, st.percent, st.remainingMin, st.nozzle, st.bed);
    else
      snprintf(printer, sizeof(printer), "%s ('%s'), boquilla %d C, cama %d C", what, job, st.nozzle, st.bed);
  }
  snprintf(out, n, "Hora actual: %s. Impresora: %s.", when, printer);
}

bool droidPrinterLinked() { return lastLink == Link::OK; }

// State for the phone app (see bebop-app/LEEME.md), called from webTask
void droidStatus(JsonObject o) {
  const bool known = lastLink == Link::OK && st.gcodeState[0];
  o["estado"] = !known ? "Sin impresora" : hasAlert() ? "error" : stateIs("RUNNING") || stateIs("PREPARE") ? "printing"
              : stateIs("PAUSE") ? "paused" : stateIs("FINISH") && !doneExpired() ? "finished" : "idle";
  if (!known) return;
  char job[64];
  brainCopy(job, st.jobName, sizeof(job));
  o["porcentaje"] = st.percent;
  o["minutos"] = st.remainingMin;
  o["archivo"] = job;                              // char[]: ArduinoJson keeps its own copy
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
  for (JsonObjectConst l : p["lights_report"].as<JsonArrayConst>())
    if (l["node"] == "chamber_light") st.lightOn = (l["mode"] != "off");
}

void logState() {
  Serial.printf("[%s] %d%%  capa %d/%d  N%d B%d  err=%lu/%lu  hms=%d  '%s'\n",
                st.gcodeState, st.percent, st.layer, st.totalLayers, st.nozzle, st.bed,
                (unsigned long)st.printError, (unsigned long)st.mcErrorCode,
                st.hmsCount, st.jobName);
}

void onMqttMessage(char* topic, byte* payload, unsigned int len) {
  static unsigned int longest = 0;                // to check MQTT_BUFFER against reality
  if (len > longest) { longest = len; Serial.printf("MQTT: mensaje mas largo %u de %u bytes\n", len, MQTT_BUFFER); }
  JsonDocument doc;
  DeserializationError err =
      deserializeJson(doc, payload, len, DeserializationOption::Filter(filter));
  if (err) {
    Serial.printf("JSON error: %s (%u bytes)\n", err.c_str(), len);
    return;
  }

  if (doc["system"]["result"].is<const char*>())      // answer to the light command
    Serial.printf("Luz, respuesta: %s %s\n", doc["system"]["result"].as<const char*>(), doc["system"]["reason"] | "");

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

// Chamber light. Call from loop() only: PubSubClient is not thread-safe.
// The new state comes back in lights_report, so a refused command leaves lightOn as it was.
bool setLight(bool on) {
  char msg[192];
  snprintf(msg, sizeof(msg),
           "{\"system\":{\"sequence_id\":\"%lu\",\"command\":\"ledctrl\",\"led_node\":\"chamber_light\",\"led_mode\":\"%s\","
           "\"led_on_time\":500,\"led_off_time\":500,\"loop_times\":0,\"interval_time\":0}}",
           (unsigned long)++seqId, on ? "on" : "off");
  const bool ok = mqtt.publish(topicRequest, msg);
  Serial.printf("Comando luz %s: %s\n", on ? "on" : "off", ok ? "enviado" : "ERROR al publicar");
  return ok;
}

// Light asked from webTask (chat): loop() does the publishing
static QueueHandle_t lightAsk, lightDone;
bool droidLight(bool on) {
  bool ok = false;
  xQueueReset(lightDone);
  xQueueOverwrite(lightAsk, &on);
  if (!xQueueReceive(lightDone, &ok, pdMS_TO_TICKS(10000))) xQueueReset(lightAsk);   // never do it late
  return ok;
}

void handleLight() {
  bool on;
  if (xQueueReceive(lightAsk, &on, 0) != pdTRUE) return;
  const bool ok = mqtt.connected() && setLight(on);
  xQueueOverwrite(lightDone, &ok);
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
    if (lastLink == Link::WIFI) Serial.printf("Web: http://%s.local o http://%s\n", DROID_HOST, WiFi.localIP().toString().c_str());
    lastLink = now;
    dirty = true;
    Serial.printf("Enlace: %s\n", now == Link::OK ? "OK" : now == Link::MQTT ? "sin MQTT" : "sin WiFi");
  }
}

// ============================================================
// Button: short = light on/off, long = pause / resume, any press wakes the screen
// ============================================================
void onLongPress() {
  if (lastLink != Link::OK)  { showToast("SIN CONEXION");  return; }
  if (stateIs("RUNNING"))    { sendPrintCommand("pause");  showToast("PAUSANDO..."); }
  else if (stateIs("PAUSE")) { sendPrintCommand("resume"); showToast("REANUDANDO..."); }
  else                       { showToast("SIN IMPRESION"); }
}

// Short press = printer light. Long press (1 s) = pause / resume.
// On the clock the screen stays: short = light, said like a message; long = printer screen.
void lightFromClock() {
  static char line[sizeof(BrainReply::text)];
  const bool on = !st.lightOn;
  const bool ok = lastLink == Link::OK && setLight(on);
  strlcpy(line, !ok ? "No llego a la impresora." : on ? "Luz encendida." : "Luz apagada.", sizeof(line));
  droidSay(ok ? "neutral" : "triste", !ok ? "luz mal" : on ? "luz empezar" : "luz terminar");
  xQueueOverwrite(g_subQueue, line);
}

void onShortPress() {
  if (lastLink != Link::OK) { showToast("SIN CONEXION"); return; }
  const bool on = !st.lightOn;
  if (setLight(on)) showToast(on ? "ENCENDIENDO LUZ" : "APAGANDO LUZ");
}

void handleButton() {
  static bool     down     = false;
  static bool     longDone = false;
  static bool     onClock  = false;     // the press started on the clock
  static uint32_t since    = 0;

  const bool pressed = digitalRead(PIN_BTN) == HIGH;  // HW-763 touch: high while touched

  if (pressed && !down) {                       // button just pressed
    down = true;
    longDone = false;
    since = millis();
    onClock = standby;
  }
  if (pressed && down && !longDone && millis() - since >= LONG_PRESS_MS) {
    longDone = true;                            // long press fires while still held
    if (onClock) {
      holdAwakeUntil = millis() + WAKE_HOLD_MS;
      quoteCancel();                            // drops what was on the clock
      wakeUp();
    } else onLongPress();
  }
  if (!pressed && down) {                       // button released
    down = false;
    if (!longDone) {                            // released before 1 s = short press
      if (onClock) lightFromClock(); else onShortPress();
    }
  }
}

// ============================================================
// Setup / loop
// ============================================================
void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 2000) delay(10);   // USB CDC: wait briefly
  Serial.printf("\n=== bambu_display v2 === (motivo de arranque %d)\n", (int)esp_reset_reason());

  pinMode(PIN_BTN, INPUT_PULLDOWN);              // reads "not touched" if unplugged
  stateSince = quietSince = millis();

  lcdLock = xSemaphoreCreateMutex();
  lcd.begin();
  drawScreen();                                   // shows "SIN CONEXION" immediately

  // JSON filter: only these fields of "print" are kept in memory
  const char* fields[] = { "gcode_state", "subtask_name", "mc_percent", "mc_remaining_time",
                           "layer_num", "total_layer_num", "nozzle_temper", "bed_temper",
                           "print_error", "mc_print_error_code", "hms", "lights_report" };
  for (const char* f : fields) filter["print"][f] = true;
  filter["system"]["result"] = filter["system"]["reason"] = true;

  snprintf(topicReport,  sizeof(topicReport),  "device/%s/report",  PRINTER_SN);
  snprintf(topicRequest, sizeof(topicRequest), "device/%s/request", PRINTER_SN);

  net.setInsecure();                              // printer uses a self-signed certificate
  mqtt.setServer(PRINTER_IP, MQTT_PORT);
  mqtt.setCallback(onMqttMessage);
  if (!mqtt.setBufferSize(MQTT_BUFFER)) Serial.println("ERROR: no cabe el buffer MQTT");

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  configTzTime(CLOCK_TZ, CLOCK_NTP);              // retries by itself until there is WiFi
  if (WIFI_LOW_TX_POWER) WiFi.setTxPower(WIFI_POWER_8_5dBm);

  lightAsk  = xQueueCreate(1, sizeof(bool));      // before droidBegin: its tasks use them
  lightDone = xQueueCreate(1, sizeof(bool));
  droidBegin();
  srand(esp_random());
  if (xTaskCreate(clockTask, "clock", 4096, nullptr, 1, nullptr) != pdPASS)
    Serial.println("ERROR: no se pudo crear la tarea del reloj");

  Serial.printf("Heap libre %u, bloque max %u\n", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
}

void loop() {
  handleConnection();
  handleButton();
  handleLight();
  updateLink();
  updateStandby();
  updatePrintSubtitle();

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
