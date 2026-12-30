// voice.h - the droid's language: every word is a short fixed melody, the emotion
// only changes its speed and pitch, so words stay recognisable.
// Plain C++ (no Arduino calls), so it can also be checked on a PC.
#pragma once
#include <stdint.h>
#include <string.h>

struct VoiceNote {
  uint16_t from, to;     // Hz: glides from one to the other
  uint16_t ms;           // 0 = end of the word
  uint16_t wobble;       // +- Hz of trill
};
struct VoiceWord    { const char* name; VoiceNote notes[5]; };
struct VoiceEmotion { const char* name; uint8_t speed, pitch; uint16_t wobble; };   // speed and pitch in %

// The language has few pieces that combine (see PLAN.md). Opposites are the same melody
// backwards, "pregunta" goes last and a repeated word means "a lot". To add a word, add one
// line here (and its opposite): Gemini and the web page pick it up from this list. A new
// word that bends a grammar rule also needs a line in BRAIN_PROMPT (brain.h).
static const VoiceWord VOICE_WORDS[] = {
  { "si",        { {1600, 1600,  70, 0}, {2400, 2600, 130, 0} } },
  { "no",        { {2400, 2400,  70, 0}, {1600, 1300, 170, 0} } },
  { "hola",      { {1500, 2500, 130, 0}, {2500, 1900,  90, 0}, {1900, 3000, 160, 0} } },
  { "adios",     { {3000, 1900, 160, 0}, {1900, 2500,  90, 0}, {2500, 1300, 220, 0} } },
  { "yo",        { {2000, 2000,  60, 0}, {2000, 2000,  60, 0}, {1500, 1500, 120, 0} } },
  { "tu",        { {1500, 1500,  60, 0}, {1500, 1500,  60, 0}, {2000, 2000, 120, 0} } },
  { "bien",      { {2000, 2700,  90, 0}, {2700, 2700, 180, 0} } },
  { "mal",       { {2000, 1400,  90, 0}, {1400, 1300, 260, 60} } },
  { "calor",     { {1300, 3000, 420, 0}, {3000, 3000, 100, 120} } },
  { "frio",      { {3000, 1300, 420, 200}, {1300, 1300, 100, 120} } },
  { "empezar",    { {1500, 1500, 60, 0}, {2100, 2100, 60, 0}, {3000, 3000, 240, 0} } },
  { "terminar",   { {3000, 3000, 240, 0}, {2100, 2100, 60, 0}, {1500, 1500, 60, 0} } },
  { "luz",        { {1800, 3400, 90, 0}, {1800, 3400, 90, 0} } },
  { "oscuridad",  { {3400, 1800, 90, 0}, {3400, 1800, 90, 0} } },
  { "comida",     { {2400, 1800, 70, 0}, {2400, 1800, 70, 0}, {2800, 2800, 200, 0} } },
  { "hambre",     { {2800, 2800, 200, 0}, {1800, 2400, 70, 0}, {1800, 2400, 70, 0} } },
  { "trabajo",    { {1700, 1700, 200, 0}, {1700, 1700, 200, 0}, {2600, 2600, 50, 0} } },
  { "descanso",   { {2600, 2600, 50, 0}, {1700, 1700, 200, 0}, {1700, 1700, 200, 0} } },
  { "antes",      { {2600, 2600, 40, 0}, {1400, 1400, 40, 0} } },
  { "despues",    { {1400, 1400, 40, 0}, {2600, 2600, 40, 0} } },
  // no opposite
  { "pregunta",  { {1800, 1700, 120, 0}, {1700, 3300, 240, 0} } },
  { "impresion", { {1400, 1400,  60, 0}, {1800, 1800,  60, 0}, {1400, 1400,  60, 0}, {1800, 1800, 60, 0}, {2200, 2200, 140, 0} } },
  { "gracias",   { {2200, 2800, 100, 0}, {2200, 2800, 100, 0}, {2800, 2000, 180, 0} } },
  { "risa",      { {2800, 2300,  70, 0}, {2700, 2200,  70, 0}, {2600, 2100,  70, 0}, {2800, 2300, 70, 0}, {2500, 1900, 120, 0} } },
};
static const int VOICE_WORD_N = sizeof(VOICE_WORDS) / sizeof(VOICE_WORDS[0]);

static const VoiceEmotion VOICE_EMOTIONS[] = {
  { "neutral",   100, 100,   0 }, { "feliz",     120, 112,  0 }, { "triste",     70,  84,  25 },
  { "enfadado",  125,  86, 120 }, { "asustado",  135, 122, 90 }, { "curioso",   105, 108,   0 },
  { "orgulloso",  85, 104,   0 },
};
static const int VOICE_EMOTION_N = sizeof(VOICE_EMOTIONS) / sizeof(VOICE_EMOTIONS[0]);

constexpr int VOICE_MAX_WORDS = 12;
struct VoicePhrase { uint8_t emotion, n; uint8_t words[VOICE_MAX_WORDS]; };

// Words separated by spaces. Unknown words are skipped, an unknown emotion is "neutral".
// Returns false if there is nothing to say.
static bool voiceParse(const char* emotion, const char* text, VoicePhrase* p) {
  p->emotion = p->n = 0;
  for (int i = 0; i < VOICE_EMOTION_N; ++i)
    if (strcmp(VOICE_EMOTIONS[i].name, emotion) == 0) p->emotion = i;
  while (*text && p->n < VOICE_MAX_WORDS) {
    text += strspn(text, " ");
    const size_t len = strcspn(text, " ");
    for (int i = 0; i < VOICE_WORD_N; ++i)
      if (strlen(VOICE_WORDS[i].name) == len && memcmp(VOICE_WORDS[i].name, text, len) == 0) p->words[p->n++] = i;
    text += len;
  }
  return p->n > 0;
}

static int voiceMs(const VoiceNote& n, const VoiceEmotion& e) { return n.ms * 100 / e.speed; }

// Frequency of a note t ms after its start
static int voiceFreq(const VoiceNote& n, const VoiceEmotion& e, int t) {
  const int f = n.from + ((int)n.to - n.from) * t / voiceMs(n, e);
  const int tri = (t % 60 < 30 ? t % 60 : 60 - t % 60) - 15;       // -15..15, 60 ms period
  return (f + (n.wobble + e.wobble) * tri / 15) * e.pitch / 100;
}
