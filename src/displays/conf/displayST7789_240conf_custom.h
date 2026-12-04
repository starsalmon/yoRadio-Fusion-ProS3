/*************************************************************************************
    ST7789 240x240 displays configuration file.
*************************************************************************************/

#ifndef displayST7789conf_h
#define displayST7789conf_h

#include "../../core/config.h"

#define DSP_WIDTH       240
#define TFT_FRAMEWDT    8
#define MAX_WIDTH       DSP_WIDTH-TFT_FRAMEWDT*2
#define PLMITEMS        11
#define PLMITEMLENGHT   40
#define PLMITEMHEIGHT   22

#if BITRATE_FULL
  #define TITLE_FIX 64
#else
  #define TITLE_FIX 0
#endif

#define bootLogoTop     20

/* April layout: 64x64 station logo on the left, smaller clock on the right, one shared band
   under the title lines. Date window is capped so its background stays to the right of the logo. */
#define APRIL_LOGO_SIZE    64
#define APRIL_LOGO_LEFT    TFT_FRAMEWDT
#define APRIL_LOGO_TOP     90    /* was 102; title2 (Bold12 at y 60, 19 px) ends at y 79 */
#define APRIL_CLOCK_BASE   134   /* was 146; digits 35 px tall occupy y 99..134 */
#define APRIL_DATE_RIGHT   4     /* WA_RIGHT margin */
#define APRIL_DATE_GAP     4     /* gap between logo and date clear box */
#define APRIL_DATE_MAX_W   (DSP_WIDTH - (APRIL_LOGO_LEFT + APRIL_LOGO_SIZE + APRIL_DATE_GAP) - APRIL_DATE_RIGHT) /* 160 */

/* SROLLS  */
// ST7789_240 has no station-num / play-mode side widgets — use full header width.
const ScrollConfig metaConf       PROGMEM = {{ TFT_FRAMEWDT, 4, 3, WA_CENTER }, 140, true, MAX_WIDTH, 5000, 5, 30 };
const ScrollConfig title1Conf     PROGMEM = {{ TFT_FRAMEWDT, 40, 2, WA_LEFT }, 140, true, MAX_WIDTH-TITLE_FIX, 5000, 4, 30 };
const ScrollConfig title2Conf     PROGMEM = {{ TFT_FRAMEWDT, 60, 2, WA_LEFT }, 140, false, MAX_WIDTH, 5000, 4, 30 };
const ScrollConfig playlistConf   PROGMEM = {{ TFT_FRAMEWDT, 112, 2, WA_LEFT }, 140, true, MAX_WIDTH, 0, 2, 30 };
const ScrollConfig apTitleConf    PROGMEM = {{ TFT_FRAMEWDT, TFT_FRAMEWDT, 3, WA_CENTER }, 140, false, MAX_WIDTH, 0, 4, 20 };
const ScrollConfig apSettConf     PROGMEM = {{ TFT_FRAMEWDT, 240-TFT_FRAMEWDT-16, 2, WA_LEFT }, 140, false, MAX_WIDTH, 0, 4, 30 };
const ScrollConfig weatherConf    PROGMEM = {{ TFT_FRAMEWDT, 80, 2, WA_CENTER }, 140, false, MAX_WIDTH, 0, 1, 25 };

/* BACKGROUNDS  */
const FillConfig   metaBGConf     PROGMEM = {{ 0, 0, 0, WA_LEFT }, DSP_WIDTH, 34, false };
const FillConfig   metaBGConfLine PROGMEM = {{ 3, 33, 0, WA_CENTER }, DSP_WIDTH - 2, 1, true };
const FillConfig   metaBGConfInv  PROGMEM = {{ 0, 34, 0, WA_LEFT }, DSP_WIDTH, 1, false };
const FillConfig   volbarConf     PROGMEM = {{ TFT_FRAMEWDT, 220, 0, WA_LEFT }, MAX_WIDTH, 6, true };
const FillConfig  playlBGConf     PROGMEM = {{ 0, 107, 0, WA_LEFT }, DSP_WIDTH, 24, false };
const FillConfig  heapbarConf     PROGMEM = {{ 0, 239, 0, WA_LEFT }, DSP_WIDTH, 1, false };

