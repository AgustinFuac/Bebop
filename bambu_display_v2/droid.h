// droid.h - plays the droid's voice on the buzzer and serves its web page.
#pragma once
#include <WebServer.h>
#include <ESPmDNS.h>
#include "config.h"
#include "voice.h"
#include "brain.h"
#include "subtitle.h"

static QueueHandle_t g_voiceQueue;
static WebServer     g_web(80);

struct QuoteMsg { char text[200]; char author[60]; };
static QueueHandle_t g_quoteQueue;                 // webTask -> clockTask, only the latest phrase
static QueueHandle_t g_subQueue;                   // the same for the subtitle (BrainReply::text)

// Phrases and subtitles: both bring the clock screen up and keep it until they are over
static bool quotePending() {
  return g_quote.on || g_sub.on || uxQueueMessagesWaiting(g_quoteQueue) || uxQueueMessagesWaiting(g_subQueue);
}
static void quoteCancel() { xQueueReset(g_quoteQueue); xQueueReset(g_subQueue); g_quote.on = g_sub.on = false; }

// ============================================================
// Voice (own task, above the clock's priority so the notes keep their timing)
// ============================================================
static void voiceTask(void*) {
  VoicePhrase p;
  for (;;) {
    xQueueReceive(g_voiceQueue, &p, portMAX_DELAY);
    const VoiceEmotion& e = VOICE_EMOTIONS[p.emotion];
    for (int w = 0; w < p.n; ++w) {
      for (const VoiceNote& n : VOICE_WORDS[p.words[w]].notes) {
        if (!n.ms) break;
        const int total = voiceMs(n, e);
        for (int t = 0; t < total; t += 10) {
          ledcChangeFrequency(PIN_BUZZER, voiceFreq(n, e, t), 10);
          ledcWrite(PIN_BUZZER, VOICE_DUTY);
          delay(10);
        }
        ledcWrite(PIN_BUZZER, 0);
        delay(12);
      }
      delay(30000 / e.speed);                      // pause between words: clear, to learn them
    }
  }
}

// Never blocks. false = nothing valid to say, or too many phrases waiting
static bool droidSay(const char* emotion, const char* words) {
  VoicePhrase p;
  return voiceParse(emotion, words, &p) && xQueueSend(g_voiceQueue, &p, 0) == pdTRUE;
}

