// subtitle.h - what Bebop says, on a glass plate under the clock. It goes away by itself.
// Plain C++ like quote.h; clock.h draws it and bends the birds that fly under the glass.
#pragma once
#include "quote.h"

// ============================================================
// Settings
// ============================================================
constexpr int      SUB_TOP     = 153;      // top of the plate, just under the clock
constexpr int      SUB_BASE    = 167;      // first baseline
constexpr int      SUB_LINE    = 16;
constexpr int      SUB_LINES   = 4;        // longer replies go on in another page
constexpr uint32_t SUB_READ_MS = 4000;     // time on screen: fixed part...
constexpr uint32_t SUB_CHAR_MS = 70;       // ...plus this per character
constexpr uint32_t SUB_FADE_MS = 400;
constexpr int      SUB_RADIUS  = 117;      // the plate follows the round screen down to here
constexpr int      SUB_CORNER  = 24;       // radius of the two top corners
constexpr int      SUB_ROWS    = UI_CX + SUB_RADIUS - SUB_TOP;

struct SubLine { uint8_t start, len; int16_t x; };
struct Sub {
  volatile bool on;
  uint8_t       text[240];                 // Latin-1
  int           len, next;                 // next = where the following page starts
  SubLine       lines[SUB_LINES];
  int           nLines, dy;                // dy = shift down of a short page, to centre it
  uint16_t      half[SUB_ROWS];            // half width of the plate on every row, 1/16 px
  uint8_t       alpha;                     // fades in and out
  uint32_t      start, ms;
};
static Sub g_sub;

// Widest text that fits at a baseline
static int subRoom(int base) {
  const int d = base + 3 - UI_CX;
  return 2 * (int)sqrtf(114.0f * 114 - d * d) - 10;     // margin inside the rim
}

// Lays out the page that starts at next, or switches off if there is none
static void subPage(uint32_t now) {
  Sub& s = g_sub;
  int pos = s.next;
  while (pos < s.len && s.text[pos] == ' ') ++pos;
  if (pos >= s.len) { s.on = false; return; }
  const int from = pos;
  int n = 0;
  for (; n < SUB_LINES && pos < s.len; ++n) {
    const int room = subRoom(SUB_BASE + n * SUB_LINE);
    int end = pos;
    for (int e = pos + 1; e <= s.len; ++e)
      if ((e == s.len || s.text[e] == ' ') && quoteWidth(&UI_QUOTE_XS, s.text + pos, e - pos) <= room) end = e;
    if (end == pos)                        // one word wider than the line: cut it
      for (end = pos + 1; end < s.len && quoteWidth(&UI_QUOTE_XS, s.text + pos, end + 1 - pos) <= room; ) ++end;
    s.lines[n].start = pos;
    s.lines[n].len = end - pos;
    s.lines[n].x = UI_CX - quoteWidth(&UI_QUOTE_XS, s.text + pos, end - pos) / 2;
    pos = end;
    while (pos < s.len && s.text[pos] == ' ') ++pos;
  }
  s.nLines = n;
  s.next = pos;
  for (s.dy = (SUB_LINES - n) * SUB_LINE / 2; s.dy > 0; --s.dy) {    // as low as it still fits
    int i = 0;
    while (i < n && quoteWidth(&UI_QUOTE_XS, s.text + s.lines[i].start, s.lines[i].len) <= subRoom(SUB_BASE + s.dy + i * SUB_LINE)) ++i;
    if (i == n) break;
  }
  s.start = now;
  s.alpha = 0;
  s.ms = SUB_READ_MS + (pos - from) * SUB_CHAR_MS;
}

static void subStart(const char* text, uint32_t now) {   // text in UTF-8
  Sub& s = g_sub;
  for (int r = 0; r < SUB_ROWS; ++r) {     // round screen below, rounded corners on top
    const float y = SUB_TOP + r + 0.5f - UI_CX, k = r + 0.5f;
    float half = sqrtf((float)SUB_RADIUS * SUB_RADIUS - y * y);
    if (k < SUB_CORNER) half -= SUB_CORNER - sqrtf(SUB_CORNER * SUB_CORNER - (SUB_CORNER - k) * (SUB_CORNER - k));
    s.half[r] = (uint16_t)(half * 16);
  }
  s.len = quoteDecode(s.text, sizeof(s.text), text);
  s.next = 0;
  s.on = true;
  subPage(now);
}

static void subStep(uint32_t now) {
  Sub& s = g_sub;
  if (!s.on) return;
  if (now - s.start >= s.ms) subPage(now);
  if (!s.on) return;
  const uint32_t t = now - s.start;
  const uint32_t edge = uiMin(t, s.ms - t);
  s.alpha = edge >= SUB_FADE_MS ? 255 : edge * 255 / SUB_FADE_MS;
}

// Half width of the plate on screen row y, 0 = no glass there
static inline int subHalf(int y) {
  const int r = y - SUB_TOP;
  return g_sub.on && r >= 0 && r < SUB_ROWS ? g_sub.half[r] >> 4 : 0;
}

// Text with a 1 px shadow, so it reads over the birds
static void subRenderBand(int y0, int lines, uint16_t* dst) {
  const Sub& s = g_sub;
  if (!s.on) return;
  for (int i = 0; i < s.nLines; ++i) {
    const int base = SUB_BASE + s.dy + i * SUB_LINE;
    if (base + 6 < y0 || base - 16 >= y0 + lines) continue;
    for (int pass = 0; pass < 2; ++pass) {
      int pen = s.lines[i].x * 16;
      for (int j = 0; j < s.lines[i].len; ++j) {
        const UiGlyph* g = quoteGlyphOf(&UI_QUOTE_XS, s.text[s.lines[i].start + j]);
        const int gx = ((pen + 8) >> 4) + g->xo + 1 - pass, gy = base + g->yo + 1 - pass;
        for (int r = uiMax(0, y0 - gy); r < g->h && gy + r < y0 + lines; ++r)
          for (int c = 0; c < g->w; ++c) {
            const int a = UI_QUOTE_XS.bits[g->off + r * g->w + c] * s.alpha >> 8;
            const int x = gx + c;
            if (!a || x < 0 || x >= UI_W) continue;
            uint16_t* p = dst + (gy + r - y0) * UI_W + x;
            *p = uiBlend(*p, pass ? UI_WHITE : 0, (uint8_t)a);
          }
        pen += g->adv;
      }
    }
  }
}