/* Footer (bitmap icons + DejaVu text — same idea as ILI9341 custom layout).
 * Volbar sits at y 220 (was 226) so the status row is not cramped against the bottom edge.
 * No speaker icon or volume % in this row (volume is the bar below). */
#define VOLBAR_TOP         220
#define ICON_BOTTOM_Y      (VOLBAR_TOP - 1)
#define TEXT_BOTTOM_Y      (VOLBAR_TOP - 1)
#define TEXT_ICON_SPACING  2
#define LAN_ICON_W         18
#define LAN_ICON_H         18
#define VOL_ICON_W         18
#define VOL_ICON_H         18
#define BT_ICON_W          17
#define BT_ICON_H          16
#define BAT_BOLT_W         9
#define BAT_BOLT_H         12
#define BAT_ICON_W         22
#define BAT_ICON_H         12
#define RSSI_ICON_W        24
#define RSSI_ICON_H        17
#define LAN_ICON_TOP       (ICON_BOTTOM_Y - LAN_ICON_H)
#define LAN_ICON_LEFT      (TFT_FRAMEWDT)
#define IP_TEXT_LEFT       (LAN_ICON_LEFT + LAN_ICON_W + TEXT_ICON_SPACING)
#define VOL_ICON_TOP       (ICON_BOTTOM_Y - VOL_ICON_H - 1)
#define VOL_ICON_LEFT      ((DSP_WIDTH / 2) - 10)
#define VOL_TEXT_LEFT      (VOL_ICON_LEFT + VOL_ICON_W + TEXT_ICON_SPACING)
#define BAR_TEXT_TOP       (TEXT_BOTTOM_Y - 13)                  /* DejaVuSans8 line is 13 px; sit just above the volbar */
/* Footer after dropping the speaker icon and volume % (shown on the volbar instead):
 *   LAN 8 + IP 28..110, then BT at 116, then bolt+battery+% with gaps, Wi-Fi at 208.
 *   "100%" is 31 px in DejaVuSans8. Bolt space is reserved so the row does not shift. */
#define BT_ICON_TOP        (ICON_BOTTOM_Y - BT_ICON_H - 2)
#define BT_ICON_LEFT       116
#define BAT_BOLT_TOP       (ICON_BOTTOM_Y - BAT_BOLT_H - 1)
#define BAT_BOLT_LEFT      138
#define BAT_ICON_TOP       (ICON_BOTTOM_Y - BAT_ICON_H - 2)
#define BAT_ICON_LEFT      (BAT_BOLT_LEFT + BAT_BOLT_W + TEXT_ICON_SPACING)   /* 149 */
#define BAT_TEXT_LEFT      (BAT_ICON_LEFT + BAT_ICON_W + TEXT_ICON_SPACING)   /* 173 */
#define RSSI_ICON_TOP      (ICON_BOTTOM_Y - RSSI_ICON_H - 1)
#define RSSI_ICON_LEFT     (DSP_WIDTH - TFT_FRAMEWDT - RSSI_ICON_W)           /* 208 */

