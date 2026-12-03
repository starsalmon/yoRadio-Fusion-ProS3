// Now-playing band overlay on screensavers (bottom band, metadata-triggered).
#include "ss_nowplaying.h"
#include "../core/options.h"
#include "../core/config.h"
#include "../core/display.h"
#include "../displays/tools/l10n.h"
#include "../displays/dspcore.h"
#include "screensaver.h"
#include "psram_alloc.h"
#include <string.h>

#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
#include "../core/bt_companion.h"
#endif

#ifdef DSP_LCD

void screensaver_np_reset() {}
void screensaver_np_onEnter() {}
void screensaver_np_onMetadata() {}
bool screensaver_np_isActive() { return false; }
bool screensaver_np_needsFrame() { return false; }
int  screensaver_np_bandHeight() { return 0; }
void screensaver_np_healStrips(uint8_t*, int) {}
void screensaver_np_paintFb(uint16_t*, int, int, uint8_t*) {}
void screensaver_np_drawClockBand() {}
void screensaver_np_tick() {}
void ss_toast_show(int) {}
void ss_toast_tick() {}
bool ss_toast_isActive() { return false; }
bool ss_toast_needsFrame() { return false; }
int  ss_toast_bandHeight() { return 0; }
void ss_toast_paintFb(uint16_t*, int, int, uint8_t*) {}
void ss_toast_healStrips(uint8_t*, int) {}
void ss_toast_drawPanel(bool) {}
bool ss_toast_consumePlayerHeal() { return false; }

#else

#include "../displays/fonts/yo_freefonts.h"
#include <Adafruit_GFX.h>

#ifndef SCREENSAVER_NP_DURATION_DEFAULT
#define SCREENSAVER_NP_DURATION_DEFAULT 5
#endif