// ============================================================
// Web page
// ============================================================
static const char DROID_PAGE[] PROGMEM = R"html(<!DOCTYPE html>
<html lang="es"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Bebop</title><style>
body{font:17px system-ui;background:#101418;color:#eee;max-width:560px;margin:auto;padding:16px}
button,input,select{font:inherit;color:inherit;background:#222a32;border:1px solid #566;border-radius:8px;padding:12px}
#w{display:grid;grid-template-columns:repeat(auto-fill,minmax(110px,1fr));gap:8px;margin:16px 0}
form{display:flex;gap:8px}form input{flex:1;min-width:0}
#c p{margin:10px 0}#c .y{text-align:right;color:#9cf}#c .q{color:#fd9;font-size:20px}#c small{display:block;color:#9a9}
summary{margin:24px 0 12px;cursor:pointer}
</style></head><body><h1>Bebop</h1>
<div id="c" role="log"></div>
<form><input id="m" aria-label="Mensaje" placeholder="Dile algo a Bebop" maxlength="200" autocomplete="off"><button>Enviar</button></form>
<details><summary>Su idioma</summary>
<label>Emoción <select id="e"></select></label>
<div id="w"></div>
<form><input id="t" aria-label="Frase" placeholder="tu bien pregunta" autocapitalize="off" autocomplete="off"><button>Decir</button></form>
<p id="s" role="status"></p></details>
<script>
const $=i=>document.getElementById(i);
async function say(w){
  w=w.normalize('NFD').replace(/[\u0300-\u036f]/g,'').toLowerCase().replace(/[^a-z]+/g,' ');
  try{const r=await fetch('/say',{method:'POST',body:new URLSearchParams({e:$('e').value,w})});$('s').textContent=await r.text()}
  catch{$('s').textContent='Sin conexión con el droide'}
}
function line(t,c,sub){const p=document.createElement('p');p.className=c;p.textContent=t;if(sub){const x=document.createElement('small');x.textContent=sub;p.append(x)}$('c').append(p);p.scrollIntoView({block:'nearest'});return p}
document.forms[0].onsubmit=async ev=>{
  ev.preventDefault();const b=ev.target.lastChild,m=$('m').value.trim();if(!m||b.disabled)return;
  $('m').value='';b.disabled=true;line(m,'y');const wait=line('...','');
  try{const r=await fetch('/chat',{method:'POST',body:new URLSearchParams({m})});
    if(r.ok){const d=await r.json();wait.remove();line(d.text,'',d.words+' ('+d.emotion+')');if(d.quote)line('«'+d.quote+'»','q',d.author)}else wait.textContent=await r.text()}
  catch{wait.textContent='Sin conexión con Bebop'}
  b.disabled=false;
};
document.forms[1].onsubmit=ev=>{ev.preventDefault();say($('t').value)};
fetch('/words').then(r=>r.json()).then(d=>{
  d.emotions.forEach(x=>$('e').add(new Option(x)));
  d.words.forEach(x=>{const b=document.createElement('button');b.textContent=x;b.onclick=()=>say(x);$('w').append(b)});
}).catch(()=>$('s').textContent='Sin conexión con el droide');
</script></body></html>)html";

bool droidLight(bool on);                          // true = order sent to the printer (in the .ino)

// The same for the local page and the phone app. false = Gemini gave no answer
static bool chatRun(const char* msg, BrainReply* r, int* code) {
  if (!brainAsk(msg, r, code)) {
    droidSay("triste", "mal");
    return false;
  }
  const bool on = strcmp(r->light, "encender") == 0;
  if (on || strcmp(r->light, "apagar") == 0) {     // what Gemini said is replaced by what really happened
    const bool sent = droidLight(on);
    snprintf(r->text, sizeof(r->text), sent ? "He mandado a la impresora %s la luz." : "No he podido %s la luz: no llego a la impresora.",
             on ? "encender" : "apagar");
    strlcpy(r->emotion, sent ? "neutral" : "triste", sizeof(r->emotion));
    strlcpy(r->words, !sent ? "luz mal" : on ? "luz empezar" : "luz terminar", sizeof(r->words));
    r->quote[0] = r->author[0] = '\0';
    brainCopy(g_turns[g_turnN - 1].reply, r->text, sizeof(g_turns[0].reply));
  }
  droidSay(r->emotion, r->words);
  if (r->quote[0]) {
    QuoteMsg q;
    strlcpy(q.text, r->quote, sizeof(q.text));
    strlcpy(q.author, r->author, sizeof(q.author));
    xQueueOverwrite(g_quoteQueue, &q);
  }
  xQueueOverwrite(g_subQueue, r->text);            // after the phrase: see clockTask
  return true;
}

#include "remote.h"

static void webWords() {
  String s = "{\"emotions\":[";
  for (int i = 0; i < VOICE_EMOTION_N; ++i) { if (i) s += ','; s += '"'; s += VOICE_EMOTIONS[i].name; s += '"'; }
  s += "],\"words\":[";
  for (int i = 0; i < VOICE_WORD_N; ++i)    { if (i) s += ','; s += '"'; s += VOICE_WORDS[i].name; s += '"'; }
  s += "]}";
  g_web.send(200, "application/json", s);
}

static void webSay() {
  const String e = g_web.arg("e"), w = g_web.arg("w");
  if (droidSay(e.c_str(), w.c_str())) g_web.send(200, "text/plain; charset=utf-8", "Dicho: " + w);
  else g_web.send(400, "text/plain; charset=utf-8", "No conozco esas palabras, o aún estoy hablando");
}

static void webChat() {
  char msg[201];
  brainCopy(msg, g_web.arg("m").c_str(), sizeof(msg));
  if (!msg[0]) { g_web.send(400, "text/plain; charset=utf-8", "Mensaje vacío"); return; }

  BrainReply r;
  int code;
  if (!chatRun(msg, &r, &code)) {
    g_web.send(503, "text/plain; charset=utf-8", code == 429 ? "Bebop ha gastado su cuota. Prueba en un rato."
                                                               : "Bebop no consigue pensar (error " + String(code) + ")");
    return;
  }
  JsonDocument d;
  d["text"] = r.text;
  d["emotion"] = r.emotion;
  d["words"] = r.words;
  d["quote"] = r.quote;
  d["author"] = r.author;
  String s;
  serializeJson(d, s);
  g_web.send(200, "application/json", s);
}

// Own task: loop() blocks for seconds while the printer is off
static void webTask(void*) {
  for (;;) { g_web.handleClient(); remoteStep(); delay(5); }
}

// ============================================================
// Start (after WiFi.begin)
// ============================================================
static void droidBegin() {
  // Low level trigger: inverted output, so silence (duty 0) leaves the pin HIGH
  if (!ledcAttach(PIN_BUZZER, 2000, 10) || !ledcOutputInvert(PIN_BUZZER, true))
    Serial.println("ERROR: buzzer");
  ledcWrite(PIN_BUZZER, 0);

  g_voiceQueue = xQueueCreate(4, sizeof(VoicePhrase));
  g_quoteQueue = xQueueCreate(1, sizeof(QuoteMsg));
  g_subQueue = xQueueCreate(1, sizeof(BrainReply::text));
  g_web.on("/", HTTP_GET, []() { g_web.send_P(200, "text/html", DROID_PAGE); });
  g_web.on("/words", HTTP_GET, webWords);
  g_web.on("/say", HTTP_POST, webSay);
  g_web.on("/chat", HTTP_POST, webChat);
  g_web.begin();
  if (!MDNS.begin(DROID_HOST)) Serial.println("ERROR: mDNS");

  if (xTaskCreate(voiceTask, "voice", 3072, nullptr, 2, nullptr) != pdPASS ||
      xTaskCreate(webTask, "web", 9216, nullptr, 1, nullptr) != pdPASS)
    Serial.println("ERROR: no se pudieron crear las tareas del droide");
  droidSay("feliz", "hola");
}