/* WIDGETS  */
const WidgetConfig bootstrConf    PROGMEM = { 0, 152, 0, WA_CENTER };
const WidgetConfig bitrateConf    PROGMEM = { TFT_FRAMEWDT, 175, 0, WA_LEFT };
const WidgetConfig voltxtConf     PROGMEM = { VOL_TEXT_LEFT, BAR_TEXT_TOP, 7, WA_LEFT };
const WidgetConfig  iptxtConf     PROGMEM = { IP_TEXT_LEFT, BAR_TEXT_TOP, 7, WA_LEFT };
const WidgetConfig ipiconConf     PROGMEM = { LAN_ICON_LEFT, LAN_ICON_TOP, 0, WA_LEFT };
const WidgetConfig voliconConf    PROGMEM = { VOL_ICON_LEFT, VOL_ICON_TOP, 0, WA_LEFT };
const WidgetConfig rssibarConf    PROGMEM = { RSSI_ICON_LEFT, RSSI_ICON_TOP, 0, WA_RIGHT };
const WidgetConfig bticonConf     PROGMEM = { BT_ICON_LEFT, BT_ICON_TOP, 0, WA_LEFT };   /* BT status (takes the old speaker/volume slot) */
const WidgetConfig battxtConf     PROGMEM = { BAT_TEXT_LEFT, BAR_TEXT_TOP, 7, WA_LEFT };
const WidgetConfig baticonConf    PROGMEM = { BAT_ICON_LEFT, BAT_ICON_TOP, 0, WA_LEFT };
const WidgetConfig batchgConf     PROGMEM = { BAT_BOLT_LEFT, BAT_BOLT_TOP, 0, WA_LEFT };
const WidgetConfig   rssiConf     PROGMEM = { TFT_FRAMEWDT, BAR_TEXT_TOP, 7, WA_RIGHT };
const WidgetConfig numConf        PROGMEM = { 0, 120+30, 0, WA_CENTER };
const WidgetConfig apNameConf     PROGMEM = { TFT_FRAMEWDT, 66, 2, WA_CENTER };
const WidgetConfig apName2Conf    PROGMEM = { TFT_FRAMEWDT, 90, 2, WA_CENTER };
const WidgetConfig apPassConf     PROGMEM = { TFT_FRAMEWDT, 130, 2, WA_CENTER };
const WidgetConfig apPass2Conf    PROGMEM = { TFT_FRAMEWDT, 154, 2, WA_CENTER };
const WidgetConfig vuConf         PROGMEM = { TFT_FRAMEWDT, 94, 1, WA_CENTER };

const WidgetConfig bootWdtConf    PROGMEM = { 0, 162, 1, WA_CENTER };
const ProgressConfig bootPrgConf  PROGMEM = { 90, 14, 4 };

/* BITRÁTA */
inline BitrateConfig getfullbitrateConf() {
  switch (config.store.vuLayout) {
    case 1: return {{DSP_WIDTH-TFT_FRAMEWDT-60, 40, 1, WA_LEFT}, 30 };
    case 2: return {{DSP_WIDTH-TFT_FRAMEWDT-60, 40, 1, WA_LEFT}, 30 };
    case 3: return {{DSP_WIDTH-TFT_FRAMEWDT-60, 40, 1, WA_LEFT}, 30 };
    default: return {{DSP_WIDTH-TFT_FRAMEWDT-60, 86, 1, WA_LEFT}, 30 };
  }
}

/* ÁLLOMÁS SORSZÁM (outline box, bal oldal – meta sor) */
// metaBG: top=0, height=38, box_h=23 → box_top=7
inline StationNumConfig getstationNumConf() {
  return {{ 4, 7, 0, WA_LEFT }, 30 };
}

/* LEJÁTSZÁS MÓD (filled box, jobb oldal – meta sor) */
inline PlayModeConfig getplayModeConf() {
  return {{ DSP_WIDTH - 4 - 30, 7, 0, WA_LEFT }, 30 };
}

/* BANDS  */
inline VUBandsConfig getbandsConf() {
  switch (config.store.vuLayout) {
    case 1:  return { 109, config.store.vuBarHeightStr, 6, config.store.vuBarGapStr,  config.store.vuBarCountStr,  config.store.vuFadeSpeedStr };
    case 2:  return { 109, config.store.vuBarHeightBbx, 6, config.store.vuBarGapBbx,  config.store.vuBarCountBbx,  config.store.vuFadeSpeedBbx };
    case 3:  return { 224, config.store.vuBarHeightStd, config.store.vuBarGapStd, 2, config.store.vuBarCountStd,  config.store.vuFadeSpeedStd };
    default: return { config.store.vuBarHeightDef, 20, 6, config.store.vuBarGapDef,  config.store.vuBarCountDef,  config.store.vuFadeSpeedDef };
  }
}

