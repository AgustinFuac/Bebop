// ui.h - screen layouts for the 240x240 round display.
// The frame is composed band by band (20 lines) directly in RGB565, so no full
// frame buffer is needed in RAM. Static graphics live in flash (src/assets_*.h),
// everything that changes (arc fill, texts, alert, toast) is drawn on top.
// Plain C++ only (no Arduino calls): it is also compiled on a PC to preview screens.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

#ifndef PROGMEM
#define PROGMEM
#endif

#include "src/assets_font.h"
#include "src/assets_bg.h"
#include "src/assets_alert.h"

// ============================================================
// Settings
// ============================================================
constexpr int UI_W = 240;
constexpr int UI_H = 240;
constexpr int UI_BAND = 20;                 // lines per band (must match RoundDisplay)

constexpr int UI_ALERT_DIM_SHIFT = 2;       // alert dims the screen below: 1 = 50 %, 2 = 25 %, 0 = no dimming

// Layout (from the Affinity design, rounded). x = 120 is the centre of the screen.
constexpr int UI_CX            = 120;
constexpr int UI_Y_TIME        = 65;        // "221 min"
constexpr int UI_Y_TEMPS       = 89;        // "N: 220" / "B: 55"
constexpr int UI_X_NOZZLE_R    = 110;       // right edge of the nozzle text
constexpr int UI_X_BED_L       = 130;       // left edge of the bed text
constexpr int UI_Y_PERCENT     = 139;       // "69%"
constexpr int UI_Y_LAYER       = 167;       // "Layer: 653"
constexpr int UI_Y_LABEL       = 198;       // "Imprimiendo"

// Arc geometry (same numbers as tools/gen_assets.py)
constexpr int UI_ARC_R16       = 16 * 101;  // centre line radius, 1/16 px
constexpr int UI_ARC_HALF16    = 156;       // 9.75 px: half width minus the 1.25 px outline