namespace {

constexpr uint16_t kBandBg = 0x1082;
constexpr uint16_t kTitleFg = 0xFFFF;
constexpr uint16_t kSubFg = 0xC618;
constexpr int kPadX = 8;
constexpr int kPadY = 4;

class FbGfx : public Adafruit_GFX {
 public:
  FbGfx(uint16_t* fb, int w, int h) : Adafruit_GFX(w, h), _fb(fb), _w(w), _h(h) { setTextWrap(false); }
  void drawPixel(int16_t x, int16_t y, uint16_t color) override {
    if (x < 0 || y < 0 || x >= _w || y >= _h || !_fb) return;
    _fb[(size_t)y * (size_t)_w + (size_t)x] = color;
  }
 private:
  uint16_t* _fb;
  int _w, _h;
};

struct Lines {
  char song[96];
  char artist[96];
  char station[64];
};

static void truncateEllipsis(char* s, size_t cap, const GFXfont* font, int maxPx) {
  if (!s || !font || maxPx <= 0) return;
  if ((int)yoStringWidth(font, s) <= maxPx) return;
  size_t len = strlen(s);
  if (len < 4) return;
  while (len > 1) {
    s[--len] = '\0';
    char tmp[160];
    snprintf(tmp, sizeof(tmp), "%s...", s);
    if ((int)yoStringWidth(font, tmp) <= maxPx) {
      snprintf(s, cap, "%s", tmp);
      return;
    }
  }
}

static char* splitArtistTitle(char* tmp) {
  char* dmp = strstr(tmp, " - ");
  if (!dmp) return nullptr;
  *dmp = '\0';
  return dmp + 3;
}

static bool buildLines(Lines& out) {
  memset(&out, 0, sizeof(out));
#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
  if (config.getMode() == PM_BLUETOOTH) {
    char t[96], a[96];
    btcompanion_getRxMetadata(t, sizeof(t), a, sizeof(a));
    if (t[0] || a[0]) {
      if (t[0]) strlcpy(out.song, t, sizeof(out.song));
      else strlcpy(out.song, a, sizeof(out.song));
      if (t[0] && a[0]) strlcpy(out.artist, a, sizeof(out.artist));
      if (config.station.name[0]) strlcpy(out.station, config.station.name, sizeof(out.station));
      return out.song[0] != '\0';
    }
    return false;
  }
#endif
  if (config.station.title[0] == '\0') return false;
  if (strcmp_P(config.station.title, LANG::const_PlConnect) == 0) return false;
  if (strcmp_P(config.station.title, LANG::const_PlStopped) == 0) return false;
  if (strstr(config.station.title, "timeout") != nullptr) return false;

  static char tmp[BUFLEN];
  strlcpy(tmp, config.station.title, sizeof(tmp));
  char* split = splitArtistTitle(tmp);
  if (split) {
    strlcpy(out.song, tmp, sizeof(out.song));
    strlcpy(out.artist, split, sizeof(out.artist));
  } else {
    strlcpy(out.song, config.station.title, sizeof(out.song));
  }

  const char* st = config.station.name;
  if (st[0] && strcmp(st, out.song) != 0 && strcmp(st, out.artist) != 0 &&
      strcmp(st, config.station.title) != 0) {
    strlcpy(out.station, st, sizeof(out.station));
  }
  return out.song[0] != '\0';
}

static int bandHeight(const Lines& L) {
  const GFXfont* fMain = yoScrollFont(2);
  const int lh = yoFontHeight(fMain);
  int h = kPadY * 2 + lh;
  if (L.artist[0]) h += lh;
  if (L.station[0]) h += yoFontHeight(yoScrollFont(6)) + 2;
  return h < 36 ? 36 : h;
}

static void paintBandAt(Adafruit_GFX& gfx, int x0, int y0, int bandW, int bandH, const Lines& L) {
  gfx.fillRect(x0, y0, bandW, bandH, kBandBg);
  const int textW = bandW - kPadX * 2;
  const GFXfont* fMain = yoScrollFont(2);
  const GFXfont* fSub = yoScrollFont(6);
  int y = y0 + kPadY + yoBaselineOffset(fMain);

  char line[96];
  if (L.song[0]) {
    strlcpy(line, L.song, sizeof(line));
    truncateEllipsis(line, sizeof(line), fMain, textW);
    yoApplyFont(gfx, fMain);
    gfx.setCursor(x0 + kPadX, y);
    yoPrintUtf8(gfx, line, kTitleFg, kBandBg, fMain);
    y += yoFontHeight(fMain);
  }
  if (L.artist[0]) {
    strlcpy(line, L.artist, sizeof(line));
    truncateEllipsis(line, sizeof(line), fMain, textW);
    yoApplyFont(gfx, fMain);
    gfx.setCursor(x0 + kPadX, y);
    yoPrintUtf8(gfx, line, kSubFg, kBandBg, fMain);
    y += yoFontHeight(fMain);
  }
  if (L.station[0]) {
    strlcpy(line, L.station, sizeof(line));
    truncateEllipsis(line, sizeof(line), fSub, textW);
    yoApplyFont(gfx, fSub);
    gfx.setCursor(x0 + kPadX, y + 2);
    yoPrintUtf8(gfx, line, kSubFg, kBandBg, fSub);
  }
}

// Panel drawing for the clock saver / player page.
// Adafruit_SPITFT's fillRect/drawPixel open their own SPI transaction, and the ESP32
// SPI transaction lock is not recursive, so GFX text/fill calls must never run inside
// dsp.startWrite()/endWrite() (that deadlocks DspTask while it holds the bus lock).
// Render the band once into a PSRAM buffer and push it in one short transaction, the
// same way screensaver_blit() pushes frames.
struct BandCache {
  uint16_t* buf = nullptr;
  int w = 0, h = 0;
  uint32_t lastPushMs = 0;
  void release() { yo_psram_free(buf); buf = nullptr; w = h = 0; lastPushMs = 0; }
  bool render(const Lines& L, int bandW, int bandH) {
    release();
    if (bandW <= 0 || bandH <= 0) return false;
    buf = (uint16_t*)yo_psram_malloc((size_t)bandW * (size_t)bandH * sizeof(uint16_t));
    if (!buf) return false;
    w = bandW; h = bandH;
    FbGfx gfx(buf, w, h);
    paintBandAt(gfx, 0, 0, w, h, L);
    return true;
  }
};

constexpr uint32_t kPanelPushMs = 100;

// Draw L as a bottom band on the panel. Re-pushed at most every kPanelPushMs so
// widgets that repaint underneath (bouncing clock) cannot leave holes for long.
static void pushBand(BandCache& c, const Lines& L, int bandH) {
  const int w = dsp.width();
  const int h = dsp.height();
  const uint32_t now = millis();
  if (c.buf && c.w == w && c.h == bandH && (uint32_t)(now - c.lastPushMs) < kPanelPushMs) return;
  if (!c.buf || c.w != w || c.h != bandH) c.render(L, w, bandH);
  c.lastPushMs = now;
  if (c.buf) {
    dsp.startWrite();
    dsp.setAddrWindow(0, h - bandH, w, bandH);
    dsp.writePixels(c.buf, (uint32_t)w * (uint32_t)bandH);
    dsp.endWrite();
  } else {
    // No PSRAM: each GFX primitive takes the bus lock and its own transaction.
    paintBandAt(dsp, 0, h - bandH, w, bandH, L);
  }
}

static BandCache s_npCache;
static BandCache s_toastCache;

static char s_sig[192];
static char s_pending[192];
static uint32_t s_pendingAt = 0;
static uint32_t s_hideMs = 0;
static uint8_t s_bandH = 0;
static bool s_heal = false;
static Lines s_lines;
constexpr uint32_t kDebounceMs = 300;

constexpr uint32_t kToastMs = 2000;
static Lines s_toastLines;
static uint32_t s_toastHideMs = 0;
static uint8_t s_toastBandH = 0;
static bool s_toastHeal = false;
static bool s_toastPlayerHeal = false;
static bool s_toastOnPlayer = false;   // band was pushed on the player page this showing

static int toastBandHeight(const Lines& L) {
  const GFXfont* fMain = yoScrollFont(2);
  int h = kPadY * 2 + yoFontHeight(fMain);
  return h < 24 ? 24 : h;
}

static const char* toastLabel(int mode) {
  switch (mode) {
    case SS_TOAST_CLOCK: return "Screensaver: Clock";
    case SS_TOAST_GOL:   return "Screensaver: Game of Life";
    case SS_TOAST_FLUID: return "Screensaver: Fluid";
    default:             return "Screensaver: Off";
  }
}

static bool toastCanDraw() {
  if (!config.store.dspon || display.panelAsleep) return false;
  const displayMode_e m = display.mode();
  if (m == UPDATING || m == SLEEPING || m == SCREENBLANK) return false;
  return true;
}

static bool eligible() {
  if (!config.isScreensaver) return false;
  if (display.mode() != SCREENSAVER) return false;
  if (!config.store.dspon || display.panelAsleep) return false;
  return true;
}

static void makeSignature(char* dst, size_t cap) {
  Lines L;
  if (!buildLines(L)) {
    dst[0] = '\0';
    return;
  }
  snprintf(dst, cap, "%s|%s|%s", L.song, L.artist, L.station);
}

static void armOverlay() {
  if (!buildLines(s_lines)) return;
  s_bandH = (uint8_t)bandHeight(s_lines);
  s_npCache.release();
  const uint32_t now = millis();
  s_hideMs = now + (uint32_t)config.store.screensaverNpDuration * 1000u;
  s_heal = false;
}

}  // namespace

