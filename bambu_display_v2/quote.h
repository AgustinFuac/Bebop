// quote.h - a phrase made of the flock's dust: the birds gather at one point, turn into
// grains that fly out and settle as text, and at the end the text flies to another point,
// where the birds are born again. No buffer: the place of every grain is computed from its
// final pixel. Plain C++ like ui.h; clock.h draws it and moves the birds.
#pragma once
#include "ui.h"
#include "src/assets_quote.h"

// ============================================================
// Settings
// ============================================================
constexpr int      QUOTE_IN_X     = 22,  QUOTE_IN_Y  = 114;   // birds end here, grains come from here
constexpr int      QUOTE_OUT_X    = 210, QUOTE_OUT_Y = 116;   // grains end here, birds are born here
constexpr uint32_t QUOTE_GATHER_MS = 3500;    // longest wait for the birds
constexpr int      QUOTE_DUST     = 110;      // width of the zone whose grains are flying, px
constexpr uint32_t QUOTE_FORM_MS  = 5000;     // time to write the phrase
constexpr uint32_t QUOTE_BLOW_MS  = 4000;     // time to blow it away
constexpr uint32_t QUOTE_READ_MS  = 3500;     // reading time: fixed part...
constexpr uint32_t QUOTE_CHAR_MS  = 70;       // ...plus this per character
constexpr uint16_t QUOTE_COLOR    = uiRgb(255, 220, 150);
constexpr uint16_t QUOTE_AUTHOR   = uiRgb(200, 150, 90);
constexpr int      QUOTE_LINES    = 9;        // author included

enum QuotePhase { QUOTE_GATHER, QUOTE_FORM, QUOTE_READ, QUOTE_BLOW };

struct QuoteLine { uint8_t start, len; int16_t x, baseline; uint16_t color; };
struct Quote {
  volatile bool on;
  uint8_t       text[220];                    // Latin-1
  QuoteLine     lines[QUOTE_LINES];
  int           nLines, front;
  bool          gathered;                     // set by the flock: most birds have arrived
  const UiFont* font;
  int           phase;
  uint32_t      start, readMs;
};
static Quote g_quote;

// ============================================================
// Text
// ============================================================
// UTF-8 -> Latin-1. Unknown characters are dropped
static int quoteDecode(uint8_t* dst, int room, const char* s) {
  int n = 0;
  while (*s && n < room - 3) {
    const uint8_t c = *s++;
    if (c < 0x80) { dst[n++] = c < ' ' || c == 127 ? ' ' : c; continue; }
    uint32_t u = c & (c >= 0xF0 ? 7 : c >= 0xE0 ? 15 : 31);
    while (((uint8_t)*s & 0xC0) == 0x80) u = (u << 6) | (*s++ & 63);
    if (u == 0x2013 || u == 0x2014) dst[n++] = '-';
    else if (u == 0x2018 || u == 0x2019) dst[n++] = '\'';
    else if (u == 0x201C || u == 0x201D || u == 0xAB || u == 0xBB) dst[n++] = '"';
    else if (u == 0x2026) { dst[n++] = '.'; dst[n++] = '.'; dst[n++] = '.'; }
    else if (u == 0xA1 || u == 0xBF || (u >= 0xC0 && u <= 0xFF)) dst[n++] = (uint8_t)u;
  }
  return n;
}

static inline const UiGlyph* quoteGlyphOf(const UiFont* f, uint8_t c) { return &f->glyphs[c - 32]; }

static int quoteWidth(const UiFont* f, const uint8_t* s, int len) {
  int w = 0;
  for (int i = 0; i < len; ++i) w += quoteGlyphOf(f, s[i])->adv;
  return w >> 4;
}

// ============================================================
// Layout: words are wrapped to the width of the round screen at each height
// ============================================================
static bool quoteLayout(const UiFont* f, int lineH, int maxLines, int len, int total) {
  Quote& q = g_quote;
  const int extra = total > len ? 1 : 0;
  int pos = 0;
  for (int n = 1; n + extra <= maxLines; ++n) {
    pos = 0;
    q.nLines = 0;
    const int first = UI_CX - (n + extra) * lineH / 2 + lineH - 5;     // first baseline
    for (int i = 0; i < n + extra; ++i) {
      QuoteLine& l = q.lines[i];
      l.baseline = first + i * lineH;
      const int up = UI_CX - (l.baseline - lineH + 6), down = l.baseline + 3 - UI_CX;
      const int d = uiMax(up, down);
      const int room = d < 112 ? 2 * (int)sqrtf(114.0f * 114 - d * d) : 0;
      if (i == n) {                                                    // author
        l.start = len;
        l.len = total - len;
        l.color = QUOTE_AUTHOR;
        while (l.len && quoteWidth(f, q.text + l.start, l.len) > room) --l.len;
      } else {
        while (pos < len && q.text[pos] == ' ') ++pos;
        int end = pos;
        for (int e = pos + 1; e <= len; ++e)
          if ((e == len || q.text[e] == ' ') && quoteWidth(f, q.text + pos, e - pos) <= room) end = e;
        l.start = pos;
        l.len = end - pos;
        l.color = QUOTE_COLOR;
        pos = end;
      }
      l.x = UI_CX - quoteWidth(f, q.text + l.start, l.len) / 2;
      q.nLines = i + 1;
    }
    while (pos < len && q.text[pos] == ' ') ++pos;
    if (pos >= len) break;
  }
  q.font = f;
  return pos >= len;
}

