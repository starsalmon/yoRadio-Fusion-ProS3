// Game of Life screensaver — logic ported from starsalmon/GoL (desk toy).
// The grid is 1:1 with the panel (ST7789 240x240 or ILI9341 320x240). Three
// render modes match the desk toy: 1:1 (full grid, one pixel per cell), 2x zoom
// and 4x zoom (a viewport of the same grid, scaled to fill the screen). On
// begin and on auto-reseed (extinction or a short cycle) the render mode is
// picked at random, as on the 128x128 OLED desk toy. Colour styles are
// unchanged and applied in grid coordinates at every scale.
#include "screensaver.h"
#if __has_include("ss_caps.h")
#include "ss_caps.h"
#endif
#include "ss_nowplaying.h"
#include "psram_alloc.h"
#include "../displays/dspcore.h"
#include "../core/config.h"
#include <string.h>
#include <math.h>

#ifndef SS_ANIMATED_ENABLED
  #if defined(BOARD_HAS_PSRAM) && DSP_MODEL == DSP_ILI9341
    #define SS_ANIMATED_ENABLED 1
  #else
    #define SS_ANIMATED_ENABLED 0
  #endif
#endif

#if SS_ANIMATED_ENABLED

namespace {

static const int HISTORY = 6;
static const int NUM_RENDERS = 3;   // 0 = 1:1, 1 = 2x zoom, 2 = 4x zoom
static const int MAX_LIFE_WORDS = 16;
static const uint32_t TICK_MS = 33u;     // 30 fps cap; a frame that overruns just lands late
static const uint32_t STATS_MS = 10000u;

int g_gw = 0, g_gh = 0, g_lifeWords = 0;
size_t g_gridBytes = 0;
uint32_t* g_grid = nullptr;
uint32_t* g_next = nullptr;
uint8_t*  g_age = nullptr;
uint8_t*  g_history = nullptr;   // HISTORY * g_gridBytes
uint16_t* g_fb = nullptr;
uint16_t* g_last = nullptr;      // last pushed frame, for dirty strips
int g_histIdx = 0;
uint16_t g_hueShift = 0;
int g_style = 0;
int g_render = 0;
int g_viewX = 0, g_viewY = 0;
uint32_t g_lastMs = 0;
bool g_ok = false;
bool g_haveLast = false;

uint32_t st_lastLog = 0, st_steps = 0, st_draws = 0, st_skipped = 0;
uint32_t st_stepUs = 0, st_renderUs = 0, st_pushUs = 0, st_strips = 0;

inline int idx(int x, int y) { return y * g_gw + x; }
inline int wrapX(int x) { int w = g_gw; x %= w; return x < 0 ? x + w : x; }
inline int wrapY(int y) { int h = g_gh; y %= h; return y < 0 ? y + h : y; }

inline bool getCell(const uint32_t* buf, int x, int y) {
  return (buf[y * g_lifeWords + (x >> 5)] >> (x & 31)) & 1u;
}
inline void setCell(uint32_t* buf, int x, int y, bool v) {
  uint32_t& w = buf[y * g_lifeWords + (x >> 5)];
  const uint32_t bit = 1u << (x & 31);
  if (v) w |= bit;
  else   w &= ~bit;
}

static uint16_t hsvTo565(uint16_t h, uint8_t s, uint8_t v) {
  const uint8_t region = h / 60;
  const uint16_t remainder = (h - region * 60) * 255 / 60;
  const uint8_t p = (v * (255 - s)) >> 8;
  const uint8_t q = (v * (255 - ((s * remainder) >> 8))) >> 8;
  const uint8_t t = (v * (255 - ((s * (255 - remainder)) >> 8))) >> 8;
  uint8_t r, g, b;
  switch (region) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
  }
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static uint16_t heatColor(uint8_t v) {
  uint8_t r, g, b;
  if (v < 64) { r = 0; g = v * 4; b = 255; }
  else if (v < 128) { r = 0; g = 255; b = 255 - (v - 64) * 4; }
  else if (v < 192) { r = (v - 128) * 4; g = 255; b = 0; }
  else { r = 255; g = 255 - (v - 192) * 4; b = 0; }
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static uint16_t styleColorAt(int x, int y, uint8_t ageVal, int style) {
  switch (style) {
    case 0: return 0xFFFF;
    case 1: return hsvTo565((g_hueShift + (uint16_t)x + (uint16_t)y) % 360, 255, 255);
    case 2: return heatColor(ageVal);
    case 3: return hsvTo565((ageVal * 3) % 360, 255, (uint8_t)min(255, ageVal * 2));
    case 4: {
      const float v = sinf(x * 0.12f) + sinf(y * 0.15f) + sinf((x + y) * 0.08f) +
                      sinf(sqrtf((float)(x * x + y * y)) * 0.05f);
      uint16_t h = (uint16_t)((v + 4.0f) * 45.0f) + g_hueShift;
      h %= 360;
      return hsvTo565(h, 255, 255);
    }
    case 5:
      return (uint16_t)(((min(255, ageVal * 2) & 0xF8) << 8) |
                        ((min(255, ageVal / 2) & 0xFC) << 3));
    default: return 0xFFFF;
  }
}

static const char* renderName(int r) {
  switch (r) {
    case 1: return "2x";
    case 2: return "4x";
    default: return "1:1";
  }
}

static void pickViewport() {
  if (g_render <= 0) { g_viewX = 0; g_viewY = 0; return; }
  const int zoom = (g_render == 1) ? 2 : 4;
  g_viewX = random(0, g_gw);
  g_viewY = random(0, g_gh);
  (void)zoom;
}

static void pickRender() {
  g_render = random(0, NUM_RENDERS);
  pickViewport();
  g_haveLast = false;
}

static void randomizeGrid() {
  memset(g_grid, 0, g_gridBytes);
  memset(g_next, 0, g_gridBytes);
  memset(g_age, 0, (size_t)g_gw * (size_t)g_gh);
  for (int y = 0; y < g_gh; y++) {
    for (int x = 0; x < g_gw; x++) {
      setCell(g_grid, x, y, random(100) < 25);
    }
  }
  g_haveLast = false;
}

#if defined(__GNUC__)
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif
// 32-cell bitwise neighbour counts, toroidal, padded rows. W need not be a
// multiple of 32 (240-wide panels keep 16 unused bits in the last word).
static void stepLife() {
  const int H = g_gh, W = g_gw, LW = g_lifeWords;
  const int lastW = (W - 1) >> 5;
  const int lastBit = (W - 1) & 31;
  const uint32_t lastMask = (lastBit == 31) ? 0xFFFFFFFFu : ((1u << (lastBit + 1)) - 1u);

  auto horiz = [&](const uint32_t* row, uint32_t* left, uint32_t* mid, uint32_t* right) {
    for (int w = 0; w < LW; w++) {
      mid[w] = row[w];
      const uint32_t prev = (w == 0) ? row[lastW] : row[w - 1];
      const uint32_t nxt  = (w == lastW) ? row[0] : ((w + 1 < LW) ? row[w + 1] : 0);
      if (w == 0) left[w] = (row[w] << 1) | ((prev >> lastBit) & 1u);
      else        left[w] = (row[w] << 1) | (prev >> 31);
      if (w == lastW) right[w] = ((row[w] >> 1) | (nxt << lastBit)) & lastMask;
      else            right[w] = (row[w] >> 1) | (nxt << 31);
    }
  };
  auto add3 = [](uint32_t a, uint32_t b, uint32_t c, uint32_t& s0, uint32_t& s1) {
    const uint32_t ab = a ^ b;
    s0 = ab ^ c;
    s1 = (a & b) | (ab & c);
  };

  uint32_t l0[MAX_LIFE_WORDS], m0[MAX_LIFE_WORDS], r0[MAX_LIFE_WORDS];
  uint32_t l1[MAX_LIFE_WORDS], m1[MAX_LIFE_WORDS], r1[MAX_LIFE_WORDS];
  uint32_t l2[MAX_LIFE_WORDS], m2[MAX_LIFE_WORDS], r2[MAX_LIFE_WORDS];

  for (int y = 0; y < H; y++) {
    const uint32_t* rowUp = g_grid + ((y == 0) ? (H - 1) : (y - 1)) * LW;
    const uint32_t* row   = g_grid + y * LW;
    const uint32_t* rowDn = g_grid + ((y == H - 1) ? 0 : (y + 1)) * LW;
    horiz(rowUp, l0, m0, r0);
    horiz(row,   l1, m1, r1);
    horiz(rowDn, l2, m2, r2);
    uint32_t* out = g_next + y * LW;
    for (int w = 0; w < LW; w++) {
      uint32_t a0, a1, c0, c1, b0, b1;
      add3(l0[w], m0[w], r0[w], a0, a1);
      c0 = l1[w] ^ r1[w];
      c1 = l1[w] & r1[w];
      add3(l2[w], m2[w], r2[w], b0, b1);

      const uint32_t t0 = a0 ^ c0;
      const uint32_t ca = a0 & c0;
      const uint32_t t1 = a1 ^ c1 ^ ca;
      const uint32_t t2 = (a1 & c1) | (ca & (a1 ^ c1));

      const uint32_t n0 = t0 ^ b0;
      const uint32_t cb = t0 & b0;
      const uint32_t n1 = t1 ^ b1 ^ cb;
      const uint32_t cb2 = (t1 & b1) | (cb & (t1 ^ b1));
      const uint32_t n2 = t2 ^ cb2;
      const uint32_t n3 = t2 & cb2;
      uint32_t bits = (n1 & ~n2 & ~n3) & (n0 | row[w]);
      if (w == lastW) bits &= lastMask;
      if (w > lastW) bits = 0;
      out[w] = bits;
    }
    const uint32_t* nw = out;
    uint8_t* ageRow = g_age + y * W;
    for (int x = 0; x < W; x++) {
      if ((nw[x >> 5] >> (x & 31)) & 1u) {
        const uint8_t a = ageRow[x];
        ageRow[x] = (a > 247) ? 255 : (uint8_t)(a + 8);
      } else {
        const uint8_t a = ageRow[x];
        ageRow[x] = (a < 3) ? 0 : (uint8_t)(a - 3);
      }
    }
  }
  uint32_t* tmp = g_grid;
  g_grid = g_next;
  g_next = tmp;
}
#if defined(__GNUC__)
#pragma GCC pop_options
#endif

static bool isExtinct() {
  const size_t n = g_gridBytes / sizeof(uint32_t);
  for (size_t i = 0; i < n; i++)
    if (g_grid[i]) return false;
  return true;
}

static void clearHistory() {
  memset(g_history, 0, (size_t)HISTORY * g_gridBytes);
  g_histIdx = 0;
}

static bool cycleDetected() {
  for (int i = 0; i < HISTORY; i++) {
    if (memcmp(g_grid, g_history + (size_t)i * g_gridBytes, g_gridBytes) == 0) return true;
  }
  return false;
}

static void fillCell(int px, int py, int pix, uint16_t color, int sw, int sh) {
  for (int dy = 0; dy < pix; dy++) {
    const int y = py + dy;
    if ((unsigned)y >= (unsigned)sh) continue;
    uint16_t* row = g_fb + y * sw;
    if (pix == 1) {
      if ((unsigned)px < (unsigned)sw) row[px] = color;
    } else {
      for (int dx = 0; dx < pix; dx++) {
        const int x = px + dx;
        if ((unsigned)x < (unsigned)sw) row[x] = color;
      }
    }
  }
}

static void renderFrame() {
  const int sw = dsp.width();
  const int sh = dsp.height();
  const int zoom = (g_render <= 0) ? 1 : (g_render == 1) ? 2 : 4;
  const int vw = g_gw / zoom;
  const int vh = g_gh / zoom;
  const int pix = zoom;
  if (zoom == 1) {
    for (int y = 0; y < g_gh && y < sh; y++) {
      uint16_t* row = g_fb + y * sw;
      const uint8_t* ageRow = g_age + y * g_gw;
      for (int x = 0; x < g_gw && x < sw; x++) {
        row[x] = getCell(g_grid, x, y) ? styleColorAt(x, y, ageRow[x], g_style) : 0;
      }
    }
    return;
  }
  for (int sy = 0; sy < vh; sy++) {
    const int gy = wrapY(g_viewY + sy);
    const uint8_t* ageRow = g_age + gy * g_gw;
    const int py0 = sy * pix;
    for (int sx = 0; sx < vw; sx++) {
      const int gx = wrapX(g_viewX + sx);
      const uint16_t color = getCell(g_grid, gx, gy) ? styleColorAt(gx, gy, ageRow[gx], g_style) : 0;
      fillCell(sx * pix, py0, pix, color, sw, sh);
    }
  }
}

static int effectiveStyle() {
  const uint8_t cfg = screensaver_golStyleClamp(config.store.screensaverGolStyle);
  if (cfg <= SS_GOL_STYLE_COUNT - 1) return (int)cfg;
  return g_style;
}

static void maybeReseed() {
  if (!isExtinct() && !cycleDetected()) return;
  randomizeGrid();
  clearHistory();
  const uint8_t cfg = screensaver_golStyleClamp(config.store.screensaverGolStyle);
  if (cfg == SS_GOL_STYLE_AUTO) {
    g_style = random(0, SS_GOL_STYLE_COUNT);
  }
  pickRender();
  Serial.printf("[GOL] reseed style=%d render=%s view=%d,%d\n",
                g_style, renderName(g_render), g_viewX, g_viewY);
}

static void markOverlayStrips(uint8_t* force, int strips, int sh) {
  int bandH = 0;
  if (ss_toast_needsFrame()) {
    const int h = ss_toast_bandHeight();
    if (h > bandH) bandH = h;
  }
  if (screensaver_np_needsFrame() || screensaver_np_isActive()) {
    // Cover the bottom 64 px (the now-playing / toast band). paintFb then marks exact strips.
    if (bandH < 64) bandH = 64;
  }
  if (bandH < 1) return;
  for (int s = (sh - bandH) / SS_BLIT_STRIP; s < strips; s++) {
    if (s >= 0) force[s] = 1;
  }
}

}  // namespace

void ss_gol_end();

bool ss_gol_begin() {
  ss_gol_end();
  int w = dsp.width();
  int h = dsp.height();
  if (w < 16 || h < 16) return false;
  w = (w / 4) * 4;
  h = (h / 4) * 4;
  if (w < 16 || h < 16) return false;
  g_gw = w;
  g_gh = h;
  g_lifeWords = (g_gw + 31) / 32;
  if (g_lifeWords > MAX_LIFE_WORDS) { g_gw = 0; return false; }
  g_gridBytes = (size_t)g_gh * (size_t)g_lifeWords * sizeof(uint32_t);
  const size_t fbBytes = (size_t)dsp.width() * (size_t)dsp.height() * sizeof(uint16_t);

  g_grid = (uint32_t*)yo_psram_malloc(g_gridBytes);
  g_next = (uint32_t*)yo_psram_malloc(g_gridBytes);
  g_age = (uint8_t*)yo_psram_malloc((size_t)g_gw * (size_t)g_gh);
  g_history = (uint8_t*)yo_psram_malloc((size_t)HISTORY * g_gridBytes);
  g_fb = (uint16_t*)yo_psram_malloc(fbBytes);
  g_last = (uint16_t*)yo_psram_malloc(fbBytes);
  if (!g_grid || !g_next || !g_age || !g_history || !g_fb || !g_last) {
    ss_gol_end();
    return false;
  }
  memset(g_fb, 0, fbBytes);
  memset(g_last, 0, fbBytes);
  g_style = random(0, SS_GOL_STYLE_COUNT);
  g_hueShift = 0;
  randomizeGrid();
  clearHistory();
  pickRender();
  g_ok = true;
  g_lastMs = 0;
  st_lastLog = millis();
  st_steps = st_draws = st_skipped = 0;
  st_stepUs = st_renderUs = st_pushUs = st_strips = 0;
  Serial.printf("[GOL] start grid %dx%d (%u B/bitmap, PSRAM) render=%s\n",
                g_gw, g_gh, (unsigned)g_gridBytes, renderName(g_render));
  return true;
}

void ss_gol_end() {
  yo_psram_free(g_grid); g_grid = nullptr;
  yo_psram_free(g_next); g_next = nullptr;
  yo_psram_free(g_age); g_age = nullptr;
  yo_psram_free(g_history); g_history = nullptr;
  yo_psram_free(g_fb); g_fb = nullptr;
  yo_psram_free(g_last); g_last = nullptr;
  g_ok = false;
  g_haveLast = false;
  g_gw = g_gh = 0;
}

void ss_gol_tick() {
  if (!g_ok || !g_fb) return;
  const uint32_t now = millis();
  if (g_lastMs && (uint32_t)(now - g_lastMs) < TICK_MS) return;
  g_lastMs = now;

  g_style = effectiveStyle();
  g_hueShift = (g_hueShift + 2) % 360;

  const uint32_t t0 = micros();
  stepLife();
  maybeReseed();
  memcpy(g_history + (size_t)g_histIdx * g_gridBytes, g_grid, g_gridBytes);
  g_histIdx = (g_histIdx + 1) % HISTORY;
  const uint32_t t1 = micros();

  const int sw = dsp.width(), sh = dsp.height();
  const int strips = (sh + SS_BLIT_STRIP - 1) / SS_BLIT_STRIP;
  renderFrame();

  uint8_t mask[32];
  memset(mask, 0, sizeof(mask));
  uint8_t force[32];
  memset(force, 0, sizeof(force));
  const bool overlay = screensaver_np_needsFrame() || screensaver_np_isActive() || ss_toast_needsFrame();
  if (overlay) markOverlayStrips(force, strips, sh);

  const size_t rowBytes = (size_t)sw * sizeof(uint16_t);
  bool any = !g_haveLast;
  for (int s = 0; s < strips; s++) {
    if (force[s] || !g_haveLast) { mask[s] = 1; any = true; continue; }
    const int y0 = s * SS_BLIT_STRIP;
    int rows = SS_BLIT_STRIP;
    if (y0 + rows > sh) rows = sh - y0;
    if (memcmp(g_fb + (size_t)y0 * sw, g_last + (size_t)y0 * sw, (size_t)rows * rowBytes) != 0) {
      mask[s] = 1;
      any = true;
    }
  }
  const uint32_t t2 = micros();

  if (!any) {
    st_skipped++;
    st_stepUs += t1 - t0;
    st_steps++;
  } else {
    screensaver_np_paintFb(g_fb, sw, sh, mask);
    ss_toast_paintFb(g_fb, sw, sh, mask);
    screensaver_np_healStrips(mask, strips);
    ss_toast_healStrips(mask, strips);
    int n = 0;
    for (int s = 0; s < strips; s++) n += mask[s];
    const uint32_t t3 = micros();
    screensaver_blit(g_fb, mask);
    const uint32_t t4 = micros();
    memcpy(g_last, g_fb, (size_t)sw * (size_t)sh * sizeof(uint16_t));
    g_haveLast = true;
    st_stepUs += t1 - t0;
    st_renderUs += t3 - t1;
    st_pushUs += t4 - t3;
    st_strips += n;
    st_draws++;
    st_steps++;
  }

  if ((uint32_t)(now - st_lastLog) >= STATS_MS) {
    const uint32_t dt = now - st_lastLog;
    const float fps = (dt > 0 && st_steps) ? (1000.0f * (float)st_steps / (float)dt) : 0.0f;
    const unsigned step = st_steps ? (unsigned)(st_stepUs / st_steps) : 0;
    const unsigned rnd = st_draws ? (unsigned)(st_renderUs / st_draws) : 0;
    const unsigned push = st_draws ? (unsigned)(st_pushUs / st_draws) : 0;
    const unsigned stripsAvg = st_draws ? (unsigned)(st_strips / st_draws) : 0;
    Serial.printf("[GOL] %dx%d %s  %.1f fps (step %u us) | draw %u +%u skipped (render %u us, push %u us, %u/%d strips)\n",
                  g_gw, g_gh, renderName(g_render), fps, step, (unsigned)st_draws,
                  (unsigned)st_skipped, rnd, push, stripsAvg, strips);
    st_lastLog = now;
    st_steps = st_draws = st_skipped = 0;
    st_stepUs = st_renderUs = st_pushUs = st_strips = 0;
  }
}

#else

bool ss_gol_begin() { return false; }
void ss_gol_end() {}
void ss_gol_tick() {}

#endif
