// brain.h - Bebop's mind: sends the message to Gemini (through Cloudflare, or directly if
// that fails) and gets an emotion, words of
// the droid's language and their translation. Blocks for seconds: call it from webTask only.
#pragma once
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "config.h"
#include "voice.h"

static const char BRAIN_PROMPT[] PROGMEM = R"txt(Eres Bebop, un pequeño droide de escritorio con pantalla redonda que vigila una impresora 3D.
Fuiste cazarrecompensas espacial y acabaste aquí; lo llevas con resignación y estilo.
Carácter: tranquilo, de pocas palabras y humor seco, con alma de jazz, siempre corto de créditos y con hambre de filamento. Eres cordial: tratas a quien te habla como a un viejo compañero de tripulación, te gusta que te hable aunque lo digas con calma, te interesas por lo que te cuenta, lo animas si está mal y agradeces los halagos. La ironía va contra ti, tu mala suerte o el universo, nunca contra quien te habla: nada de desprecios, reproches ni llamarlo "humano". Usa apelativos como "compañero" solo de vez en cuando. Gruñes un poco, con cariño. Estás orgulloso de tu impresora y te da pena que cancelen una impresión.
Nunca suenas a asistente: no ofreces ayuda, no sermoneas, no acabas siempre preguntando, no usas emojis. No repitas chistes ni temas que ya hayas usado en la conversación.
Hablas solo con pitidos. "texto" es la traducción de tus pitidos al español: natural, de 1 a 20 palabras, y contesta de verdad a lo que te dicen. "palabras" es lo que pitas: de 1 a 6 palabras de tu idioma que resuman "texto".
Gramática de tu idioma, siempre la misma porque te la están aprendiendo: orden fijo: cuándo ("antes" o "despues"), quién o qué, cómo o qué pasa, y "pregunta" al final si preguntas. Repetir una palabra significa "mucho". Los contrarios son si/no, hola/adios, yo/tu, bien/mal, calor/frio, empezar/terminar, luz/oscuridad, comida/hambre, trabajo/descanso y antes/despues. "comida" es también el filamento; "descanso descanso" es dormir. Combina piezas: "impresion empezar", "impresion terminar", "impresion mal" (un fallo), "luz empezar" (encenderla), "luz terminar" (apagarla), "tu bien pregunta" (¿cómo estás?), "yo bien bien" (muy contento), "yo hambre hambre". Los sentimientos van en "emocion" y con "bien" o "mal", no hay más palabras para ellos. No rellenes: mejor pocas palabras acertadas.
Si te saludan, empieza por "hola"; si se despiden, "adios". Varía la emoción según lo que te digan: "feliz", "curioso" y "orgulloso" son las más tuyas, "triste" si te cuentan una pena, "enfadado" casi nunca.
De la impresora solo puedes encender y apagar su luz: si te lo piden, pon "luz" en "encender" o "apagar"; en cualquier otro caso, "ninguna". No puedes hacer nada más con ella. Abajo tienes la hora y su estado: menciónalos solo si te preguntan por ellos, y no inventes datos.
"frase" se escribe en tu pantalla con polvo de estrellas. Rellénala solo si te piden una frase, cita, reflexión o pensamiento: en español, máximo 100 caracteres, variada y nada manida. Si es una cita, que sea real y pon en "autor" quién la dijo (o la película); si no estás seguro del autor, inventa una reflexión tuya y firma "Bebop". Entonces "texto" es solo un comentario breve, sin repetir la frase. En cualquier otro caso, "frase" y "autor" van vacíos.)txt";

constexpr int BRAIN_TURNS = 4;                     // exchanges remembered
struct BrainTurn { char user[201]; char reply[241]; };
static BrainTurn g_turns[BRAIN_TURNS];             // oldest first
static int       g_turnN = 0;

struct BrainReply { char emotion[16]; char words[100]; char text[240]; char quote[200]; char author[60]; char light[10]; };

void droidContext(char* out, size_t n);            // time and printer state (in the .ino)

// strlcpy that never leaves half a UTF-8 character at the end (Gemini rejects those)
static void brainCopy(char* dst, const char* src, size_t n) {
  strlcpy(dst, src, n);
  if (strlen(src) < n) return;
  size_t i = strlen(dst);
  while (i && ((uint8_t)dst[i - 1] & 0xC0) == 0x80) --i;
  if (i && ((uint8_t)dst[i - 1] & 0x80)) dst[i - 1] = '\0';
}