// text and author in UTF-8; author may be ""
static void quoteStart(const char* text, const char* author, uint32_t now) {
  Quote& q = g_quote;
  const int len = quoteDecode(q.text, 170, text);
  int total = len;
  if (author[0]) {
    q.text[total++] = '-';
    q.text[total++] = ' ';
    total += quoteDecode(q.text + total, sizeof(q.text) - total, author);
  }
  if (!quoteLayout(&UI_QUOTE_L, 24, 6, len, total))
    quoteLayout(&UI_QUOTE_S, 20, QUOTE_LINES, len, total);              // too long even so: the end is lost
  q.readMs = QUOTE_READ_MS + total * QUOTE_CHAR_MS;
  q.phase = QUOTE_GATHER;
  q.gathered = false;
  q.front = 0;
  q.start = now;
  q.on = len > 0;
}

static void quoteStep(uint32_t now) {
  Quote& q = g_quote;
  if (!q.on) return;
  static uint32_t ms[4] = { QUOTE_GATHER_MS, QUOTE_FORM_MS, 0, QUOTE_BLOW_MS };
  ms[QUOTE_READ] = q.readMs;
  const uint32_t t = now - q.start;
  if (t >= ms[q.phase] || (q.phase == QUOTE_GATHER && q.gathered)) {
    if (q.phase == QUOTE_BLOW) { q.on = false; return; }
    ++q.phase;
    q.start = now;
    q.front = 0;
  } else {
    q.front = (int)(t * (UI_W + QUOTE_DUST) / ms[q.phase]);
  }
}

// The clock is wiped by the first front and comes back behind the second one
static bool quoteHidesClock(int x) {
  const Quote& q = g_quote;
  if (!q.on || q.phase == QUOTE_GATHER) return false;
  if (q.phase == QUOTE_FORM) return x < q.front;
  return q.phase == QUOTE_READ || x > q.front - QUOTE_DUST;
}

// ============================================================
// Drawing
// ============================================================
static uint16_t clockHue(uint8_t hue);        // in clock.h

// One glyph with its top left corner at gx, gy. The hot spot of the animation: every flying
// grain is worked out once per band it could be in, so y goes first and most stop there
#ifdef __GNUC__
__attribute__((optimize("O2")))
#endif
static void quoteGlyph(const UiGlyph* g, int gx, int gy, uint16_t color, int y0, int lines, uint16_t* dst) {
  const Quote& q = g_quote;
  const bool form = q.phase == QUOTE_FORM, still = q.phase == QUOTE_READ;
  const int ox = form ? QUOTE_IN_X : QUOTE_OUT_X, oy = form ? QUOTE_IN_Y : QUOTE_OUT_Y;
  // d = how far a column is from having settled; <= 0 = settled, >= QUOTE_DUST = not visible
  const int dA = still ? 0 : form ? gx - (q.front - QUOTE_DUST) : q.front - gx;
  const int dB = still ? 0 : form ? dA + g->w : dA - g->w;
  if (dA >= QUOTE_DUST && dB >= QUOTE_DUST) return;
  const bool dusty = dA > 0 || dB > 0;

  for (int r = 0; r < g->h; ++r) {
    const int sy = gy + r;
    const bool here = sy >= y0 && sy < y0 + lines;
    // grains of this row fly between sy and oy, 24 px of swirl at most
    if (!here && !(dusty && uiMin(sy, oy) - 24 < y0 + lines && uiMax(sy, oy) + 24 >= y0)) continue;
    const uint8_t* src = q.font->bits + g->off + r * g->w;
    for (int c = 0; c < g->w; ++c) {
      int alpha = src[c];
      if (!alpha) continue;
      int x = gx + c, y = sy;
      uint16_t col = color;
      const int d = still ? 0 : form ? dA + c : dA - c;
      if (d > 0) {
        if (d >= QUOTE_DUST) continue;
        const int k = d * 256 / QUOTE_DUST;                            // 0 = settled, 256 = at the origin
        uint32_t h = (uint32_t)x * 374761393u + (uint32_t)sy * 668265263u;
        h = (h ^ (h >> 13)) * 1274126177u;
        h ^= h >> 16;
        if ((int)(h & 255) < k * 5 / 8) continue;                      // fewer grains far away
        const int kk = k * k >> 8;                                     // soft landing
        const int arc = k * (256 - k) >> 9;                            // 0 at both ends, 32 half way
        y += ((oy - y + (int)((h >> 17) & 15) - 8) * kk + ((int)((h >> 21) & 31) - 16) * arc * 8) >> 8;
        if (y < y0 || y >= y0 + lines) continue;
        x += ((ox - x + (int)((h >> 8) & 15) - 8) * kk + ((int)((h >> 12) & 31) - 16) * arc * 8) >> 8;
        if (!form) col = uiBlend(color, clockHue((uint8_t)(h >> 24)), (uint8_t)uiMin(k, 200));
        alpha -= alpha * k >> 10;
      }
      if (y < y0 || y >= y0 + lines || x < 0 || x >= UI_W) continue;
      uint16_t* p = dst + (y - y0) * UI_W + x;
      *p = uiBlend(*p, col, (uint8_t)alpha);
    }
  }
}

static void quoteRenderBand(int y0, int lines, uint16_t* dst) {
  const Quote& q = g_quote;
  if (!q.on || q.phase == QUOTE_GATHER) return;
  for (int i = 0; i < q.nLines; ++i) {
    const QuoteLine& l = q.lines[i];
    int pen = l.x * 16;
    for (int j = 0; j < l.len; ++j) {
      const UiGlyph* g = quoteGlyphOf(q.font, q.text[l.start + j]);
      if (g->w) quoteGlyph(g, ((pen + 8) >> 4) + g->xo, l.baseline + g->yo, l.color, y0, lines, dst);
      pen += g->adv;
    }
  }
}