inline WidgetConfig getvuConf() {
  switch (config.store.vuLayout) {
    case 1: return { TFT_FRAMEWDT, 170, 1, WA_CENTER };
    case 2: return { TFT_FRAMEWDT, 170, 1, WA_CENTER };
    case 3: return { TFT_FRAMEWDT, 170, 1, WA_CENTER };
    default: return { TFT_FRAMEWDT, 170, 1, WA_LEFT };
  }
}

inline WidgetConfig getclockConf() {
  switch (config.store.vuLayout) {
    default: return { 10, APRIL_CLOCK_BASE, 0, WA_RIGHT };
  }
}

inline WidgetConfig getWeatherIconConf() {
  switch (config.store.vuLayout) {
    default: return { APRIL_LOGO_LEFT, APRIL_LOGO_TOP, 2, WA_LEFT };
  }
}

static constexpr ScrollConfig kDateBase = {
  { APRIL_DATE_RIGHT, 175, 7, WA_RIGHT }, 128, false, APRIL_DATE_MAX_W, 5000, 3, 35 };

static inline uint16_t dateTopByLayout(uint8_t ly) {
  (void)ly; return APRIL_CLOCK_BASE + 2;  /* 136: 2 px under the clock digits */
}
static inline uint16_t dateLeftByLayout(uint8_t ly) {
  (void)ly; return APRIL_DATE_RIGHT;
}

inline ScrollConfig getDateConf(uint8_t ly) {
  ScrollConfig c = kDateBase;
  c.widget.top  = dateTopByLayout(ly);
  c.widget.left = dateLeftByLayout(ly);
  return c;
}
inline ScrollConfig getDateConf() { return getDateConf(config.store.vuLayout); }

/* STRINGS  */
const char         numtxtFmt[]    PROGMEM = "%d";
const char           rssiFmt[]    PROGMEM = "WiFi %d";
const char          iptxtFmt[]    PROGMEM = "%s";
const char         voltxtFmt[]    PROGMEM = "%d%%";
const char         battxtFmt[]    PROGMEM = "%d%%";
const char        bitrateFmt[]    PROGMEM = "%d kBs";

/* MOVES  */
inline MoveConfig getclockMove() {
  switch (config.store.vuLayout) {
    default: return { 0, APRIL_CLOCK_BASE, -1 };
  }
}

inline MoveConfig getdateMove() {
  /* getclockMove() is {0, APRIL_CLOCK_BASE, -1}: width -1 means the clock does not
   * relocate when the VU meter appears. The delta below used cm.x=0 against the
   * clock's 10 px right-margin, which produced x=-6 (65530 as uint16_t). On play,
   * _layoutChange() then moveTo'd the date off its slot and smeared the row;
   * moveBack() on stop made it readable again. Keep the date put, same as the clock. */
  const auto cm = getclockMove();
  if (cm.width < 0) return { 0, 0, -1 };
  const ScrollConfig& dc = getDateConf();
  const auto cc = getclockConf();
  MoveConfig m;
  m.x = (uint16_t)((int16_t)dc.widget.left + (int16_t)cm.x - (int16_t)cc.left);
  m.y = (uint16_t)((int16_t)dc.widget.top  + (int16_t)cm.y - (int16_t)cc.top);
  m.width = dc.width;
  return m;
}

const MoveConfig   weatherMove    PROGMEM = { TFT_FRAMEWDT, 80, MAX_WIDTH };
const MoveConfig   weatherMoveVU  PROGMEM = { TFT_FRAMEWDT, 80, MAX_WIDTH };

#endif
