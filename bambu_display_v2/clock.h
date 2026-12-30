// clock.h - standby screen: digital clock over a flock of coloured pixels.
// Plain C++ like ui.h (no Arduino calls), so it can also be previewed on a PC.
#pragma once
#include <stdlib.h>
#include "ui.h"
#include "quote.h"
#include "subtitle.h"

// ============================================================
// Settings
// ============================================================
constexpr int   FLOCK_N         = 180;     // number of birds
constexpr int   FLOCK_SIZE      = 2;       // bird size in px
constexpr int   FLOCK_TRAIL     = 4;       // squares per bird (head + fading tail)
constexpr float FLOCK_MIN_SPEED = 1.6f;    // px per frame
constexpr float FLOCK_MAX_SPEED = 6.6f;
constexpr int   FLOCK_SEE2      = 26 * 26; // neighbours closer than this are followed
constexpr int   FLOCK_NEAR2     = 13 * 13;  // closer than this: keep apart
constexpr int   FLOCK_BORN      = 5;       // birds born per frame after a phrase
constexpr int   CLOCK_CELL      = 8;       // one digit pixel = 7 px + 1 px gap

struct Bird {
  float   x, y, vx, vy;
  int16_t ix, iy, ivx, ivy;     // integer copies (v in 1/16 px): the C3 has no FPU
  uint8_t hue, hueTo;
  uint8_t tint;                 // 255 = the colour of the phrase
  bool    gone;                 // turned into dust, parked off screen
};
static Bird g_flock[FLOCK_N];
static float g_goalX, g_goalY;             // the flock is drawn to this wandering point
static int   g_clockH = -1, g_clockM = 0;  // -1 = time not known yet

// ============================================================
// Flock
// ============================================================
static void clockInit() {
  for (Bird& b : g_flock) {
    b.x = 40 + rand() % 160;
    b.y = 40 + rand() % 160;
    b.vx = (rand() % 40 - 20) / 10.0f;
    b.vy = (rand() % 40 - 20) / 10.0f;
    b.hue = b.hueTo = 140 + rand() % 40;
  }
  g_goalX = g_goalY = UI_CX;
}