void screensaver_np_reset() {
  s_npCache.release();
  s_sig[0] = '\0';
  s_pending[0] = '\0';
  s_pendingAt = 0;
  s_hideMs = 0;
  s_heal = false;
  memset(&s_lines, 0, sizeof(s_lines));
}

void screensaver_np_onEnter() {
  // leave() has just reset; remember the title already on screen so an ICY
  // repeat of the same track does not flash the band.
  makeSignature(s_sig, sizeof(s_sig));
  s_pending[0] = '\0';
  s_pendingAt = 0;
}

void screensaver_np_onMetadata() {
  char sig[192];
  makeSignature(sig, sizeof(sig));
  if (sig[0] == '\0') return;
  if (strcmp(sig, s_sig) == 0) {
    s_pending[0] = '\0';
    s_pendingAt = 0;
    return;
  }
  if (!eligible()) {
    // Keep the signature current while blanked/asleep so turning the panel
    // back on does not treat the existing title as a new change.
    strlcpy(s_sig, sig, sizeof(s_sig));
    s_pending[0] = '\0';
    s_pendingAt = 0;
    return;
  }
  // Settle bursty metadata (ICY/BT) for kDebounceMs before showing the latest.
  if (s_pending[0] && strcmp(s_pending, sig) == 0) return;
  strlcpy(s_pending, sig, sizeof(s_pending));
  s_pendingAt = millis();
}

bool screensaver_np_isActive() {
  if (s_hideMs == 0) return false;
  return (int32_t)(millis() - s_hideMs) < 0;
}

bool screensaver_np_needsFrame() { return screensaver_np_isActive() || s_heal; }

int screensaver_np_bandHeight() { return s_bandH > 0 ? (int)s_bandH : bandHeight(s_lines); }

void screensaver_np_tick() {
  if (s_pending[0] && (int32_t)(millis() - s_pendingAt) >= (int32_t)kDebounceMs) {
    if (eligible() && strcmp(s_pending, s_sig) != 0) {
      strlcpy(s_sig, s_pending, sizeof(s_sig));
      armOverlay();
    }
    s_pending[0] = '\0';
    s_pendingAt = 0;
  }
  if (s_hideMs == 0) return;
  if ((int32_t)(millis() - s_hideMs) >= 0) {
    s_hideMs = 0;
    s_heal = true;
  }
}

void screensaver_np_healStrips(uint8_t* stripMask, int stripCount) {
  if (!s_heal || !stripMask || stripCount <= 0 || s_bandH == 0) return;
  const int h = dsp.height();
  const int y0 = h - (int)s_bandH;
  const int s0 = y0 / SS_BLIT_STRIP;
  const int s1 = (h - 1) / SS_BLIT_STRIP;
  for (int s = s0; s <= s1 && s < stripCount; s++) stripMask[s] = 1;
  s_heal = false;
}