// Colours (RGB565)
constexpr uint16_t uiRgb(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
constexpr uint16_t UI_WHITE  = uiRgb(255, 255, 255);
constexpr uint16_t UI_DIM    = uiRgb(190, 190, 190);
constexpr uint16_t UI_TOAST  = uiRgb(40, 40, 56);

struct UiTheme {
  const uint16_t* bg;
  uint16_t accent;       // text colour
  uint16_t fill;         // arc progress colour
};
static const UiTheme UI_GREEN = { UI_BG_GREEN, uiRgb(44, 255, 5),    uiRgb(28, 238, 0)   };
static const UiTheme UI_AMBER = { UI_BG_AMBER, uiRgb(255, 196, 0),   uiRgb(240, 170, 0)  };
static const UiTheme UI_BLUE  = { UI_BG_BLUE,  uiRgb(90, 170, 255),  uiRgb(40, 130, 255) };
static const UiTheme UI_GRAY  = { UI_BG_GRAY,  uiRgb(210, 210, 210), uiRgb(150, 150, 150) };

// ============================================================
// Public data
// ============================================================
enum UiScreen {
  UI_PRINT, UI_PAUSE, UI_PREPARE, UI_FINISH, UI_CANCEL, UI_IDLE,
  UI_NO_WIFI, UI_NO_MQTT, UI_WAITING
};

struct UiData {
  int      screen;
  int      percent;
  int      remainingMin;
  int      layer;
  int      nozzle;
  int      bed;
  char     job[64];
  bool     alert;        // warning triangle on top of the current screen
  char     toast[24];    // short message box in the middle ("" = none)
};

// ============================================================
// Scene (what the band renderer draws)
// ============================================================
enum UiAlign { UI_LEFT, UI_CENTER, UI_RIGHT };

struct UiItem {
  const UiFont* font;
  uint16_t color;
  int16_t  x;            // pen start
  int16_t  baseline;
  char     text[40];
};

struct UiScene {
  const uint16_t* bg;
  int      arcPct;       // 0 = no arc fill
  uint16_t arcColor;
  int      arcEx4, arcEy4, arcSin, arcCos;   // end of the arc: 1/4 px and Q10
  UiItem   items[8];
  int      nItems;
  bool     alert;
  bool     toast;
  int      tx0, ty0, tx1, ty1;               // toast box
  UiItem   toastText;
};
static UiScene g_scene;

// ============================================================
// Small helpers
// ============================================================
static inline int uiMin(int a, int b) { return a < b ? a : b; }
static inline int uiMax(int a, int b) { return a > b ? a : b; }

static void uiCopy(char* dst, int n, const char* src) {
  int i = 0;
  for (; i < n - 1 && src[i]; ++i) dst[i] = src[i];
  dst[i] = '\0';
}

static inline const UiGlyph* uiGlyph(const UiFont* f, char c) {
  int i = (unsigned char)c - 32;
  if (i < 0 || i > 94) i = '?' - 32;
  return &f->glyphs[i];
}

// RGB565 blend, a = 0..255 (opacity of src)
static inline uint16_t uiBlend(uint16_t d, uint16_t s, uint8_t a) {
  if (a == 255) return s;
  if (a == 0) return d;
  const int ia = 255 - a;
  const int r = (((s >> 11) & 31) * a + ((d >> 11) & 31) * ia + 127) / 255;
  const int g = (((s >> 5) & 63) * a + ((d >> 5) & 63) * ia + 127) / 255;
  const int b = ((s & 31) * a + (d & 31) * ia + 127) / 255;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

static inline uint32_t uiIsqrt(uint32_t x) {
  uint32_t r = 0, bit = 1u << 30;
  while (bit > x) bit >>= 2;
  while (bit) {
    if (x >= r + bit) { x -= r + bit; r = (r >> 1) + bit; }
    else r >>= 1;
    bit >>= 2;
  }
  return r;
}

// ============================================================
// Text: measuring and placing (centred on the visible ink, not on the advance)
// ============================================================
static void uiMeasure(const UiFont* f, const char* s, int* inkL, int* inkR) {
  int pen = 0, l = 0, r = 0;
  bool first = true;
  for (; *s; ++s) {
    const UiGlyph* g = uiGlyph(f, *s);
    if (g->w) {
      const int gl = ((pen + 8) >> 4) + g->xo, gr = gl + g->w;
      if (first) { l = gl; r = gr; first = false; }
      else { if (gl < l) l = gl; if (gr > r) r = gr; }
    }
    pen += g->adv;
  }
  *inkL = l;
  *inkR = r;
}

// Fills an item. align: the text is centred / left-aligned / right-aligned on anchorX.
// If wider than maxW it is cut and "..." is added.
static void uiSetItem(UiItem* it, const UiFont* f, const char* s, uint16_t color,
                      int align, int anchorX, int baseline, int maxW) {
  it->font = f;
  it->color = color;
  it->baseline = baseline;
  uiCopy(it->text, sizeof(it->text), s);

  int l, r;
  uiMeasure(f, it->text, &l, &r);
  if (r - l > maxW) {
    int len = strlen(it->text);
    while (len > 1) {
      --len;
      it->text[len] = '\0';
      char tmp[44];
      snprintf(tmp, sizeof(tmp), "%s...", it->text);
      uiMeasure(f, tmp, &l, &r);
      if (r - l <= maxW) { uiCopy(it->text, sizeof(it->text), tmp); break; }
    }
  }
  uiMeasure(f, it->text, &l, &r);
  if (align == UI_CENTER)      it->x = anchorX - (l + r) / 2;
  else if (align == UI_LEFT)   it->x = anchorX - l;
  else                         it->x = anchorX - r;
}

static void uiAdd(const UiFont* f, const char* s, uint16_t color, int align,
                  int anchorX, int baseline, int maxW) {
  if (g_scene.nItems < 8)
    uiSetItem(&g_scene.items[g_scene.nItems++], f, s, color, align, anchorX, baseline, maxW);
}

// ============================================================
// Building a screen
// ============================================================
static void uiFormatMinutes(char* out, int n, int min) {
  if (min <= 0)        snprintf(out, n, "-- min");
  else if (min < 1000) snprintf(out, n, "%d min", min);
  else                 snprintf(out, n, "%dh %02dm", min / 60, min % 60);
}

static void uiTemps(const UiData& d, int baseline) {
  char t[16];
  snprintf(t, sizeof(t), "N: %d", d.nozzle);
  uiAdd(&UI_FONT_B, t, UI_WHITE, UI_RIGHT, UI_X_NOZZLE_R, baseline, 70);
  snprintf(t, sizeof(t), "B: %d", d.bed);
  uiAdd(&UI_FONT_B, t, UI_WHITE, UI_LEFT, UI_X_BED_L, baseline, 70);
}

static void uiBuild(const UiData& d) {
  UiScene& s = g_scene;
  s.nItems = 0;
  s.arcPct = 0;
  s.alert = false;
  s.toast = false;
  char t[48];

  const UiTheme* th = &UI_BLUE;
  switch (d.screen) {
    case UI_PRINT:
    case UI_PREPARE:
    case UI_PAUSE: {
      th = (d.screen == UI_PAUSE) ? &UI_AMBER : &UI_GREEN;
      s.arcPct = d.percent < 0 ? 0 : (d.percent > 100 ? 100 : d.percent);
      uiFormatMinutes(t, sizeof(t), d.remainingMin);
      uiAdd(&UI_FONT_A, t, th->accent, UI_CENTER, UI_CX, UI_Y_TIME, 150);
      uiTemps(d, UI_Y_TEMPS);
      snprintf(t, sizeof(t), "%d%%", d.percent);
      uiAdd(&UI_FONT_D, t, UI_WHITE, UI_CENTER, UI_CX, UI_Y_PERCENT, 160);
      snprintf(t, sizeof(t), "Layer: %d", d.layer);
      uiAdd(&UI_FONT_C, t, UI_WHITE, UI_CENTER, UI_CX, UI_Y_LAYER, 150);
      uiAdd(&UI_FONT_A, d.screen == UI_PAUSE ? "Pausa" : d.screen == UI_PREPARE ? "Preparando" : "Imprimiendo",
            th->accent, UI_CENTER, UI_CX, UI_Y_LABEL, 170);
      break;
    }
    case UI_FINISH:
    case UI_CANCEL:
      th = (d.screen == UI_FINISH) ? &UI_BLUE : &UI_GRAY;
      s.arcPct = (d.screen == UI_FINISH) ? 100 : 0;
      uiAdd(&UI_FONT_B, d.job, UI_DIM, UI_CENTER, UI_CX, 96, 150);
      uiAdd(&UI_FONT_A, d.screen == UI_FINISH ? "TERMINADO" : "CANCELADO",
            d.screen == UI_FINISH ? th->accent : UI_WHITE, UI_CENTER, UI_CX, 134, 180);
      uiTemps(d, 168);
      break;
    case UI_IDLE:
      th = &UI_BLUE;
      uiAdd(&UI_FONT_A, "EN REPOSO", UI_WHITE, UI_CENTER, UI_CX, 130, 180);
      uiTemps(d, 166);
      break;
    case UI_NO_WIFI:
    case UI_NO_MQTT:
      th = &UI_GRAY;
      uiAdd(&UI_FONT_C, "SIN CONEXION", UI_WHITE, UI_CENTER, UI_CX, 126, 180);
      uiAdd(&UI_FONT_B, d.screen == UI_NO_WIFI ? "Buscando WiFi..." : "Conectando MQTT...",
            UI_DIM, UI_CENTER, UI_CX, 154, 200);
      break;
    default:  // UI_WAITING
      th = &UI_GRAY;
      uiAdd(&UI_FONT_C, "ESPERANDO", UI_WHITE, UI_CENTER, UI_CX, 126, 180);
      uiAdd(&UI_FONT_B, "datos...", UI_DIM, UI_CENTER, UI_CX, 154, 200);
      break;
  }
  s.bg = th->bg;
  s.arcColor = th->fill;

  // End of the progress arc: angle u = pi * p, measured from 9 o'clock over the top
  if (s.arcPct > 0) {
    const float u = 3.14159265f * s.arcPct / 100.0f;
    const float c = cosf(u), sn = sinf(u);
    s.arcCos = (int)lroundf(c * 1024.0f);
    s.arcSin = (int)lroundf(sn * 1024.0f);
    s.arcEx4 = (int)lroundf(4.0f * (UI_CX - 101.0f * c));
    s.arcEy4 = (int)lroundf(4.0f * (UI_CX - 101.0f * sn));
  }

  s.alert = d.alert;

  if (d.toast[0]) {
    s.toast = true;
    uiSetItem(&s.toastText, &UI_FONT_B, d.toast, UI_WHITE, UI_CENTER, UI_CX, 126, 190);
    int l, r;
    uiMeasure(&UI_FONT_B, s.toastText.text, &l, &r);
    int w = (r - l) + 36;
    if (w > 216) w = 216;
    s.tx0 = UI_CX - w / 2;  s.tx1 = s.tx0 + w;
    s.ty0 = 100;            s.ty1 = 144;
  }
}

// ============================================================
// Drawing one band
// ============================================================
static void uiDrawText(const UiItem& it, int y0, int lines, uint16_t* dst) {
  int pen = 0;
  for (const char* s = it.text; *s; ++s) {
    const UiGlyph* g = uiGlyph(it.font, *s);
    if (g->w) {
      const int gx = it.x + ((pen + 8) >> 4) + g->xo;
      const int gy = it.baseline + g->yo;
      const int r0 = uiMax(gy, y0), r1 = uiMin(gy + g->h, y0 + lines);
      for (int y = r0; y < r1; ++y) {
        const uint8_t* src = it.font->bits + g->off + (y - gy) * g->w;
        uint16_t* row = dst + (y - y0) * UI_W;
        for (int x = 0; x < g->w; ++x) {
          const int px = gx + x;
          if (px < 0 || px >= UI_W) continue;
          const uint8_t a = src[x];
          if (a) row[px] = uiBlend(row[px], it.color, a);
        }
      }
    }
    pen += g->adv;
  }
}

static inline int uiAlphaFromDist16(int d16) {
  const int t = UI_ARC_HALF16 + 8 - d16;          // 16 units = 1 px ramp, centred on the edge
  if (t <= 0) return 0;
  const int a = t * 16;
  return a > 255 ? 255 : a;
}

// Progress arc: thick half ring from 9 o'clock over the top, round ends, drawn from
// distances (integer maths only, no per-pixel floating point).
static void uiDrawArc(const UiScene& sc, int y0, int lines, uint16_t* dst) {
  const int ya = uiMax(y0, 7), yb = uiMin(y0 + lines, 133);
  const int sx4 = 4 * (UI_CX - 101), sy4 = 4 * UI_CX;      // start cap centre (19, 120)
  for (int y = ya; y < yb; ++y) {
    uint16_t* row = dst + (y - y0) * UI_W;
    const int Yp = 4 * y + 2;
    const int b = 4 * UI_CX - Yp;                          // up is positive
    for (int x = 7; x < 233; ++x) {
      const int Xp = 4 * x + 2;
      const int a = 4 * UI_CX - Xp;                        // left is positive
      int alpha = 0;

      // body: only above the centre line and before the end of the arc
      if (b >= 0) {
        const int q = a * a + b * b;
        if (q > 126000 && q < 205000 && a * sc.arcSin - b * sc.arcCos >= 0) {
          const int r16 = (int)uiIsqrt((uint32_t)q << 4);
          const int d16 = r16 > UI_ARC_R16 ? r16 - UI_ARC_R16 : UI_ARC_R16 - r16;
          alpha = uiAlphaFromDist16(d16);
        }
      }
      // round caps at both ends
      int dx = Xp - sx4, dy = Yp - sy4;
      if (dx > -50 && dx < 50 && dy > -50 && dy < 50) {
        const int d16 = (int)uiIsqrt((uint32_t)(dx * dx + dy * dy) << 4);
        alpha = uiMax(alpha, uiAlphaFromDist16(d16));
      }
      dx = Xp - sc.arcEx4; dy = Yp - sc.arcEy4;
      if (dx > -50 && dx < 50 && dy > -50 && dy < 50) {
        const int d16 = (int)uiIsqrt((uint32_t)(dx * dx + dy * dy) << 4);
        alpha = uiMax(alpha, uiAlphaFromDist16(d16));
      }
      if (alpha) row[x] = uiBlend(row[x], sc.arcColor, (uint8_t)alpha);
    }
  }
}

static void uiDrawAlert(int y0, int lines, uint16_t* dst) {
  if (UI_ALERT_DIM_SHIFT == 1) {
    for (int i = 0; i < lines * UI_W; ++i) dst[i] = (uint16_t)((dst[i] >> 1) & 0x7BEF);
  } else if (UI_ALERT_DIM_SHIFT >= 2) {
    for (int i = 0; i < lines * UI_W; ++i) dst[i] = (uint16_t)((dst[i] >> 2) & 0x39E7);
  }
  const int r0 = uiMax(UI_ALERT_Y, y0), r1 = uiMin(UI_ALERT_Y + UI_ALERT_H, y0 + lines);
  for (int y = r0; y < r1; ++y) {
    const int i0 = (y - UI_ALERT_Y) * UI_ALERT_W;
    uint16_t* row = dst + (y - y0) * UI_W + UI_ALERT_X;
    for (int x = 0; x < UI_ALERT_W; ++x) {
      const uint8_t a = UI_ALERT_A[i0 + x];
      if (a) row[x] = uiBlend(row[x], UI_ALERT_RGB[i0 + x], a);
    }
  }
}

static void uiDrawToast(const UiScene& sc, int y0, int lines, uint16_t* dst) {
  const int R = 12;
  const int r0 = uiMax(sc.ty0, y0), r1 = uiMin(sc.ty1, y0 + lines);
  for (int y = r0; y < r1; ++y) {
    uint16_t* row = dst + (y - y0) * UI_W;
    for (int x = sc.tx0; x < sc.tx1; ++x) {
      const int cx = x < sc.tx0 + R ? sc.tx0 + R : (x >= sc.tx1 - R ? sc.tx1 - R : x);
      const int cy = y < sc.ty0 + R ? sc.ty0 + R : (y >= sc.ty1 - R ? sc.ty1 - R : y);
      uint8_t a = 255;
      if (cx != x || cy != y) {                       // corner: smooth edge
        const float fx = x + 0.5f - cx, fy = y + 0.5f - cy;
        const float c = R + 0.5f - sqrtf(fx * fx + fy * fy);
        a = c <= 0 ? 0 : (c >= 1 ? 255 : (uint8_t)(c * 255));
      }
      if (a) row[x] = uiBlend(row[x], UI_TOAST, a);
    }
  }
  uiDrawText(sc.toastText, y0, lines, dst);
}

// Called by RoundDisplay for each band; dst holds lines * UI_W pixels (native RGB565)
static void uiRenderBand(int y0, int lines, uint16_t* dst) {
  const UiScene& sc = g_scene;
  memcpy(dst, sc.bg + y0 * UI_W, (size_t)lines * UI_W * sizeof(uint16_t));
  if (sc.arcPct > 0) uiDrawArc(sc, y0, lines, dst);
  for (int i = 0; i < sc.nItems; ++i) uiDrawText(sc.items[i], y0, lines, dst);
  if (sc.alert) uiDrawAlert(y0, lines, dst);
  if (sc.toast) uiDrawToast(sc, y0, lines, dst);
}