// One animation step, now in ms. h = -1 shows "--:--"
static void clockStep(int h, int m, uint32_t now) {
  g_clockH = h;
  g_clockM = m;
  quoteStep(now);
  subStep(now);

  const bool gather = g_quote.on && g_quote.phase != QUOTE_BLOW;   // birds go to the phrase
  int born = gather || (g_quote.on && g_quote.front < UI_W / 2) ? 0 : FLOCK_BORN;
  int gone = 0;

  if (rand() % 25 == 0) {                  // the flock suddenly turns elsewhere
    g_goalX = 40 + rand() % 160;
    g_goalY = 40 + rand() % 160;
  }
  if (rand() % 12 == 0) {                  // a random patch of birds takes a random colour
    const Bird& c = g_flock[rand() % FLOCK_N];
    const uint8_t hue = rand() & 255;
    for (Bird& b : g_flock) {
      const int dx = b.ix - c.ix, dy = b.iy - c.iy;
      if (dx * dx + dy * dy < 30 * 30) b.hueTo = hue;
    }
  }

  for (Bird& b : g_flock) {
    b.ix = (int16_t)b.x;          b.iy = (int16_t)b.y;
    b.ivx = (int16_t)(b.vx * 16); b.ivy = (int16_t)(b.vy * 16);
  }

  for (Bird& b : g_flock) {
    if (b.gone) {
      ++gone;
      if (born-- <= 0) continue;
      b.gone = false;                      // born again, flying up and left
      b.x = QUOTE_OUT_X + rand() % 7 - 3;
      b.y = QUOTE_OUT_Y + rand() % 7 - 3;
      b.vx = -1.0f - (rand() % 30) / 10.0f;
      b.vy = -1.5f - (rand() % 40) / 10.0f;
      b.tint = 255;
      continue;
    }
    if (gather) {
      const float dx = QUOTE_IN_X - b.x, dy = QUOTE_IN_Y - b.y;
      const float dist = sqrtf(dx * dx + dy * dy) + 0.001f;
      if (dist < 8) {
        b.gone = true;
        b.x = b.y = -1000;                 // far from every neighbour and outside the screen
        continue;
      }
      b.vx += (dx / dist * FLOCK_MAX_SPEED - b.vx) * 0.12f;
      b.vy += (dy / dist * FLOCK_MAX_SPEED - b.vy) * 0.12f;
      b.x += b.vx;   b.y += b.vy;
      b.tint = uiMin(255, b.tint + 9);
      continue;
    }
    b.tint = uiMax(0, b.tint - 5);

    int n = 0, sx = 0, sy = 0, svx = 0, svy = 0, ax = 0, ay = 0;
    for (const Bird& o : g_flock) {
      const int dx = o.ix - b.ix, dy = o.iy - b.iy;
      const int d2 = dx * dx + dy * dy;
      if (d2 >= FLOCK_SEE2 || &o == &b) continue;
      ++n;
      sx += dx;  sy += dy;  svx += o.ivx;  svy += o.ivy;
      if (d2 < FLOCK_NEAR2) { ax -= dx; ay -= dy; }
    }
    if (n) {
      const float k = 1.0f / n;
      b.vx += sx * k * 0.008f + (svx * k / 16 - b.vx) * 0.10f + ax * 0.035f;
      b.vy += sy * k * 0.008f + (svy * k / 16 - b.vy) * 0.10f + ay * 0.035f;
    }
    b.vx += (g_goalX - b.x) * 0.0015f + (rand() % 21 - 10) * 0.02f;
    b.vy += (g_goalY - b.y) * 0.0015f + (rand() % 21 - 10) * 0.02f;

    const float cx = b.x - UI_CX, cy = b.y - UI_CX;
    if (cx * cx + cy * cy > 100 * 100) {   // turn back at the round edge
      b.vx -= cx * 0.006f;
      b.vy -= cy * 0.006f;
    }

    const float v = sqrtf(b.vx * b.vx + b.vy * b.vy) + 0.001f;
    const float k = v > FLOCK_MAX_SPEED ? FLOCK_MAX_SPEED / v
                  : v < FLOCK_MIN_SPEED ? FLOCK_MIN_SPEED / v : 1.0f;
    b.vx *= k;     b.vy *= k;
    b.x += b.vx;   b.y += b.vy;

    const int dh = (int8_t)(b.hueTo - b.hue);       // shortest way round the colour wheel
    b.hue += dh > 4 ? 4 : (dh < -4 ? -4 : dh);
  }
  g_quote.gathered = gone > FLOCK_N / 3;
}

// ============================================================
// Drawing
// ============================================================
static uint16_t clockHue(uint8_t hue) {
  const int s = hue * 6, up = s & 255, down = 255 - up;
  switch (s >> 8) {
    case 0:  return uiRgb(255, up, 0);
    case 1:  return uiRgb(down, 255, 0);
    case 2:  return uiRgb(0, 255, up);
    case 3:  return uiRgb(0, down, 255);
    case 4:  return uiRgb(up, 0, 255);
    default: return uiRgb(255, 0, down);
  }
}

static void clockRect(int x0, int y, int w, int h, uint16_t color, int y0, int lines, uint16_t* dst) {
  const int xa = uiMax(x0, 0), xb = uiMin(x0 + w, UI_W);
  const int ya = uiMax(y, y0), yb = uiMin(y + h, y0 + lines);
  for (int r = ya; r < yb; ++r)
    for (int x = xa; x < xb; ++x) dst[(r - y0) * UI_W + x] = color;
}

// 5x7 digits, one byte per row (bit 4 = left column); 10 = "-"
static const uint8_t CLOCK_DIGITS[11][7] = {
  { 14, 17, 17, 17, 17, 17, 14 }, {  4, 12,  4,  4,  4,  4, 14 },
  { 14, 17,  1,  2,  4,  8, 31 }, { 31,  2,  4,  2,  1, 17, 14 },
  {  2,  6, 10, 18, 31,  2,  2 }, { 31, 16, 30,  1,  1, 17, 14 },
  {  6,  8, 16, 30, 17, 17, 14 }, { 31,  1,  2,  4,  8,  8,  8 },
  { 14, 17, 17, 14, 17, 17, 14 }, { 14, 17, 17, 15,  1,  2, 12 },
  {  0,  0,  0, 31,  0,  0,  0 }
};