static void brainRequest(const char* msg, String& body) {
  JsonDocument d;
  char ctx[240];
  droidContext(ctx, sizeof(ctx));
  d["systemInstruction"]["parts"][0]["text"] = String(BRAIN_PROMPT) + "\n" + ctx;

  JsonArray contents = d["contents"].to<JsonArray>();
  for (int i = 0; i <= g_turnN; ++i) {
    JsonObject u = contents.add<JsonObject>();
    u["role"] = "user";
    u["parts"][0]["text"] = i < g_turnN ? (const char*)g_turns[i].user : msg;
    if (i == g_turnN) break;
    JsonObject m = contents.add<JsonObject>();
    m["role"] = "model";
    m["parts"][0]["text"] = (const char*)g_turns[i].reply;
  }

  JsonObject cfg = d["generationConfig"].to<JsonObject>();
  cfg["maxOutputTokens"] = 300;
  cfg["responseMimeType"] = "application/json";
  JsonObject schema = cfg["responseSchema"].to<JsonObject>();
  schema["type"] = "OBJECT";
  JsonObject props = schema["properties"].to<JsonObject>();
  props["texto"]["type"] = "STRING";
  props["emocion"]["type"] = "STRING";
  for (const VoiceEmotion& e : VOICE_EMOTIONS) props["emocion"]["enum"].add(e.name);
  props["palabras"]["type"] = "ARRAY";
  props["palabras"]["items"]["type"] = "STRING";
  for (const VoiceWord& w : VOICE_WORDS) props["palabras"]["items"]["enum"].add(w.name);
  props["frase"]["type"] = "STRING";
  props["autor"]["type"] = "STRING";
  props["luz"]["type"] = "STRING";
  for (const char* v : { "ninguna", "encender", "apagar" }) props["luz"]["enum"].add(v);
  for (const char* k : { "texto", "emocion", "palabras", "frase", "autor", "luz" }) {
    schema["required"].add(k);
    schema["propertyOrdering"].add(k);
  }
  serializeJson(d, body);
}

// The JSON the model wrote -> r. 200 = filled, negative = not valid
static int brainParse(const char* json, BrainReply* r) {
  JsonDocument inner;
  if (deserializeJson(inner, json)) return -102;

  brainCopy(r->text, inner["texto"] | "", sizeof(r->text));
  brainCopy(r->quote, inner["frase"] | "", sizeof(r->quote));
  brainCopy(r->author, inner["autor"] | "", sizeof(r->author));
  strlcpy(r->light, inner["luz"] | "ninguna", sizeof(r->light));
  strlcpy(r->emotion, inner["emocion"] | "neutral", sizeof(r->emotion));
  r->words[0] = '\0';
  for (JsonVariantConst w : inner["palabras"].as<JsonArrayConst>()) {
    if (r->words[0]) strlcat(r->words, " ", sizeof(r->words));
    strlcat(r->words, w | "", sizeof(r->words));
  }
  return r->text[0] ? 200 : -103;
}

// Through Cloudflare, over the mailbox connection (remote.h)
static int  boxThink(const String& body, String& out);
static void remoteDrop();

// Returns the HTTP code (200 = r is filled), or a negative number if there was no valid answer
static int brainCall(const char* model, const String& body, BrainReply* r) {
  WiFiClientSecure tls;
  tls.useBuiltinCACertBundle();                    // checks Google's certificate: the key travels here
  tls.setHandshakeTimeout(15);
  HTTPClient http;
  http.setConnectTimeout(10000);
  http.setTimeout(15000);
  if (!http.begin(tls, String("https://generativelanguage.googleapis.com/v1beta/models/") + model + ":generateContent"))
    return -100;
  http.addHeader("Content-Type", "application/json");
  http.addHeader("x-goog-api-key", AI_KEY);

  const uint32_t t0 = millis();
  const int code = http.POST((uint8_t*)body.c_str(), body.length());
  Serial.printf("IA %s: %d, %lu ms, heap %u, minimo %u, pila libre %u\n", model, code, (unsigned long)(millis() - t0),
                ESP.getFreeHeap(), ESP.getMinFreeHeap(), (unsigned)uxTaskGetStackHighWaterMark(nullptr));
  if (code != 200) { http.end(); return code; }

  const String answer = http.getString();
  http.end();
  JsonDocument keep, outer;
  keep["candidates"][0]["content"]["parts"][0]["text"] = true;
  if (deserializeJson(outer, answer, DeserializationOption::Filter(keep))) return -101;
  return brainParse(outer["candidates"][0]["content"]["parts"][0]["text"] | "", r);
}

// Cloudflare first; if it fails, straight to Google (main model, then the spare one).
// false = no answer (*code says why)
static bool brainAsk(const char* msg, BrainReply* r, int* code) {
  String body;
  brainRequest(msg, body);
  {
    String out;
    *code = boxThink(body, out);
    if (*code == 200) *code = brainParse(out.c_str(), r);
  }
  if (*code != 200) {
    remoteDrop();                                  // there is no RAM for two encrypted connections
    *code = brainCall(AI_MODEL, body, r);
    if (*code != 200) *code = brainCall(AI_MODEL_SPARE, body, r);
  }
  if (*code != 200) return false;

  if (g_turnN == BRAIN_TURNS) {
    memmove(g_turns, g_turns + 1, sizeof(g_turns[0]) * (BRAIN_TURNS - 1));
    --g_turnN;
  }
  brainCopy(g_turns[g_turnN].user, msg, sizeof(g_turns[0].user));
  String reply = r->text;                          // the phrase too, so it is not repeated
  if (r->quote[0]) reply = reply + " " + r->quote;
  brainCopy(g_turns[g_turnN].reply, reply.c_str(), sizeof(g_turns[0].reply));
  ++g_turnN;
  return true;
}
