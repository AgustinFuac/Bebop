// remote.h - the mailbox of the phone app (bebop-app/): Bebop calls out, nobody calls in.
// Runs in webTask. The same connection asks Cloudflare to talk to Gemini (boxThink).
// Included by droid.h, which gives it chatRun().
#pragma once
#include <HTTPClient.h>

void droidStatus(JsonObject o);                    // printer state for the app (in the .ino)
bool droidPrinterLinked();                         // MQTT connected (in the .ino)

// Opening an encrypted connection stalls the chip for seconds, so it is kept open between
// requests while the printer is linked. It takes about 50 KB of RAM: droid.h closes it
// (remoteDrop) before talking to Gemini directly, and it is not kept while MQTT has to reconnect.
static WiFiClientSecure g_boxTls;
static HTTPClient       g_boxHttp;

static void remoteDrop() { g_boxTls.stop(); }

// Returns the HTTP code
static int remoteTry(const char* url, uint32_t timeout, const String& body, String& in) {
  g_boxTls.useBuiltinCACertBundle();               // checks the server's certificate: the key travels here
  g_boxTls.setHandshakeTimeout(15);
  g_boxHttp.setReuse(true);
  g_boxHttp.setConnectTimeout(10000);
  g_boxHttp.setTimeout(timeout);
  if (!g_boxHttp.begin(g_boxTls, url)) return -100;
  g_boxHttp.addHeader("Content-Type", "application/json");
  g_boxHttp.addHeader("Authorization", String("Bearer ") + REMOTE_KEY);
  const int code = g_boxHttp.POST((uint8_t*)body.c_str(), body.length());
  if (code == 200) in = g_boxHttp.getString();
  g_boxHttp.end();
  return code;
}

static int remotePost(const char* url, uint32_t timeout, const String& body, String& in) {
  const bool reused = g_boxTls.connected();
  const uint32_t t0 = millis();
  int code = remoteTry(url, timeout, body, in);
  if (code < 0 && reused) { remoteDrop(); code = remoteTry(url, timeout, body, in); }   // the server had closed it
  if (!reused) Serial.printf("Buzon: conexion nueva, %lu ms\n", (unsigned long)(millis() - t0));
  if (code != 200 || !droidPrinterLinked()) remoteDrop();
  return code;
}

static int boxThink(const String& body, String& out) {
  const uint32_t t0 = millis();
  const int code = remotePost(THINK_URL, 16000, body, out);
  Serial.printf("IA nube: %d, %lu ms, heap %u, minimo %u, pila libre %u\n", code, (unsigned long)(millis() - t0),
                ESP.getFreeHeap(), ESP.getMinFreeHeap(), (unsigned)uxTaskGetStackHighWaterMark(nullptr));
  return code;
}

// With the connection open a request is cheap: ask every few seconds. Without it every
// request stalls the animation, so ask often (REMOTE_MS) only while somebody is using the
// app. Both under the app's 30 s
constexpr uint32_t REMOTE_OPEN_MS = 3000, REMOTE_IDLE_MS = 15000, REMOTE_TALK_MS = 120000;

static void remoteStep() {
  static uint32_t last = 0, logged = 0;
  static int      lastCode = 0;
  static long     answerId = 0;                    // answer not delivered yet
  static char     answer[601];
  static BrainReply r;                             // static: webTask has little stack to spare
  static bool     urgent = false;                  // an answer is ready: do not wait
  static uint32_t talked = 0;                      // last message from the app

  if (!droidPrinterLinked() && g_boxTls.connected()) remoteDrop();   // leave the RAM to MQTT
  const uint32_t every = g_boxTls.connected() ? REMOTE_OPEN_MS
                       : talked && millis() - talked < REMOTE_TALK_MS ? REMOTE_MS : REMOTE_IDLE_MS;
  if (WiFi.status() != WL_CONNECTED || (!urgent && millis() - last < every)) return;
  urgent = false;

  String body, in;
  {
    JsonDocument d;
    droidStatus(d["impresora"].to<JsonObject>());
    if (answerId) { d["respuesta"]["id"] = answerId; d["respuesta"]["texto"] = (const char*)answer; }
    serializeJson(d, body);
  }
  const int code = remotePost(REMOTE_URL, 10000, body, in);
  last = millis();
  if (code != lastCode || last - logged > 60000) {
    lastCode = code;
    logged = last;
    Serial.printf("Buzon: %d, heap %u, minimo %u, pila libre %u\n", code, ESP.getFreeHeap(), ESP.getMinFreeHeap(),
                  (unsigned)uxTaskGetStackHighWaterMark(nullptr));
  }
  if (code != 200) return;                         // the answer, if any, goes again next time
  if (answerId) Serial.printf("App: respuesta entregada, %lu ms despues de recoger el mensaje\n", (unsigned long)(millis() - talked));
  answerId = 0;

  JsonDocument d;
  if (deserializeJson(d, in)) return;
  const long  id  = d["id"] | 0L;
  const char* msg = d["texto"] | "";
  if (!id || !msg[0]) return;
  talked = millis();
  Serial.println("App: mensaje recogido");

  int err;
  if (!chatRun(msg, &r, &err))
    snprintf(answer, sizeof(answer), "No consigo pensar (error %d). Prueba en un rato.", err);
  else if (r.quote[0])
    snprintf(answer, sizeof(answer), "%s\n«%s» (%s)", r.text, r.quote, r.author);
  else
    strlcpy(answer, r.text, sizeof(answer));
  answerId = id;
  urgent = true;
}