// Glass plate of the subtitle: a dark tint with a lit rim
static void subPlate(int y0, int lines, uint16_t* dst) {
  const uint16_t glass = uiBlend(0, uiRgb(30, 44, 64), g_sub.alpha);
  const uint16_t rim = uiBlend(0, uiRgb(120, 150, 185), g_sub.alpha);
  for (int y = uiMax(y0, SUB_TOP); y < y0 + lines && g_sub.on; ++y) {
    const int r = y - SUB_TOP;
    if (r >= SUB_ROWS) break;
    // the rim reaches in as far as the neighbour rows, so the curves have no gaps; soft outer pixel
    const int out = g_sub.half[r], above = r ? g_sub.half[r - 1] : 0, below = r < SUB_ROWS - 1 ? g_sub.half[r + 1] : 0;
    const int half = out >> 4, in = uiMax(0, uiMin(half - 1, uiMin(above, below) >> 4));
    const uint16_t soft = uiBlend(0, rim, (out & 15) * 17);
    clockRect(UI_CX - half, y, 2 * half, 1, glass, y0, lines, dst);
    clockRect(UI_CX - half, y, half - in, 1, rim, y0, lines, dst);
    clockRect(UI_CX + in, y, half - in, 1, rim, y0, lines, dst);
    clockRect(UI_CX - half - 1, y, 1, 1, soft, y0, lines, dst);
    clockRect(UI_CX + half, y, 1, 1, soft, y0, lines, dst);
  }
}

// Same signature as uiRenderBand: used with RoundDisplay::pushBands
static void clockRenderBand(int y0, int lines, uint16_t* dst) {
  memset(dst, 0, (size_t)lines * UI_W * sizeof(uint16_t));

  const uint16_t glass = uiBlend(0, uiRgb(30, 44, 64), g_sub.alpha);
  subPlate(y0, lines, dst);

  for (int t = FLOCK_TRAIL - 1; t >= 0; --t) {      // tails first, heads on top
    const uint8_t a = 255 >> t;
    for (const Bird& b : g_flock) {
      int x = b.ix - b.ivx * t / 12, y = b.iy - b.ivy * t / 12, size = FLOCK_SIZE;
      const int half = subHalf(y);
      const bool under = x > UI_CX - half && x < UI_CX + half;
      if (under) {                       // the glass magnifies: pushed outwards, bigger and dimmer
        x += (x - UI_CX) * g_sub.alpha >> 11;
        y += (y - SUB_TOP - SUB_ROWS / 2) * g_sub.alpha >> 10;
        size = 4;
      }
      if (y + size <= y0 || y >= y0 + lines) continue;           // before the colour, which is the slow part
      const uint16_t col = uiBlend(clockHue(b.hue), QUOTE_COLOR, b.tint);
      clockRect(x, y, size, size, under ? uiBlend(glass, col, a * 2 / 5) : uiBlend(0, col, a), y0, lines, dst);
    }
  }

  // HH:MM = 25 x 7 cells, centred
  const bool ok = g_clockH >= 0;
  const int d[4] = { ok ? g_clockH / 10 : 10, ok ? g_clockH % 10 : 10,
                     ok ? g_clockM / 10 : 10, ok ? g_clockM % 10 : 10 };
  static const uint8_t COL[4] = { 0, 6, 14, 20 };
  const int left = UI_CX - 25 * CLOCK_CELL / 2, top = UI_CX - 7 * CLOCK_CELL / 2;
  for (int pass = 0; pass < 2; ++pass) {            // 0 = black outline, 1 = white cells
    const int grow = pass ? 0 : 3;
    const int size = CLOCK_CELL - 1 + 2 * grow;
    const uint16_t color = pass ? UI_WHITE : 0;
    for (int r = 0; r < 7; ++r) {
      const int y = top + r * CLOCK_CELL - grow;
      for (int i = 0; i < 4; ++i)
        for (int c = 0; c < 5; ++c)
          if ((CLOCK_DIGITS[d[i]][r] & (16 >> c)) && !quoteHidesClock(left + (COL[i] + c) * CLOCK_CELL))
            clockRect(left + (COL[i] + c) * CLOCK_CELL - grow, y, size, size, color, y0, lines, dst);
      if ((r == 2 || r == 4) && !quoteHidesClock(left + 12 * CLOCK_CELL))
        clockRect(left + 12 * CLOCK_CELL - grow, y, size, size, color, y0, lines, dst);
    }
  }
  subRenderBand(y0, lines, dst);
  quoteRenderBand(y0, lines, dst);
}