void screensaver_np_paintFb(uint16_t* fb, int w, int h, uint8_t* stripMask) {
  if (!fb || !stripMask || !screensaver_np_isActive()) return;
  const int bandH = s_bandH > 0 ? s_bandH : bandHeight(s_lines);
  const int y0 = h - bandH;
  FbGfx gfx(fb, w, h);
  paintBandAt(gfx, 0, y0, w, bandH, s_lines);
  const int s0 = y0 / SS_BLIT_STRIP;
  const int s1 = (h - 1) / SS_BLIT_STRIP;
  const int strips = (h + SS_BLIT_STRIP - 1) / SS_BLIT_STRIP;
  for (int s = s0; s <= s1 && s < strips; s++) stripMask[s] = 1;
}

void screensaver_np_drawClockBand() {
  if (!screensaver_np_isActive()) {
    if (s_heal) {
      const int h = dsp.height();
      const int bandH = s_bandH > 0 ? s_bandH : 40;
      dsp.fillRect(0, h - bandH, dsp.width(), bandH, 0x0000);  // own transaction
      s_heal = false;
      s_npCache.release();
    }
    return;
  }
  const int bandH = s_bandH > 0 ? s_bandH : bandHeight(s_lines);
  pushBand(s_npCache, s_lines, bandH);
}

void ss_toast_show(int mode) {
  memset(&s_toastLines, 0, sizeof(s_toastLines));
  strlcpy(s_toastLines.song, toastLabel(mode), sizeof(s_toastLines.song));
  s_toastBandH = (uint8_t)toastBandHeight(s_toastLines);
  s_toastCache.release();
  s_toastHideMs = millis() + kToastMs;
  s_toastHeal = false;
  s_toastPlayerHeal = false;
  s_toastOnPlayer = false;
}

void ss_toast_tick() {
  if (s_toastHideMs == 0) return;
  if ((int32_t)(millis() - s_toastHideMs) >= 0) {
    s_toastHideMs = 0;
    s_toastHeal = true;
    // Only the player page needs its footer restored, and only if the band was drawn there.
    s_toastPlayerHeal = s_toastOnPlayer;
    s_toastOnPlayer = false;
  }
}

bool ss_toast_isActive() {
  if (s_toastHideMs == 0) return false;
  return (int32_t)(millis() - s_toastHideMs) < 0;
}

bool ss_toast_needsFrame() { return ss_toast_isActive() || s_toastHeal; }

int ss_toast_bandHeight() {
  return s_toastBandH > 0 ? (int)s_toastBandH : 24;
}

void ss_toast_paintFb(uint16_t* fb, int w, int h, uint8_t* stripMask) {
  if (!fb || !stripMask || !ss_toast_isActive()) return;
  const int bandH = ss_toast_bandHeight();
  const int y0 = h - bandH;
  FbGfx gfx(fb, w, h);
  paintBandAt(gfx, 0, y0, w, bandH, s_toastLines);
  const int s0 = y0 / SS_BLIT_STRIP;
  const int s1 = (h - 1) / SS_BLIT_STRIP;
  const int strips = (h + SS_BLIT_STRIP - 1) / SS_BLIT_STRIP;
  for (int s = s0; s <= s1 && s < strips; s++) stripMask[s] = 1;
}

void ss_toast_healStrips(uint8_t* stripMask, int stripCount) {
  if (!s_toastHeal || !stripMask || stripCount <= 0) return;
  const int h = dsp.height();
  const int y0 = h - ss_toast_bandHeight();
  const int s0 = y0 / SS_BLIT_STRIP;
  const int s1 = (h - 1) / SS_BLIT_STRIP;
  for (int s = s0; s <= s1 && s < stripCount; s++) stripMask[s] = 1;
  s_toastHeal = false;
}

void ss_toast_drawPanel(bool onPlayer) {
  if (!toastCanDraw()) return;
  if (onPlayer && ss_toast_isActive()) s_toastOnPlayer = true;
  const int w = dsp.width();
  const int h = dsp.height();
  const int bandH = ss_toast_bandHeight();
  if (!ss_toast_isActive()) {
    if (s_toastHeal) {
      dsp.fillRect(0, h - bandH, w, bandH, 0x0000);  // own transaction
      s_toastHeal = false;
      s_toastCache.release();
    }
    return;
  }
  pushBand(s_toastCache, s_toastLines, bandH);
}

bool ss_toast_consumePlayerHeal() {
  if (!s_toastPlayerHeal) return false;
  s_toastPlayerHeal = false;
  s_toastHeal = false;
  s_toastCache.release();
  return true;
}

#endif  // DSP_LCD
