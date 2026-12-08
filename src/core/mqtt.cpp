#include "webgain.h"
#include "orient.h"
#include "../screensavers/screensaver.h"
#include "options.h"
#ifdef MQTT_ROOT_TOPIC

#include "config.h"
#include "mqtt.h"
#include "WiFi.h"
#include "player.h"
#include "display.h"
#include "bt_companion.h"
#if (BRIGHTNESS_PIN != 255)
#include "../plugins/backlight/backlight.h"
#endif
#include "../battery/battery.h"
#include <esp_log.h>
#include <strings.h>

AsyncMqttClient mqttClient;
TimerHandle_t mqttReconnectTimer;
TaskHandle_t mqttHADiscoveryTaskHandle = nullptr;
char topic[160], status[600];
char availabilityTopic[160];

namespace {
static bool s_haDiscoveryPublished = false;
static bool isTruthyPayload(const char* s) {
  if (!s) return false;
  while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
  if (*s == '\0') return false;
  if (strcmp(s, "1") == 0) return true;
  if (strcasecmp(s, "on") == 0) return true;
  if (strcasecmp(s, "true") == 0) return true;
  if (strcasecmp(s, "sleep") == 0) return true;
  if (strcasecmp(s, "deepsleep") == 0) return true;
  return false;
}

static void mqttEnterSleep() {
  // Go to deep sleep without issuing PR_STOP.
  // PR_STOP disables SmartStart (see Player::stopInfo -> config.setSmartStart(0)),
  // which breaks "auto start after waking back up".
  display.putRequest(NEWMODE, SLEEPING);
  delay(50);

  // Best-effort: publish final retained state before power-down.
  mqttPublishStatus();
  mqttPublishBattery();
  delay(50);
  Serial.flush();

  config.doSleepW();
}

static void mqttPublishAvailability(bool online) {
  if (!mqttClient.connected()) return;
  if (availabilityTopic[0] == '\0') return;
  mqttClient.publish(availabilityTopic, 0, true, online ? "online" : "offline");
}

static void mqttPublishOutputDevice(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
  static int s_last = -1;
  const int cur = (int)config.store.outputDevice;
  if (!force && cur == s_last) return;
  s_last = cur;
  const char* v = (cur == 1) ? "Bluetooth" : "Speaker";

  char t2[160];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "output_device");
  mqttClient.publish(t2, 0, true, v);
#else
  // Feature not compiled: always speaker.
  static bool s_done = false;
  if (!force && s_done) return;
  s_done = true;
  char t2[160];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "output_device");
  mqttClient.publish(t2, 0, true, "Speaker");
#endif
}

static void mqttPublishBtSinkName(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
  static char s_last[64] = {0};
  const char* cur = btcompanion_sinkName();
  if (!cur) cur = "";
  if (!force && strncmp(cur, s_last, sizeof(s_last)) == 0) return;
  strlcpy(s_last, cur, sizeof(s_last));

  char t2[160];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "bt_sink_name");
  mqttClient.publish(t2, 0, true, cur);
#else
  (void)force;
#endif
}

static void mqttPublishForceMono(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

  static int s_last = -1;
  const int cur = (int)config.store.forceMono;
  if (!force && cur == s_last) return;
  s_last = cur;

  char t2[160];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "force_mono");
  mqttClient.publish(t2, 0, true, (cur != 0) ? "ON" : "OFF");
}

static void mqttPublishNeoStatusBrightnessPct(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

  static int s_last = -1;
  const int cur = (int)config.store.neoStatusBrightnessPct;
  if (!force && cur == s_last) return;
  s_last = cur;

  char t2[160];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "neostatus_brightness_pct");
  char buf[8];
  snprintf(buf, sizeof(buf), "%d", cur);
  mqttClient.publish(t2, 0, true, buf);
}

static void mqttPublishNeoStatusFollowScreen(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

  static int s_last = -1;
  const int cur = (int)config.store.neoStatusFollowScreen;
  if (!force && cur == s_last) return;
  s_last = cur;

  char t2[160];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "neostatus_follow_screen");
  mqttClient.publish(t2, 0, true, (cur != 0) ? "ON" : "OFF");
}

static void mqttPublishAlsEnable(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

  static int s_last = -1;
  const int cur = (int)config.store.alsEnable;
  if (!force && cur == s_last) return;
  s_last = cur;

  char t2[160];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "als_enable");
  mqttClient.publish(t2, 0, true, (cur != 0) ? "ON" : "OFF");
}

static void mqttPublishAlsMinMaxPct(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

  static int s_lastMin = -1;
  static int s_lastMax = -1;
  const int curMin = (int)config.store.alsMinPct;
  const int curMax = (int)config.store.alsMaxPct;
  if (!force && curMin == s_lastMin && curMax == s_lastMax) return;
  s_lastMin = curMin;
  s_lastMax = curMax;

  char t2[160];
  char buf[8];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "als_min_pct");
  snprintf(buf, sizeof(buf), "%d", curMin);
  mqttClient.publish(t2, 0, true, buf);
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "als_max_pct");
  snprintf(buf, sizeof(buf), "%d", curMax);
  mqttClient.publish(t2, 0, true, buf);
}

static void mqttPublishAlsTuning(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

  static uint16_t s_lastUpdate = 0xFFFFu;
  static int s_lastAlpha = -1;
  static int s_lastGamma = -1;
  static uint16_t s_lastLuxMin = 0xFFFFu;
  static uint16_t s_lastLuxMax = 0xFFFFu;

  const uint16_t curUpdate = config.store.alsUpdateMs;
  const int curAlpha = (int)config.store.alsAlphaX100;
  const int curGamma = (int)config.store.alsGammaX100;
  const uint16_t curLuxMin = config.store.alsLuxMin_x10;
  const uint16_t curLuxMax = config.store.alsLuxMax_x10;

  if (!force &&
      curUpdate == s_lastUpdate &&
      curAlpha == s_lastAlpha &&
      curGamma == s_lastGamma &&
      curLuxMin == s_lastLuxMin &&
      curLuxMax == s_lastLuxMax) {
    return;
  }
  s_lastUpdate = curUpdate;
  s_lastAlpha = curAlpha;
  s_lastGamma = curGamma;
  s_lastLuxMin = curLuxMin;
  s_lastLuxMax = curLuxMax;

  char t2[160];
  char buf[16];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "als_update_ms");
  snprintf(buf, sizeof(buf), "%u", (unsigned)curUpdate);
  mqttClient.publish(t2, 0, true, buf);

  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "als_alpha_x100");
  snprintf(buf, sizeof(buf), "%d", curAlpha);
  mqttClient.publish(t2, 0, true, buf);

  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "als_gamma_x100");
  snprintf(buf, sizeof(buf), "%d", curGamma);
  mqttClient.publish(t2, 0, true, buf);

  // Expose lux bounds as integer lux to HA; internally we store lux*10.
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "als_lux_min");
  snprintf(buf, sizeof(buf), "%u", (unsigned)(curLuxMin / 10u));
  mqttClient.publish(t2, 0, true, buf);

  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "als_lux_max");
  snprintf(buf, sizeof(buf), "%u", (unsigned)(curLuxMax / 10u));
  mqttClient.publish(t2, 0, true, buf);
}

static void mqttPublishBrightnessCurrent(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

  static int s_last = -1;
  int cur = 0;
#if (BRIGHTNESS_PIN != 255)
  cur = (int)backlightPlugin.getCurrentBrightnessPct();
#else
  cur = (int)config.store.brightness;
#endif
  if (cur < 0) cur = 0;
  if (cur > 100) cur = 100;
  if (!force && cur == s_last) return;
  s_last = cur;

  char t2[160];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "brightness_current");
  char buf[8];
  snprintf(buf, sizeof(buf), "%d", cur);
  mqttClient.publish(t2, 0, true, buf);
}

static void mqttPublishBalance(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

  static int s_last = 9999;
  int cur = (int)config.store.balance;
  if (cur < -16) cur = -16;
  if (cur > 16)  cur = 16;
  if (!force && cur == s_last) return;
  s_last = cur;

  char t2[160];
  char buf[16];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "balance");
  snprintf(buf, sizeof(buf), "%d", cur);
  mqttClient.publish(t2, 0, true, buf);
}

static void mqttPublishWebgain(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;
  static int s_last = 9999;
  int cur = webgain_get();
  if (!force && cur == s_last) return;
  s_last = cur;
  char t2[160]; char buf[8];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "webgain");
  snprintf(buf, sizeof(buf), "%d", cur);
  mqttClient.publish(t2, 0, true, buf);
}

#if defined(ORIENT_ENABLE) && ORIENT_ENABLE
static const char* rotModeName(uint8_t m){ return m==0 ? "Off" : (m==1 ? "Auto 180" : "Auto All"); }
static void mqttPublishOrient(bool force = false) {
  if (!mqttClient.connected()) return;
  static int s_m = -1, s_l = -1, s_q = -1;
  const int m = orient_rotmode(), l = orient_lock() ? 1 : 0, q = orient_quarter();
  char t[160];
  if (force || m != s_m) { s_m = m; snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "rotmode"); mqttClient.publish(t, 0, true, rotModeName((uint8_t)m)); }
  if (force || l != s_l) { s_l = l; snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "rotlock"); mqttClient.publish(t, 0, true, l ? "ON" : "OFF"); }
  if (force || q != s_q) { s_q = q; char b[8]; snprintf(b, sizeof(b), "%d", q * 90);
    snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "rotation"); mqttClient.publish(t, 0, true, b); }
  // Diag JSON: at most every 2 s, and only when it changed (60 s heartbeat otherwise).
  static uint32_t s_diagAt = 0; static char s_lastDiag[256] = "";
  const uint32_t now = millis();
  if (!force && (uint32_t)(now - s_diagAt) < 2000u) return;
  char d[256]; orient_diag(d, sizeof(d));
  if (!force && strcmp(d, s_lastDiag) == 0 && (uint32_t)(now - s_diagAt) < 60000u) return;
  s_diagAt = now; strlcpy(s_lastDiag, d, sizeof(s_lastDiag));
  snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "orient"); mqttClient.publish(t, 0, false, d);
}
#else
static void mqttPublishOrient(bool force = false) { (void)force; }
#endif

// Screensaver: style/palette (select), idle + while-playing enable (switch) and timeouts (number).
static const char* const kSsStyleNames[SS__COUNT] = { "Clock", "Fluid", "Game of Life" };
static const char* const kGolStyleNames[SS_GOL_STYLE_COUNT] = { "White", "Rainbow", "Heatmap", "Neon trails", "Plasma", "Fire" };
static const char* ssStyleName(uint8_t v){ v = screensaver_styleClamp(v); return kSsStyleNames[v]; }
static const char* golStyleName(uint8_t v){ v = screensaver_golStyleClamp(v); return v < SS_GOL_STYLE_COUNT ? kGolStyleNames[v] : "Random"; }
static void mqttPublishScreensaver(bool force = false) {
  if (!mqttClient.connected()) return;
  static int s_sty = -1, s_gol = -1, s_en = -1, s_to = -1, s_pen = -1, s_pto = -1, s_npd = -1;
  const int sty = screensaver_styleClamp(config.store.screensaverStyle);
  const int gol = screensaver_golStyleClamp(config.store.screensaverGolStyle);
  const int en = config.store.screensaverEnabled ? 1 : 0, to = config.store.screensaverTimeout;
  const int pen = config.store.screensaverPlayingEnabled ? 1 : 0, pto = config.store.screensaverPlayingTimeout;
  const int npd = config.store.screensaverNpDuration;
  char t[160], b[8];
  if (force || sty != s_sty) { s_sty = sty; snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "screensaverstyle"); mqttClient.publish(t, 0, true, ssStyleName((uint8_t)sty)); }
  if (force || gol != s_gol) { s_gol = gol; snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "screensavergolstyle"); mqttClient.publish(t, 0, true, golStyleName((uint8_t)gol)); }
  if (force || en != s_en) { s_en = en; snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "screensaver"); mqttClient.publish(t, 0, true, en ? "ON" : "OFF"); }
  if (force || to != s_to) { s_to = to; snprintf(b, sizeof(b), "%d", to); snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "screensavertimeout"); mqttClient.publish(t, 0, true, b); }
  if (force || pen != s_pen) { s_pen = pen; snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "screensaverplaying"); mqttClient.publish(t, 0, true, pen ? "ON" : "OFF"); }
  if (force || pto != s_pto) { s_pto = pto; snprintf(b, sizeof(b), "%d", pto); snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "screensaverplayingtimeout"); mqttClient.publish(t, 0, true, b); }
  if (force || npd != s_npd) { s_npd = npd; snprintf(b, sizeof(b), "%d", npd); snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "screensavernpduration"); mqttClient.publish(t, 0, true, b); }
}
static int parseSsStyle(const char* s){
  for (int i = 0; i < SS__COUNT; i++) if (strcasecmp(s, kSsStyleNames[i]) == 0) return i;
  if (strcasecmp(s, "life") == 0 || strcasecmp(s, "gol") == 0) return SS_GOL;
  if (s[0] >= '0' && s[0] <= '9') return atoi(s);
  return -1;
}
static int parseGolStyle(const char* s){
  for (int i = 0; i < SS_GOL_STYLE_COUNT; i++) if (strcasecmp(s, kGolStyleNames[i]) == 0) return i;
  if (strcasecmp(s, "random") == 0 || strcasecmp(s, "neon") == 0) return strcasecmp(s, "neon") == 0 ? 3 : SS_GOL_STYLE_AUTO;
  if (s[0] >= '0' && s[0] <= '9') return atoi(s);
  return -1;
}
static bool parseOnOff(const char* s){ return strcasecmp(s, "on") == 0 || strcasecmp(s, "true") == 0 || atoi(s) != 0; }

static void mqttPublishTone(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

  static int s_lastTreble = 9999;
  static int s_lastMiddle = 9999;
  static int s_lastBass = 9999;

  int treble = (int)config.store.trebble;
  int middle = (int)config.store.middle;
  int bass   = (int)config.store.bass;
  if (treble < -16) treble = -16;
  if (treble > 16)  treble = 16;
  if (middle < -16) middle = -16;
  if (middle > 16)  middle = 16;
  if (bass < -16)   bass = -16;
  if (bass > 16)    bass = 16;

  if (!force && treble == s_lastTreble && middle == s_lastMiddle && bass == s_lastBass) return;
  s_lastTreble = treble;
  s_lastMiddle = middle;
  s_lastBass = bass;

  char t2[160];
  char buf[16];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "treble");
  snprintf(buf, sizeof(buf), "%d", treble);
  mqttClient.publish(t2, 0, true, buf);

  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "middle");
  snprintf(buf, sizeof(buf), "%d", middle);
  mqttClient.publish(t2, 0, true, buf);

  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "bass");
  snprintf(buf, sizeof(buf), "%d", bass);
  mqttClient.publish(t2, 0, true, buf);
}

static void mqttPublishBiampEnable(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

#if defined(BIAMP_ENABLE) && (BIAMP_ENABLE != 0)
  static int s_last = -1;
  const int cur = (int)config.store.biampEnable;
  if (!force && cur == s_last) return;
  s_last = cur;

  char t2[160];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "biamp_enable");
  mqttClient.publish(t2, 0, true, (cur != 0) ? "ON" : "OFF");
#else
  (void)force;
#endif
}

static void mqttPublishAlsLuxCurrent(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

#if (BRIGHTNESS_PIN != 255)
#if defined(BH1750_ENABLE) && (BH1750_ENABLE != 0)
  static uint32_t s_lastLux_x10 = 0xFFFFFFFFu;
  uint32_t lux_x10 = 0;
  if (backlightPlugin.isAlsReady()) {
    lux_x10 = (uint32_t)backlightPlugin.getAlsLux_x10();
  }
  if (!force && lux_x10 == s_lastLux_x10) return;
  s_lastLux_x10 = lux_x10;

  char t2[160];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "als_lux_current");
  char buf[16];
  // Publish integer lux (rounded down).
  snprintf(buf, sizeof(buf), "%lu", (unsigned long)(lux_x10 / 10u));
  mqttClient.publish(t2, 0, true, buf);
#elif defined(ALS_ANALOG_ENABLE) && (ALS_ANALOG_ENABLE != 0)
  // Analog ALS (April): publish the raw sensor mV (diagnostic only, no HA discovery) for tuning,
  // only on a >= 25 mV change so the smoothed value does not spam the broker.
  static int s_lastMv = -1000;
  const int mv = (int)backlightAlsSmoothMv();
  if (!force && abs(mv - s_lastMv) < 25) return;
  s_lastMv = mv;
  char t2[160];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "als_raw_mv");
  char buf[16];
  snprintf(buf, sizeof(buf), "%d", mv);
  mqttClient.publish(t2, 0, true, buf);
#else
  (void)force;
#endif
#else
  (void)force;
#endif
}

static void mqttPublishBiampMap(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

#if defined(BIAMP_ENABLE) && (BIAMP_ENABLE != 0)
  static int s_last = -1;
  const int cur = (int)config.store.biampLowOnLeft;
  if (!force && cur == s_last) return;
  s_last = cur;

  char t2[160];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "biamp_map");
  mqttClient.publish(t2, 0, true, (cur != 0) ? "Low->Left" : "Low->Right");
#else
  (void)force;
#endif
}

static void mqttPublishBiampCrossoverHz(bool force = false) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

#if defined(BIAMP_ENABLE) && (BIAMP_ENABLE != 0)
  static uint16_t s_last = 0xFFFFu;
  const uint16_t cur = config.store.biampCrossoverHz;
  if (!force && cur == s_last) return;
  s_last = cur;

  char t2[160];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "biamp_crossover_hz");
  char buf[12];
  snprintf(buf, sizeof(buf), "%u", (unsigned)cur);
  mqttClient.publish(t2, 0, true, buf);
#else
  (void)force;
#endif
}

static void mqttPublishHADiscovery() {
  if (!mqttClient.connected()) return;

#ifndef MQTT_HA_PREFIX
  #define MQTT_HA_PREFIX "homeassistant"
#endif

  // Home Assistant "device" metadata (can be injected at build-time).
#ifndef HA_DEVICE_MANUFACTURER
  #define HA_DEVICE_MANUFACTURER "yoRadio"
#endif
#ifndef HA_DEVICE_MODEL
  #define HA_DEVICE_MODEL "ESP32"
#endif
#ifndef HA_DEVICE_HW_VERSION
  #define HA_DEVICE_HW_VERSION ""
#endif

  // Node/device id used in discovery topics and unique_ids.
  char nodeId[48] = {0};
  const char* mdns = config.store.mdnsname;
  if (mdns && mdns[0] != '\0') {
    // Keep it short and topic-safe.
    strlcpy(nodeId, mdns, sizeof(nodeId));
  } else {
    const uint64_t mac = ESP.getEfuseMac();
    snprintf(nodeId, sizeof(nodeId), "yoradio_%08lx", (unsigned long)(mac & 0xFFFFFFFFULL));
  }

  // Display name. HA_DEVICE_NAME (set in a board header) is used as-is; otherwise
  // "yoRadio <nodeId>". unique_ids and identifiers always stay on nodeId (the EEPROM
  // mDNS name) so a display-name change does not duplicate HA entities.
#ifdef HA_DEVICE_NAME
  const char* deviceName = HA_DEVICE_NAME;
#else
  char defaultName[64];
  snprintf(defaultName, sizeof(defaultName), "yoRadio %s", nodeId);
  const char* deviceName = defaultName;
#endif

  // Keep buffers generous: HA discovery payloads are easy to truncate otherwise,
  // and truncated JSON configs are silently ignored by Home Assistant.
  char dev[512];
  if (HA_DEVICE_HW_VERSION[0] != '\0') {
    snprintf(dev, sizeof(dev),
             "{\"identifiers\":[\"%s\"],\"name\":\"%s\",\"manufacturer\":\"%s\",\"model\":\"%s\",\"hw_version\":\"%s\",\"sw_version\":\"%s\"}",
             nodeId, deviceName, HA_DEVICE_MANUFACTURER, HA_DEVICE_MODEL, HA_DEVICE_HW_VERSION, YOVERSION);
  } else {
    snprintf(dev, sizeof(dev),
             "{\"identifiers\":[\"%s\"],\"name\":\"%s\",\"manufacturer\":\"%s\",\"model\":\"%s\",\"sw_version\":\"%s\"}",
             nodeId, deviceName, HA_DEVICE_MANUFACTURER, HA_DEVICE_MODEL, YOVERSION);
  }

  auto pubCfg = [&](const char* component, const char* objectId, const char* json) {
    char t[200];
    snprintf(t, sizeof(t), "%s/%s/%s/%s/config", MQTT_HA_PREFIX, component, nodeId, objectId);
    // AsyncMqttClient can drop publishes if we enqueue too many at once.
    // Retry a few times to make HA discovery reliable (especially right after boot).
    for (int attempt = 0; attempt < 5; attempt++) {
      const uint16_t pid = mqttClient.publish(t, 0, true, json);
      if (pid != 0) break;
      delay(30);
    }
  };

  // --- Sensors (battery) ---
  {
    char cfg[900];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Battery\",\"unique_id\":\"%s_battery_percent\",\"state_topic\":\"%sbattery\","
             "\"value_template\":\"{{ value_json.percent }}\",\"unit_of_measurement\":\"%%\","
             "\"device_class\":\"battery\",\"state_class\":\"measurement\",\"icon\":\"mdi:battery\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("sensor", "battery_percent", cfg);
  }
  {
    char cfg[900];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Battery Voltage\",\"unique_id\":\"%s_battery_voltage\",\"state_topic\":\"%sbattery/voltage\","
             "\"unit_of_measurement\":\"V\","
             "\"value_template\":\"{{ '%%.2f'|format(value|float(0)) }}\",\"state_class\":\"measurement\",\"icon\":\"mdi:flash\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("sensor", "battery_voltage", cfg);
  }
  {
    char cfg[900];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Battery Rate\",\"unique_id\":\"%s_battery_rate\",\"state_topic\":\"%sbattery\","
             "\"value_template\":\"{{ value_json.rate }}\",\"unit_of_measurement\":\"%%/h\","
             "\"state_class\":\"measurement\",\"icon\":\"mdi:chart-line\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("sensor", "battery_rate", cfg);
  }
  {
    char cfg[900];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Battery State\",\"unique_id\":\"%s_battery_state\",\"state_topic\":\"%sbattery\","
             "\"value_template\":\"{{ value_json.state }}\",\"icon\":\"mdi:battery-heart\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("sensor", "battery_state", cfg);
  }
  {
    char cfg[900];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"USB Power\",\"unique_id\":\"%s_usb_present\",\"state_topic\":\"%sbattery\","
             "\"value_template\":\"{{ 'ON' if value_json.usb == 1 else 'OFF' }}\","
             "\"payload_on\":\"ON\",\"payload_off\":\"OFF\",\"device_class\":\"plug\",\"icon\":\"mdi:power-plug\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("binary_sensor", "usb_present", cfg);
  }

  // --- Sensors (status JSON + volume) ---
  {
    char cfg[560];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Playing\",\"unique_id\":\"%s_playing\",\"state_topic\":\"%sstatus\","
             "\"value_template\":\"{{ 'ON' if value_json.status == 1 else 'OFF' }}\","
             "\"payload_on\":\"ON\",\"payload_off\":\"OFF\",\"device_class\":\"running\",\"icon\":\"mdi:play-circle\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("binary_sensor", "playing", cfg);
  }

  // Track time/duration (seconds) as simple numeric topics (updated periodically).
  {
    char cfg[560];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Track Time\",\"unique_id\":\"%s_track_time\",\"state_topic\":\"%strack_time\","
             "\"value_template\":\"{{ value|int }}\",\"unit_of_measurement\":\"s\","
             "\"state_class\":\"measurement\",\"icon\":\"mdi:clock-outline\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("sensor", "track_time", cfg);
  }
  {
    char cfg[560];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Track Duration\",\"unique_id\":\"%s_track_duration\",\"state_topic\":\"%strack_duration\","
             "\"value_template\":\"{{ value|int }}\",\"unit_of_measurement\":\"s\","
             "\"state_class\":\"measurement\",\"icon\":\"mdi:timer-outline\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("sensor", "track_duration", cfg);
  }
  // NOTE: no separate brightness sensor – the number (slider) is the single "Brightness" entity.
  {
    char cfg[520];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Station\",\"unique_id\":\"%s_station_name\",\"state_topic\":\"%sstatus\","
             "\"value_template\":\"{{ value_json.name }}\",\"icon\":\"mdi:radio\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("sensor", "station_name", cfg);
  }
  {
    char cfg[520];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Title\",\"unique_id\":\"%s_station_title\",\"state_topic\":\"%sstatus\","
             "\"value_template\":\"{{ value_json.title }}\",\"icon\":\"mdi:music-note\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("sensor", "station_title", cfg);
  }
  // NOTE: no separate volume sensor – the number (slider) below is the single "Volume" entity.

  // Mode as a selector (combined state + control).
  // Prefer this over the legacy "Toggle Mode" button + mode sensor.
  {
    char opts[96] = {0};
    // Options must be a JSON array; keep this deterministic and small.
#ifdef USE_DLNA
#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
    strlcpy(opts, "[\"Web Streaming\",\"SD Card\",\"Podcast\",\"DLNA\",\"Bluetooth\"]", sizeof(opts));
#else
    strlcpy(opts, "[\"Web Streaming\",\"SD Card\",\"Podcast\",\"DLNA\"]", sizeof(opts));
#endif
#else
#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
    strlcpy(opts, "[\"Web Streaming\",\"SD Card\",\"Podcast\",\"Bluetooth\"]", sizeof(opts));
#else
    strlcpy(opts, "[\"Web Streaming\",\"SD Card\",\"Podcast\"]", sizeof(opts));
#endif
#endif

    char cfg[700];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Playback Mode\",\"unique_id\":\"%s_mode_select\","
             "\"state_topic\":\"%smode\","
             "\"command_topic\":\"%scmd/playback_mode\","
             "\"options\":%s,"
             "\"icon\":\"mdi:layers-triple\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, opts, availabilityTopic, dev);
    pubCfg("select", "mode", cfg);
  }

#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
  // Output device as a selector (combined state + control).
  {
    char cfg[700];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Audio Output\",\"unique_id\":\"%s_output_device_select\","
             "\"state_topic\":\"%soutput_device\","
             "\"command_topic\":\"%scmd/output_device\","
             "\"options\":[\"Speaker\",\"Bluetooth\"],"
             "\"icon\":\"mdi:speaker-bluetooth\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("select", "output_device", cfg);
  }

  // Bluetooth sink name as a text input (combined state + control).
  {
    char cfg[700];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Audio BT Name\",\"unique_id\":\"%s_bt_sink_name_text\","
             "\"state_topic\":\"%sbt_sink_name\","
             "\"command_topic\":\"%scmd/bt_sink_name\","
             "\"max\":63,"
             "\"icon\":\"mdi:bluetooth-audio\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("text", "bt_sink_name", cfg);
  }
#endif

  // Mono fold-down switch (stereo -> mono).
  {
    char cfg[720];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Audio Force Mono\",\"unique_id\":\"%s_force_mono_sw\","
             "\"state_topic\":\"%sforce_mono\","
             "\"command_topic\":\"%scmd/force_mono\","
             "\"payload_on\":\"ON\",\"payload_off\":\"OFF\","
             "\"icon\":\"mdi:circle-half-full\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("switch", "force_mono", cfg);
  }

#if defined(BIAMP_ENABLE) && (BIAMP_ENABLE != 0)
  // Bi-amp DSP enable switch (combined state + control).
  {
    char cfg[720];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Audio Bi-amp DSP\",\"unique_id\":\"%s_biamp_enable_sw\","
             "\"state_topic\":\"%sbiamp_enable\","
             "\"command_topic\":\"%scmd/biamp_enable\","
             "\"payload_on\":\"ON\",\"payload_off\":\"OFF\","
             "\"icon\":\"mdi:audio-equalizer\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("switch", "biamp_enable", cfg);
  }

  // Bi-amp channel mapping selector.
  {
    char cfg[760];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Audio Bi-amp Map\",\"unique_id\":\"%s_biamp_map_select\","
             "\"state_topic\":\"%sbiamp_map\","
             "\"command_topic\":\"%scmd/biamp_map\","
             "\"entity_category\":\"config\",\"enabled_by_default\":false,"
             "\"options\":[\"Low->Left\",\"Low->Right\"],"
             "\"icon\":\"mdi:swap-horizontal\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("select", "biamp_map", cfg);
  }

  // Crossover frequency (Hz).
  {
    char cfg[780];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Audio Bi-amp Crossover (Hz)\",\"unique_id\":\"%s_biamp_xover_hz\","
             "\"state_topic\":\"%sbiamp_crossover_hz\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/biamp_crossover_hz\","
             "\"entity_category\":\"config\",\"enabled_by_default\":false,"
             "\"min\":200,\"max\":12000,\"step\":50,\"mode\":\"box\","
             "\"icon\":\"mdi:sine-wave\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "biamp_crossover_hz", cfg);
  }
#endif

  // --- Buttons ---
  {
    char cfg[520];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"System Sleep\",\"unique_id\":\"%s_btn_sleep\",\"command_topic\":\"%scmd/sleep\","
             "\"payload_press\":\"ON\",\"icon\":\"mdi:sleep\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("button", "sleep", cfg);
  }
  const struct { const char* id; const char* name; const char* payload; const char* icon; } buttons[] = {
    // Use the same command names as the CommandHandler/web UI ("start"/"stop") for reliability.
    {"prev", "Playback Previous", "prev", "mdi:skip-previous"},
    {"next", "Playback Next", "next", "mdi:skip-next"},
    {"toggle", "Playback Play/Pause", "toggle", "mdi:play-pause"},
    {"stop", "Playback Stop", "stop", "mdi:stop"},
    {"start", "Playback Play", "start", "mdi:play"},
    {"reboot", "System Reboot", "reboot", "mdi:restart"},
    // Legacy: mode is now exposed as a select (combined state+command).
  };
  for (const auto& b : buttons) {
    char cfg[520];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"%s\",\"unique_id\":\"%s_btn_%s\",\"command_topic\":\"%scommand\","
             "\"payload_press\":\"%s\",\"icon\":\"%s\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             b.name, nodeId, b.id, MQTT_ROOT_TOPIC, b.payload, b.icon, availabilityTopic, dev);
    pubCfg("button", b.id, cfg);
  }

  // Volume as a slider (0-100). This is the only Volume entity we expose.
  {
    char cfg[650];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Audio Volume\",\"unique_id\":\"%s_volume_number\","
             "\"state_topic\":\"%svolume\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/volume\","
             "\"min\":0,\"max\":100,\"step\":1,\"mode\":\"slider\","
             "\"icon\":\"mdi:volume-high\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "volume", cfg);
  }

  // Brightness as a slider (0-100).
  {
    char cfg[650];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Screen Brightness\",\"unique_id\":\"%s_brightness_number\","
             "\"state_topic\":\"%sbrightness\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/brightness\","
             "\"min\":0,\"max\":100,\"step\":1,\"mode\":\"slider\","
             "\"icon\":\"mdi:brightness-6\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "brightness", cfg);
  }

  // Current (effective) screen brightness after ALS/dimming (read-only).
  {
    char cfg[740];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Screen Brightness (Current)\",\"unique_id\":\"%s_brightness_current\","
             "\"state_topic\":\"%sbrightness_current\",\"value_template\":\"{{ value|int }}\","
             "\"unit_of_measurement\":\"%%\","
             "\"entity_category\":\"diagnostic\","
             "\"icon\":\"mdi:brightness-auto\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("sensor", "brightness_current", cfg);
  }

  // Current ALS lux reading (read-only).
#if (BRIGHTNESS_PIN != 255)
#if defined(BH1750_ENABLE) && (BH1750_ENABLE != 0)
  {
    char cfg[780];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"ALS Lux (Current)\",\"unique_id\":\"%s_als_lux_current\","
             "\"state_topic\":\"%sals_lux_current\",\"value_template\":\"{{ value|int }}\","
             "\"unit_of_measurement\":\"lx\","
             "\"entity_category\":\"diagnostic\","
             "\"icon\":\"mdi:white-balance-sunny\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("sensor", "als_lux_current", cfg);
  }
#endif
#endif

  // NeoStatus LED brightness cap (0-100% of compiled brightness).
  {
    char cfg[720];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"LEDs Brightness\",\"unique_id\":\"%s_neostatus_brightness_pct\","
             "\"state_topic\":\"%sneostatus_brightness_pct\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/neostatus_brightness_pct\","
             "\"min\":0,\"max\":100,\"step\":1,\"mode\":\"slider\","
             "\"icon\":\"mdi:led-strip-variant\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "neostatus_brightness_pct", cfg);
  }
  // NeoStatus follow current backlight brightness (tracks ALS).
  {
    char cfg[760];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"LEDs Brightness Follow Screen\",\"unique_id\":\"%s_neostatus_follow_screen_sw\","
             "\"state_topic\":\"%sneostatus_follow_screen\","
             "\"command_topic\":\"%scmd/neostatus_follow_screen\","
             "\"payload_on\":\"ON\",\"payload_off\":\"OFF\","
             "\"icon\":\"mdi:brightness-auto\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("switch", "neostatus_follow_screen", cfg);
  }

  // ALS (auto brightness) toggle + tuning.
  {
    char cfg[760];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"ALS Auto Brightness\",\"unique_id\":\"%s_als_enable_sw\","
             "\"state_topic\":\"%sals_enable\","
             "\"command_topic\":\"%scmd/als_enable\","
             "\"payload_on\":\"ON\",\"payload_off\":\"OFF\","
             "\"icon\":\"mdi:brightness-auto\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("switch", "als_enable", cfg);
  }
  {
    char cfg[820];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"ALS Min Brightness\",\"unique_id\":\"%s_als_min_pct\","
             "\"state_topic\":\"%sals_min_pct\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/als_min_pct\","
             "\"entity_category\":\"config\",\"enabled_by_default\":false,"
             "\"min\":0,\"max\":100,\"step\":1,\"mode\":\"box\","
             "\"icon\":\"mdi:brightness-4\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "als_min_pct", cfg);
  }
  {
    char cfg[820];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"ALS Max Brightness\",\"unique_id\":\"%s_als_max_pct\","
             "\"state_topic\":\"%sals_max_pct\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/als_max_pct\","
             "\"entity_category\":\"config\",\"enabled_by_default\":false,"
             "\"min\":0,\"max\":100,\"step\":1,\"mode\":\"box\","
             "\"icon\":\"mdi:brightness-7\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "als_max_pct", cfg);
  }
  {
    char cfg[860];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"ALS Update (ms)\",\"unique_id\":\"%s_als_update_ms\","
             "\"state_topic\":\"%sals_update_ms\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/als_update_ms\","
             "\"entity_category\":\"config\",\"enabled_by_default\":false,"
             "\"min\":200,\"max\":10000,\"step\":100,\"mode\":\"box\","
             "\"icon\":\"mdi:timer-outline\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "als_update_ms", cfg);
  }
  {
    char cfg[860];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"ALS Smoothing (alpha x100)\",\"unique_id\":\"%s_als_alpha_x100\","
             "\"state_topic\":\"%sals_alpha_x100\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/als_alpha_x100\","
             "\"entity_category\":\"config\",\"enabled_by_default\":false,"
             "\"min\":0,\"max\":100,\"step\":1,\"mode\":\"box\","
             "\"icon\":\"mdi:chart-bell-curve\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "als_alpha_x100", cfg);
  }
  {
    char cfg[860];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"ALS Gamma (x100)\",\"unique_id\":\"%s_als_gamma_x100\","
             "\"state_topic\":\"%sals_gamma_x100\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/als_gamma_x100\","
             "\"entity_category\":\"config\",\"enabled_by_default\":false,"
             "\"min\":10,\"max\":250,\"step\":1,\"mode\":\"box\","
             "\"icon\":\"mdi:gamma\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "als_gamma_x100", cfg);
  }
  {
    char cfg[860];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"ALS Lux Min\",\"unique_id\":\"%s_als_lux_min\","
             "\"state_topic\":\"%sals_lux_min\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/als_lux_min\","
             "\"entity_category\":\"config\",\"enabled_by_default\":false,"
             "\"min\":0,\"max\":5000,\"step\":1,\"mode\":\"box\","
             "\"unit_of_measurement\":\"lx\","
             "\"icon\":\"mdi:white-balance-sunny\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "als_lux_min", cfg);
  }
  {
    char cfg[860];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"ALS Lux Max\",\"unique_id\":\"%s_als_lux_max\","
             "\"state_topic\":\"%sals_lux_max\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/als_lux_max\","
             "\"entity_category\":\"config\",\"enabled_by_default\":false,"
             "\"min\":1,\"max\":20000,\"step\":10,\"mode\":\"box\","
             "\"unit_of_measurement\":\"lx\","
             "\"icon\":\"mdi:weather-sunny-alert\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "als_lux_max", cfg);
  }

  // --- EQ / tone controls ---
  {
    char cfg[760];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Audio Balance\",\"unique_id\":\"%s_balance_number\","
             "\"state_topic\":\"%sbalance\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/balance\","
             "\"min\":-16,\"max\":16,\"step\":1,\"mode\":\"slider\","
             "\"icon\":\"mdi:scale-balance\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "balance", cfg);
  }
  {
    char cfg[760];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Web Stream Gain\",\"unique_id\":\"%s_webgain_number\","
             "\"state_topic\":\"%swebgain\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/webgain\","
             "\"min\":0,\"max\":12,\"step\":1,\"mode\":\"slider\",\"unit_of_measurement\":\"dB\","
             "\"icon\":\"mdi:volume-plus\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "webgain", cfg);
  }
#if defined(ORIENT_ENABLE) && ORIENT_ENABLE
  {
    char cfg[760];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Screen Auto-Rotate\",\"unique_id\":\"%s_rotmode_select\","
             "\"state_topic\":\"%srotmode\",\"command_topic\":\"%scmd/rotmode\","
             "\"options\":%s,\"icon\":\"mdi:screen-rotation\",\"entity_category\":\"config\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC,
             orient_maxMode() >= 2 ? "[\"Off\",\"Auto 180\",\"Auto All\"]" : "[\"Off\",\"Auto 180\"]",
             availabilityTopic, dev);
    pubCfg("select", "rotmode", cfg);
  }
  {
    char cfg[720];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Screen Rotation Lock\",\"unique_id\":\"%s_rotlock_sw\","
             "\"state_topic\":\"%srotlock\",\"command_topic\":\"%scmd/rotlock\","
             "\"payload_on\":\"ON\",\"payload_off\":\"OFF\",\"icon\":\"mdi:screen-rotation-lock\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("switch", "rotlock", cfg);
  }
  {
    char cfg[640];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Screen Rotation\",\"unique_id\":\"%s_rotation_sensor\","
             "\"state_topic\":\"%srotation\",\"unit_of_measurement\":\"\u00b0\",\"icon\":\"mdi:phone-rotate-landscape\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("sensor", "rotation", cfg);
  }
#endif
  {
    char cfg[760];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Screensaver Style\",\"unique_id\":\"%s_ssstyle_select\","
             "\"state_topic\":\"%sscreensaverstyle\",\"command_topic\":\"%scmd/screensaverstyle\","
             "\"options\":[\"Clock\",\"Fluid\",\"Game of Life\"],\"icon\":\"mdi:monitor-shimmer\",\"entity_category\":\"config\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("select", "screensaverstyle", cfg);
  }
  {
    char cfg[760];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Life Colour Style\",\"unique_id\":\"%s_ssgol_select\","
             "\"state_topic\":\"%sscreensavergolstyle\",\"command_topic\":\"%scmd/screensavergolstyle\","
             "\"options\":[\"White\",\"Rainbow\",\"Heatmap\",\"Neon trails\",\"Plasma\",\"Fire\",\"Random\"],"
             "\"icon\":\"mdi:palette\",\"entity_category\":\"config\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("select", "screensavergolstyle", cfg);
  }
  {
    char cfg[720];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Screensaver (Idle)\",\"unique_id\":\"%s_ss_sw\","
             "\"state_topic\":\"%sscreensaver\",\"command_topic\":\"%scmd/screensaver\","
             "\"payload_on\":\"ON\",\"payload_off\":\"OFF\",\"icon\":\"mdi:monitor-star\",\"entity_category\":\"config\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("switch", "screensaver", cfg);
  }
  {
    char cfg[760];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Screensaver Idle Timeout\",\"unique_id\":\"%s_ssto_number\","
             "\"state_topic\":\"%sscreensavertimeout\",\"command_topic\":\"%scmd/screensavertimeout\","
             "\"min\":5,\"max\":3600,\"step\":5,\"mode\":\"box\",\"unit_of_measurement\":\"s\",\"icon\":\"mdi:timer-outline\",\"entity_category\":\"config\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "screensavertimeout", cfg);
  }
  {
    char cfg[720];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Screensaver While Playing\",\"unique_id\":\"%s_ssplay_sw\","
             "\"state_topic\":\"%sscreensaverplaying\",\"command_topic\":\"%scmd/screensaverplaying\","
             "\"payload_on\":\"ON\",\"payload_off\":\"OFF\",\"icon\":\"mdi:monitor-star\",\"entity_category\":\"config\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("switch", "screensaverplaying", cfg);
  }
  {
    char cfg[760];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Screensaver Playing Timeout\",\"unique_id\":\"%s_sspto_number\","
             "\"state_topic\":\"%sscreensaverplayingtimeout\",\"command_topic\":\"%scmd/screensaverplayingtimeout\","
             "\"min\":1,\"max\":1080,\"step\":1,\"mode\":\"box\",\"unit_of_measurement\":\"min\",\"icon\":\"mdi:timer-outline\",\"entity_category\":\"config\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "screensaverplayingtimeout", cfg);
  }
  {
    char cfg[760];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Screensaver Now Playing Duration\",\"unique_id\":\"%s_ssnpdur_number\","
             "\"state_topic\":\"%sscreensavernpduration\",\"command_topic\":\"%scmd/screensavernpduration\","
             "\"min\":2,\"max\":30,\"step\":1,\"mode\":\"box\",\"unit_of_measurement\":\"s\",\"icon\":\"mdi:music-note-outline\",\"entity_category\":\"config\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "screensavernpduration", cfg);
  }
  {
    char cfg[760];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Audio EQ Treble\",\"unique_id\":\"%s_treble_number\","
             "\"state_topic\":\"%streble\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/treble\","
             "\"min\":-16,\"max\":16,\"step\":1,\"mode\":\"slider\","
             "\"icon\":\"mdi:waveform\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "treble", cfg);
  }
  {
    char cfg[760];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Audio EQ Middle\",\"unique_id\":\"%s_middle_number\","
             "\"state_topic\":\"%smiddle\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/middle\","
             "\"min\":-16,\"max\":16,\"step\":1,\"mode\":\"slider\","
             "\"icon\":\"mdi:waveform\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "middle", cfg);
  }
  {
    char cfg[760];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Audio EQ Bass\",\"unique_id\":\"%s_bass_number\","
             "\"state_topic\":\"%sbass\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/bass\","
             "\"min\":-16,\"max\":16,\"step\":1,\"mode\":\"slider\","
             "\"icon\":\"mdi:waveform\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "bass", cfg);
  }

  // Station number as a numeric input (1..N).
  // Keep max generous so we don't need to republish discovery when playlists change.
  {
    char cfg[650];
    snprintf(cfg, sizeof(cfg),
             "{\"name\":\"Station #\",\"unique_id\":\"%s_station_number\","
             "\"state_topic\":\"%sstation_number\",\"value_template\":\"{{ value|int }}\","
             "\"command_topic\":\"%scmd/station_number\","
             "\"min\":1,\"max\":9999,\"step\":1,\"mode\":\"box\","
             "\"icon\":\"mdi:numeric\","
             "\"availability_topic\":\"%s\",\"payload_available\":\"online\",\"payload_not_available\":\"offline\","
             "\"device\":%s}",
             nodeId, MQTT_ROOT_TOPIC, MQTT_ROOT_TOPIC, availabilityTopic, dev);
    pubCfg("number", "station_number", cfg);
  }

  // --- Cleanup old entities (publish empty retained config to remove) ---
  {
    // Old toggle-mode button (replaced by select)
    pubCfg("button", "toggle_mode", "");
    // Old mode sensor (replaced by select)
    pubCfg("sensor", "mode", "");
    // Old volume sensor + intermediate volume_level sensor
    pubCfg("sensor", "volume", "");
    pubCfg("sensor", "volume_level", "");
    // Old display binary sensor
    pubCfg("binary_sensor", "display_on", "");
    // Old brightness sensor (replaced by number slider)
    pubCfg("sensor", "brightness", "");
    // Old volume buttons (if they were ever published)
    pubCfg("button", "vol_down", "");
    pubCfg("button", "vol_up", "");
    // Old play button id
    pubCfg("button", "play", "");
    // Old number object id
    pubCfg("number", "volume_slider", "");
  }

  s_haDiscoveryPublished = true;
}

static void mqttHADiscoveryTask(void*) {
  // Let the UI settle before blasting discovery messages.
  vTaskDelay(pdMS_TO_TICKS(2500));
  if (!s_haDiscoveryPublished && mqttClient.connected()) {
    mqttPublishHADiscovery();
  }
  mqttHADiscoveryTaskHandle = nullptr;
  vTaskDelete(nullptr);
}
} // namespace

static void mqttPublishTrackTime(bool force = false);
static void mqttPublishStationNumber(bool force = false);

void connectToMqtt() {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    return;
  #endif
  //config.waitConnection();
  mqttClient.connect();
}

void mqttInit() {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    return;
  #endif

  #if defined(MQTT_QUIET_LOGS) && MQTT_QUIET_LOGS
    // The AsyncMqttClient library uses the Arduino log macros with __FILE__ as tag on ESP32,
    // which results in very chatty lines like: [I][AsyncMqttClient.cpp:740] publish(): PUBLISH
    // Quiet them down to reduce Serial spam and avoid affecting timing-sensitive audio.
    esp_log_level_set("AsyncMqttClient.cpp", ESP_LOG_WARN);
    esp_log_level_set("AsyncMqttClient.c", ESP_LOG_WARN);
    esp_log_level_set("AsyncMqttClient", ESP_LOG_WARN);
  #endif

  mqttReconnectTimer = xTimerCreate("mqttTimer", pdMS_TO_TICKS(2000), pdFALSE, (void*)0, reinterpret_cast<TimerCallbackFunction_t>(connectToMqtt));
  mqttClient.onConnect(onMqttConnect);
  mqttClient.onDisconnect(onMqttDisconnect);
  mqttClient.onMessage(onMqttMessage);
  if(strlen(MQTT_USER)>0) mqttClient.setCredentials(MQTT_USER, MQTT_PASS);
  mqttClient.setServer(MQTT_HOST, MQTT_PORT);
#if defined(BOARD_MQTT_CLIENT_ID)
  mqttClient.setClientId(BOARD_MQTT_CLIENT_ID);
#endif
  snprintf(availabilityTopic, sizeof(availabilityTopic), "%s%s", MQTT_ROOT_TOPIC, "availability");
  mqttClient.setWill(availabilityTopic, 0, true, "offline");
  connectToMqtt();
}

void zeroBuffer(){ memset(topic, 0, sizeof(topic)); memset(status, 0, sizeof(status)); }

void onMqttConnect(bool sessionPresent) {
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "command");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/sleep");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/volume");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/brightness");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/balance");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/webgain");
  mqttClient.subscribe(topic, 2);
  {
    static const char* const ssCmds[] = { "cmd/screensaverstyle", "cmd/screensavergolstyle", "cmd/screensaver",
                                          "cmd/screensavertimeout", "cmd/screensaverplaying", "cmd/screensaverplayingtimeout",
                                          "cmd/screensavernpduration" };
    for (const char* c : ssCmds) {
      zeroBuffer();
      snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, c);
      mqttClient.subscribe(topic, 2);
    }
  }
#if defined(ORIENT_ENABLE) && ORIENT_ENABLE
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/rotmode");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/rotlock");
  mqttClient.subscribe(topic, 2);
#endif
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/treble");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/middle");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/bass");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/playback_mode");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/station_number");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/force_mono");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/neostatus_brightness_pct");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/neostatus_follow_screen");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/als_enable");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/als_min_pct");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/als_max_pct");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/als_update_ms");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/als_alpha_x100");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/als_gamma_x100");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/als_lux_min");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/als_lux_max");
  mqttClient.subscribe(topic, 2);
#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/output_device");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/bt_sink_name");
  mqttClient.subscribe(topic, 2);
#endif

#if defined(BIAMP_ENABLE) && (BIAMP_ENABLE != 0)
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/biamp_enable");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/biamp_map");
  mqttClient.subscribe(topic, 2);
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "cmd/biamp_crossover_hz");
  mqttClient.subscribe(topic, 2);
#endif

  mqttPublishAvailability(true);
  if (!s_haDiscoveryPublished && mqttHADiscoveryTaskHandle == nullptr) {
    xTaskCreatePinnedToCore(mqttHADiscoveryTask, "haDisc", 4096, nullptr, 1, &mqttHADiscoveryTaskHandle, 0);
  }
  mqttPublishStatus();
  mqttPublishVolume();
  mqttPublishPlaylist();
  mqttPublishBattery();
  mqttPublishBrightnessCurrent(true);
  mqttPublishAlsLuxCurrent(true);
  mqttPublishBalance(true);
  mqttPublishWebgain(true);
  mqttPublishOrient(true);
  mqttPublishScreensaver(true);
  mqttPublishTone(true);
  mqttPublishOutputDevice(true);
  mqttPublishBtSinkName(true);
  mqttPublishForceMono(true);
  mqttPublishBiampEnable(true);
  mqttPublishBiampMap(true);
  mqttPublishBiampCrossoverHz(true);
  // Ensure HA gets an initial value immediately on connect.
  mqttPublishTrackTime(true);
  mqttPublishStationNumber(true);
}

void mqttPublishStatus() {
  if(mqttClient.connected()){
    zeroBuffer();
    snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "status");
    char name[BUFLEN/2];
    char title[BUFLEN/2];
    config.escapeQuotes(config.station.name, name, sizeof(name)-10);
    config.escapeQuotes(config.station.title, title, sizeof(title)-10);
    const char* mode = "Web Streaming";
#ifdef USE_SD
    if (config.getMode() == PM_SDCARD) mode = "SD Card";
#endif
    if (config.getMode() == PM_PODCAST) mode = "Podcast";
    else if (config.getMode() == PM_BLUETOOTH) mode = "Bluetooth";
#ifdef USE_DLNA
    if (config.getMode() == PM_WEB && config.store.playlistSource == PL_SRC_DLNA) mode = "DLNA";
#endif
    int brightness = (int)config.store.brightness;
    if (brightness < 0) brightness = 0;
    if (brightness > 100) brightness = 100;
    // Track time fields: meaningful for SD tracks (and web files if ever used).
    const uint32_t tpos = player.getAudioCurrentTime();
    const uint32_t tend = player.getAudioFileDuration();

    snprintf(status, sizeof(status),
             "{\"status\":%d,\"station\":%d,\"name\":\"%s\",\"title\":\"%s\",\"on\":%d,\"mode\":\"%s\",\"brightness\":%d,"
             "\"track_time\":%lu,\"track_duration\":%lu}",
             player.status()==PLAYING ? 1 : 0,
             config.lastStation(),
             name,
             title,
             config.store.dspon ? 1 : 0,
             mode,
             brightness,
             (unsigned long)tpos,
             (unsigned long)tend);
    mqttClient.publish(topic, 0, true, status);

    // Simple retained topics for HA sliders (avoid JSON templates).
    {
      char t2[160];
      snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "brightness");
      char bbuf[8];
      snprintf(bbuf, sizeof(bbuf), "%d", brightness);
      mqttClient.publish(t2, 0, true, bbuf);
    }
    {
      char t2[160];
      snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "mode");
      mqttClient.publish(t2, 0, true, mode);
    }
    mqttPublishStationNumber(false);
    mqttPublishOutputDevice(false);
    mqttPublishBtSinkName(false);
    mqttPublishNeoStatusBrightnessPct(false);
    mqttPublishNeoStatusFollowScreen(false);
    mqttPublishAlsEnable(false);
    mqttPublishAlsMinMaxPct(false);
    mqttPublishAlsTuning(false);
    mqttPublishBiampEnable(false);
    mqttPublishBiampMap(false);
    mqttPublishBiampCrossoverHz(false);
  }
}

static void mqttPublishTrackTime(bool force) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

  static uint32_t s_lastMs = 0;
  static uint32_t s_lastT = 0;
  static uint32_t s_lastD = 0;

  const uint32_t now = millis();
  if (!force && s_lastMs != 0 && (uint32_t)(now - s_lastMs) < 1000) return;
  s_lastMs = now;

  const uint32_t t = player.getAudioCurrentTime();
  const uint32_t d = player.getAudioFileDuration();
  if (!force && t == s_lastT && d == s_lastD) return;
  s_lastT = t;
  s_lastD = d;

  char t2[160];
  char buf[16];

  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "track_time");
  snprintf(buf, sizeof(buf), "%lu", (unsigned long)t);
  mqttClient.publish(t2, 0, true, buf);

  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "track_duration");
  snprintf(buf, sizeof(buf), "%lu", (unsigned long)d);
  mqttClient.publish(t2, 0, true, buf);
}

static void mqttPublishStationNumber(bool force) {
  #if defined(MQTT_DISABLE) && MQTT_DISABLE
    (void)force;
    return;
  #endif
  if (!mqttClient.connected()) return;

  static int s_last = -1;
  const int cur = (int)config.lastStation();
  if (!force && cur == s_last) return;
  s_last = cur;

  char t2[160];
  char buf[16];
  snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "station_number");
  snprintf(buf, sizeof(buf), "%d", cur);
  mqttClient.publish(t2, 0, true, buf);
}

void mqttLoop() {
  mqttPublishTrackTime(false);
  mqttPublishStationNumber(false);
  mqttPublishOutputDevice(false);
  mqttPublishBtSinkName(false);
  mqttPublishForceMono(false);
  mqttPublishBrightnessCurrent(false);
  mqttPublishAlsLuxCurrent(false);
  mqttPublishBalance(false);
  mqttPublishWebgain(false);
  mqttPublishOrient(false);
  mqttPublishScreensaver(false);
  mqttPublishTone(false);
  mqttPublishNeoStatusBrightnessPct(false);
  mqttPublishNeoStatusFollowScreen(false);
  mqttPublishAlsEnable(false);
  mqttPublishAlsMinMaxPct(false);
  mqttPublishAlsTuning(false);
}

void mqttPublishPlaylist() {
  if(mqttClient.connected()){
    zeroBuffer();
    snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "playlist");
    snprintf(status, sizeof(status), "http://%s%s", config.ipToStr(WiFi.localIP()), REAL_PLAYL);
    mqttClient.publish(topic, 0, true, status);
  }
}

void mqttPublishVolume(){
  if(mqttClient.connected()){
    zeroBuffer();
    char vol[5];
    memset(vol, 0, 5);
    snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "volume");
    int v = config.store.volume;
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    snprintf(vol, sizeof(vol), "%d", v);
    mqttClient.publish(topic, 0, true, vol);
  }
}

void mqttPublishBattery() {
  if (!mqttClient.connected()) return;

  // Publish a single retained JSON payload so automations have one place to read from.
  // Keep it short to fit into the existing buffers.
  zeroBuffer();
  snprintf(topic, sizeof(topic), "%s%s", MQTT_ROOT_TOPIC, "battery");

  const bool ready = battery_is_ready();
  const bool usb = battery_usb_present();
  const float pct = ready ? battery_get_percent() : 0.0f;
  const float v = ready ? battery_get_voltage() : 0.0f;
  const float rate = ready ? battery_get_charge_rate() : 0.0f;

  const char* state = "Unknown";
  if (!ready) state = "Unavailable";
  else if (usb && rate > 0.5f) state = "Charging";
  else if (usb && pct >= 99.0f) state = "Full";
  else if (usb) state = "USB powered";
  else if (rate < -0.5f) state = "Discharging";
  else state = "Battery";

  // Example:
  // {"usb":1,"state":"charging","percent":87.2,"voltage":4.041,"rate":12.3}
  snprintf(status, sizeof(status),
           "{\"usb\":%d,\"state\":\"%s\",\"percent\":%.1f,\"voltage\":%.3f,\"rate\":%.1f}",
           usb ? 1 : 0, state, pct, v, rate);
  mqttClient.publish(topic, 0, true, status);

  // Dedicated voltage topic for HA (no JSON/template required).
  {
    char t2[160];
    snprintf(t2, sizeof(t2), "%s%s", MQTT_ROOT_TOPIC, "battery/voltage");
    char vbuf[16];
    snprintf(vbuf, sizeof(vbuf), "%.2f", v);
    mqttClient.publish(t2, 0, true, vbuf);
  }
}

void onMqttDisconnect(AsyncMqttClientDisconnectReason reason) {
  if (WiFi.isConnected()) {
    xTimerStart(mqttReconnectTimer, 0);
  }
}

void onMqttMessage(char* topic, char* payload, AsyncMqttClientMessageProperties properties, size_t len, size_t index, size_t total) {
  { char pl[97]; size_t n = len < 96 ? len : 96; memcpy(pl, payload, n); pl[n] = 0;
    Serial.printf("[MQTT] rx topic=%s retain=%d len=%u payload='%s'\n", topic, (int)properties.retain, (unsigned)len, pl); }
  if (len == 0) return;

  // Dedicated command topic: <root>cmd/station_number (HA number)
  {
    char stTopic[160];
    snprintf(stTopic, sizeof(stTopic), "%s%s", MQTT_ROOT_TOPIC, "cmd/station_number");
    if (strcmp(topic, stTopic) == 0) {
      const size_t n = (len < 15) ? len : 15;
      char buf[16];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      // Trim whitespace
      char* s = buf;
      while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
      int sb = atoi(s);
      uint16_t cs = config.playlistLength();
      if (cs == 0) return;
      if (sb < 1) sb = 1;
      if ((uint16_t)sb > cs) sb = (int)cs;

      // Persist immediately so HA reflects the selection right away.
      config.lastStation((uint16_t)sb);
      mqttPublishStationNumber(true);
      mqttPublishStatus();

      player.sendCommand({PR_PLAY, (uint16_t)sb});
      return;
    }
  }

  // Dedicated command topic: <root>cmd/force_mono (HA switch)
  {
    char monoTopic[160];
    snprintf(monoTopic, sizeof(monoTopic), "%s%s", MQTT_ROOT_TOPIC, "cmd/force_mono");
    if (strcmp(topic, monoTopic) == 0) {
      const size_t n = (len < 15) ? len : 15;
      char buf[16];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      // Trim whitespace
      char* s = buf;
      while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;

      const bool wantOn =
        (strcasecmp(s, "on") == 0) ||
        (strcasecmp(s, "true") == 0) ||
        (strcasecmp(s, "enable") == 0) ||
        (strcmp(s, "1") == 0);
      const bool wantOff =
        (strcasecmp(s, "off") == 0) ||
        (strcasecmp(s, "false") == 0) ||
        (strcasecmp(s, "disable") == 0) ||
        (strcmp(s, "0") == 0);
      if (!wantOn && !wantOff) return;

      const uint8_t want = wantOn ? 1u : 0u;
      if (config.store.forceMono == want) {
        mqttPublishForceMono(true);
        return;
      }
      config.saveValue(&config.store.forceMono, want);
      mqttPublishForceMono(true);
      mqttPublishStatus();
      return;
    }
  }

  // Dedicated command topic: <root>cmd/neostatus_brightness_pct (HA number)
  {
    char t[160];
    snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "cmd/neostatus_brightness_pct");
    if (strcmp(topic, t) == 0) {
      const size_t n = (len < 15) ? len : 15;
      char buf[16];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      // Trim whitespace
      char* s = buf;
      while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
      int v = atoi(s);
      if (v < 0) v = 0;
      if (v > 100) v = 100;
      const uint8_t want = (uint8_t)v;
      if (config.store.neoStatusBrightnessPct == want) {
        mqttPublishNeoStatusBrightnessPct(true);
        return;
      }
      config.saveValue(&config.store.neoStatusBrightnessPct, want);
      mqttPublishNeoStatusBrightnessPct(true);
      mqttPublishStatus();
      return;
    }
  }

  // Dedicated command topic: <root>cmd/neostatus_follow_screen (HA switch)
  {
    char t[160];
    snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "cmd/neostatus_follow_screen");
    if (strcmp(topic, t) == 0) {
      const size_t n = (len < 15) ? len : 15;
      char buf[16];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      // Trim whitespace
      char* s = buf;
      while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
      const bool wantOn =
        (strcasecmp(s, "on") == 0) ||
        (strcasecmp(s, "true") == 0) ||
        (strcasecmp(s, "enable") == 0) ||
        (strcmp(s, "1") == 0);
      const bool wantOff =
        (strcasecmp(s, "off") == 0) ||
        (strcasecmp(s, "false") == 0) ||
        (strcasecmp(s, "disable") == 0) ||
        (strcmp(s, "0") == 0);
      if (!wantOn && !wantOff) return;
      const uint8_t want = wantOn ? 1u : 0u;
      if (config.store.neoStatusFollowScreen == want) {
        mqttPublishNeoStatusFollowScreen(true);
        return;
      }
      config.saveValue(&config.store.neoStatusFollowScreen, want);
      mqttPublishNeoStatusFollowScreen(true);
      mqttPublishStatus();
      return;
    }
  }

  // Dedicated command topic: <root>cmd/als_enable (HA switch)
  {
    char t[160];
    snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "cmd/als_enable");
    if (strcmp(topic, t) == 0) {
      const size_t n = (len < 15) ? len : 15;
      char buf[16];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      // Trim whitespace
      char* s = buf;
      while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
      const bool wantOn =
        (strcasecmp(s, "on") == 0) ||
        (strcasecmp(s, "true") == 0) ||
        (strcasecmp(s, "enable") == 0) ||
        (strcmp(s, "1") == 0);
      const bool wantOff =
        (strcasecmp(s, "off") == 0) ||
        (strcasecmp(s, "false") == 0) ||
        (strcasecmp(s, "disable") == 0) ||
        (strcmp(s, "0") == 0);
      if (!wantOn && !wantOff) return;
      const uint8_t want = wantOn ? 1u : 0u;
      if (config.store.alsEnable == want) {
        mqttPublishAlsEnable(true);
        return;
      }
      config.saveValue(&config.store.alsEnable, want);
      mqttPublishAlsEnable(true);
      mqttPublishStatus();
      return;
    }
  }

  // Dedicated command topics: ALS tuning numbers.
  auto handleAlsNumber = [&](const char* suffix, int minV, int maxV, int* outValue) -> bool {
    char t[160];
    snprintf(t, sizeof(t), "%s%s%s", MQTT_ROOT_TOPIC, "cmd/", suffix);
    if (strcmp(topic, t) != 0) return false;
    const size_t n = (len < 15) ? len : 15;
    char buf[16];
    strncpy(buf, payload, n);
    buf[n] = '\0';
    char* s = buf;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    int v = atoi(s);
    if (v < minV) v = minV;
    if (v > maxV) v = maxV;
    if (outValue) *outValue = v;
    return true;
  };

  {
    int v = 0;
    if (handleAlsNumber("als_min_pct", 0, 100, &v)) {
      uint8_t want = (uint8_t)v;
      if (want > config.store.alsMaxPct) want = config.store.alsMaxPct;
      if (config.store.alsMinPct == want) { mqttPublishAlsMinMaxPct(true); return; }
      config.saveValue(&config.store.alsMinPct, want);
      mqttPublishAlsMinMaxPct(true);
      mqttPublishStatus();
      return;
    }
  }
  {
    int v = 0;
    if (handleAlsNumber("als_max_pct", 0, 100, &v)) {
      uint8_t want = (uint8_t)v;
      if (want < config.store.alsMinPct) want = config.store.alsMinPct;
      if (config.store.alsMaxPct == want) { mqttPublishAlsMinMaxPct(true); return; }
      config.saveValue(&config.store.alsMaxPct, want);
      mqttPublishAlsMinMaxPct(true);
      mqttPublishStatus();
      return;
    }
  }
  {
    int v = 0;
    if (handleAlsNumber("als_update_ms", 200, 10000, &v)) {
      const uint16_t want = (uint16_t)v;
      if (config.store.alsUpdateMs == want) { mqttPublishAlsTuning(true); return; }
      config.saveValue(&config.store.alsUpdateMs, want);
      mqttPublishAlsTuning(true);
      mqttPublishStatus();
      return;
    }
  }
  {
    int v = 0;
    if (handleAlsNumber("als_alpha_x100", 0, 100, &v)) {
      const uint8_t want = (uint8_t)v;
      if (config.store.alsAlphaX100 == want) { mqttPublishAlsTuning(true); return; }
      config.saveValue(&config.store.alsAlphaX100, want);
      mqttPublishAlsTuning(true);
      mqttPublishStatus();
      return;
    }
  }
  {
    int v = 0;
    if (handleAlsNumber("als_gamma_x100", 10, 250, &v)) {
      const uint8_t want = (uint8_t)v;
      if (config.store.alsGammaX100 == want) { mqttPublishAlsTuning(true); return; }
      config.saveValue(&config.store.alsGammaX100, want);
      mqttPublishAlsTuning(true);
      mqttPublishStatus();
      return;
    }
  }
  {
    int v = 0;
    if (handleAlsNumber("als_lux_min", 0, 20000, &v)) {
      uint16_t want = (uint16_t)min(6553, v) * 10u; // 0..65530
      if (want > config.store.alsLuxMax_x10) want = config.store.alsLuxMax_x10;
      if (config.store.alsLuxMin_x10 == want) { mqttPublishAlsTuning(true); return; }
      config.saveValue(&config.store.alsLuxMin_x10, want);
      mqttPublishAlsTuning(true);
      mqttPublishStatus();
      return;
    }
  }
  {
    int v = 0;
    if (handleAlsNumber("als_lux_max", 0, 20000, &v)) {
      uint16_t want = (uint16_t)min(6553, v) * 10u; // 0..65530
      if (want < config.store.alsLuxMin_x10) want = config.store.alsLuxMin_x10;
      if (config.store.alsLuxMax_x10 == want) { mqttPublishAlsTuning(true); return; }
      config.saveValue(&config.store.alsLuxMax_x10, want);
      mqttPublishAlsTuning(true);
      mqttPublishStatus();
      return;
    }
  }

#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
  // Dedicated command topic: <root>cmd/bt_sink_name (HA text)
  {
    char snTopic[160];
    snprintf(snTopic, sizeof(snTopic), "%s%s", MQTT_ROOT_TOPIC, "cmd/bt_sink_name");
    if (strcmp(topic, snTopic) == 0) {
      const size_t n = (len < 120) ? len : 120;
      char buf[121];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      // Trim leading whitespace
      char* s = buf;
      while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
      if (*s == '\0') return;

      btcompanion_setSinkName(s);
      mqttPublishBtSinkName(true);

      // If BT output is enabled but not in AUDIO yet, re-issue CONNECT to apply immediately.
      if (btcompanion_enabled() && btcompanion_linkState() != BtCompanionLinkState::AUDIO) {
        btcompanion_requestConnect();
      }
      return;
    }
  }
#endif

  // Dedicated command topic: <root>cmd/output_device (HA select)
#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
  {
    char outTopic[160];
    snprintf(outTopic, sizeof(outTopic), "%s%s", MQTT_ROOT_TOPIC, "cmd/output_device");
    if (strcmp(topic, outTopic) == 0) {
      const size_t n = (len < 31) ? len : 31;
      char buf[32];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      // Trim whitespace
      char* s = buf;
      while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;

      const bool wantBt =
        (strcasecmp(s, "bluetooth") == 0) ||
        (strcasecmp(s, "bt") == 0) ||
        (strcmp(s, "1") == 0);

      const bool wantSpk =
        (strcasecmp(s, "speaker") == 0) ||
        (strcasecmp(s, "spk") == 0) ||
        (strcmp(s, "0") == 0);

      if (!wantBt && !wantSpk) return;

      const bool wasBt = (config.store.outputDevice == 1);
      const bool nowBt = wantBt;
      if (config.getMode() == PM_BLUETOOTH) {  // never touch the HiGrow TX path while it is the phone's sink
        mqttPublishOutputDevice(true);
        return;
      }
#if defined(BT_COMPANION_PINS_TODO) && BT_COMPANION_PINS_TODO
      if (nowBt) {  // companion not wired yet: never select BT output
        mqttPublishOutputDevice(true);
        return;
      }
#endif
      if (nowBt == wasBt) {
        mqttPublishOutputDevice(true);
        return;
      }

      // Save current volume for the current output, then switch outputs and restore.
      const uint8_t curVol = config.store.volume;
      if (wasBt) config.saveValue(&config.store.volumeBt, curVol, false);
      else       config.saveValue(&config.store.volumeSpeaker, curVol, false);

      config.saveValue(&config.store.outputDevice, (uint8_t)(nowBt ? 1 : 0));

      const uint8_t newVol = nowBt ? config.store.volumeBt : config.store.volumeSpeaker;
      config.setVolume(newVol);
      player.setVol(newVol);

      if (nowBt) {
        player.setSpeakerForceMuted(true);
        btcompanion_setEnabled(true);
      } else {
        btcompanion_setEnabled(false);
        player.setSpeakerForceMuted(true);
        player.scheduleSpeakerUnmute(SPEAKER_UNMUTE_DELAY_MS);
      }

      mqttPublishOutputDevice(true);
      mqttPublishStatus();
      return;
    }
  }
#endif

  // Dedicated command topic: <root>cmd/biamp_enable (HA switch)
#if defined(BIAMP_ENABLE) && (BIAMP_ENABLE != 0)
  {
    char t[160];
    snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "cmd/biamp_enable");
    if (strcmp(topic, t) == 0) {
      const size_t n = (len < 31) ? len : 31;
      char buf[32];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      // Trim whitespace
      char* s = buf;
      while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;

      bool enable = false;
      bool recognized = true;
      if (strcasecmp(s, "on") == 0 || strcasecmp(s, "enable") == 0 || strcmp(s, "1") == 0) enable = true;
      else if (strcasecmp(s, "off") == 0 || strcasecmp(s, "disable") == 0 || strcmp(s, "0") == 0) enable = false;
      else if (isTruthyPayload(s)) enable = true;
      else recognized = false;
      if (!recognized) return;

      const uint8_t want = enable ? 1 : 0;
      if (config.store.biampEnable == want) {
        mqttPublishBiampEnable(true);
        return;
      }
      config.saveValue(&config.store.biampEnable, want);
      mqttPublishBiampEnable(true);
      mqttPublishStatus();
      return;
    }
  }

  // Dedicated command topic: <root>cmd/biamp_map (HA select)
  {
    char t[160];
    snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "cmd/biamp_map");
    if (strcmp(topic, t) == 0) {
      const size_t n = (len < 31) ? len : 31;
      char buf[32];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      // Trim whitespace
      char* s = buf;
      while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;

      int lowOnLeft = -1;
      if (strcasecmp(s, "low->left") == 0 || strcasecmp(s, "low-left") == 0 || strcasecmp(s, "lowleft") == 0) lowOnLeft = 1;
      else if (strcasecmp(s, "low->right") == 0 || strcasecmp(s, "low-right") == 0 || strcasecmp(s, "lowright") == 0) lowOnLeft = 0;
      else if (strcasecmp(s, "left") == 0) lowOnLeft = 1;
      else if (strcasecmp(s, "right") == 0) lowOnLeft = 0;
      else if (strcmp(s, "1") == 0) lowOnLeft = 1;
      else if (strcmp(s, "0") == 0) lowOnLeft = 0;
      if (lowOnLeft < 0) return;

      const uint8_t want = (uint8_t)(lowOnLeft ? 1 : 0);
      if (config.store.biampLowOnLeft == want) {
        mqttPublishBiampMap(true);
        return;
      }
      config.saveValue(&config.store.biampLowOnLeft, want);
      mqttPublishBiampMap(true);
      mqttPublishStatus();
      return;
    }
  }

  // Dedicated command topic: <root>cmd/biamp_crossover_hz (HA number)
  {
    char t[160];
    snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "cmd/biamp_crossover_hz");
    if (strcmp(topic, t) == 0) {
      const size_t n = (len < 15) ? len : 15;
      char buf[16];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      // Trim whitespace
      char* s = buf;
      while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;

      int hz = atoi(s);
      if (hz < 50) hz = 50;
      if (hz > 20000) hz = 20000;
      const uint16_t want = (uint16_t)hz;
      if (config.store.biampCrossoverHz == want) {
        mqttPublishBiampCrossoverHz(true);
        return;
      }
      config.saveValue(&config.store.biampCrossoverHz, want);
      mqttPublishBiampCrossoverHz(true);
      mqttPublishStatus();
      return;
    }
  }

#endif

  // Dedicated command topic: <root>cmd/playback_mode (HA select)
  {
    char modeTopic[160];
    snprintf(modeTopic, sizeof(modeTopic), "%s%s", MQTT_ROOT_TOPIC, "cmd/playback_mode");
    if (strcmp(topic, modeTopic) == 0) {
      const size_t n = (len < 31) ? len : 31;
      char buf[32];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      // Trim whitespace
      char* s = buf;
      while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;

#ifdef USE_DLNA
      if (strcasecmp(s, "dlna") == 0) {
        player.sendCommand({PR_SWITCH_PLAYLIST, 1});
        mqttPublishStatus();
        return;
      }
#endif
      if (strcasecmp(s, "podcast") == 0 || strcasecmp(s, "podcasts") == 0) {
        config.changeMode(PM_PODCAST);
        mqttPublishStatus();
        return;
      }
      if (strcasecmp(s, "sd card") == 0 || strcasecmp(s, "sd") == 0) {
        config.changeMode(PM_SDCARD);
        mqttPublishStatus();
        return;
      }
      if (strcasecmp(s, "web streaming") == 0 || strcasecmp(s, "web") == 0) {
#ifdef USE_DLNA
        if (config.store.playlistSource == PL_SRC_DLNA) {
          player.sendCommand({PR_SWITCH_PLAYLIST, 0});
        }
#endif
        config.changeMode(PM_WEB);
        mqttPublishStatus();
        return;
      }
#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
      if (strcasecmp(s, "bluetooth") == 0 || strcasecmp(s, "bt") == 0) {
        config.changeMode(PM_BLUETOOTH);
        mqttPublishStatus();
        return;
      }
#endif
      return;
    }
  }

  // Dedicated command topic: <root>cmd/volume
  {
    char volTopic[160];
    snprintf(volTopic, sizeof(volTopic), "%s%s", MQTT_ROOT_TOPIC, "cmd/volume");
    if (strcmp(topic, volTopic) == 0) {
      const size_t n = (len < 15) ? len : 15;
      char buf[16];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      int v = atoi(buf);
      if (v < 0) v = 0;
      if (v > 100) v = 100;
      player.setVol((uint8_t)v);
      return;
    }
  }

  // Dedicated command topic: <root>cmd/brightness
  {
    char briTopic[160];
    snprintf(briTopic, sizeof(briTopic), "%s%s", MQTT_ROOT_TOPIC, "cmd/brightness");
    if (strcmp(topic, briTopic) == 0) {
      const size_t n = (len < 15) ? len : 15;
      char buf[16];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      int v = atoi(buf);
      if (v < 0) v = 0;
      if (v > 100) v = 100;
#if (BRIGHTNESS_PIN != 255)
      backlightPlugin.setUserBrightness((uint8_t)v, true);
#else
      config.store.brightness = (uint8_t)v;
      config.setBrightness(true);
      mqttPublishStatus();
#endif
      return;
    }
  }

  // Dedicated command topic: <root>cmd/webgain (HA number, 0..12 dB)
  {
    char t[160];
    snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "cmd/webgain");
    if (strcmp(topic, t) == 0) {
      const size_t n = (len < 7) ? len : 7;
      char buf[8]; strncpy(buf, payload, n); buf[n] = '\0';
      webgain_set(atoi(buf), true);
      mqttPublishWebgain(true);
      return;
    }
  }

  // <root>cmd/screensaver*: style "Clock"/"Fluid"/"Game of Life" (or 0/1/2, "life"), palette by name
  // or 0..5 / 7 (Random), idle/playing enable ON/OFF, idle timeout s, playing timeout min.
  {
    static const char* const ssCmds[] = { "cmd/screensaverstyle", "cmd/screensavergolstyle", "cmd/screensaver",
                                          "cmd/screensavertimeout", "cmd/screensaverplaying", "cmd/screensaverplayingtimeout",
                                          "cmd/screensavernpduration" };
    const size_t rl = strlen(MQTT_ROOT_TOPIC);
    if (strncmp(topic, MQTT_ROOT_TOPIC, rl) == 0) {
      const char* sub = topic + rl;
      for (int i = 0; i < 7; i++) {
        if (strcmp(sub, ssCmds[i]) != 0) continue;
        const size_t n = (len < 23) ? len : 23;
        char buf[24]; strncpy(buf, payload, n); buf[n] = '\0';
        switch (i) {
          case 0: { int v = parseSsStyle(buf); if (v >= 0) config.setScreensaverStyle((uint8_t)v); break; }
          case 1: { int v = parseGolStyle(buf); if (v >= 0) config.setScreensaverGolStyle((uint8_t)v); break; }
          case 2: { const bool on = parseOnOff(buf); if (on != (bool)config.store.screensaverEnabled) config.enableScreensaver(on); break; }
          case 3: { const int v = atoi(buf); if (v > 0 && v != config.store.screensaverTimeout) config.setScreensaverTimeout((uint16_t)v); break; }
          case 4: { const bool on = parseOnOff(buf); if (on != (bool)config.store.screensaverPlayingEnabled) config.setScreensaverPlayingEnabled(on); break; }
          case 5: { const int v = atoi(buf); if (v > 0 && v != config.store.screensaverPlayingTimeout) config.setScreensaverPlayingTimeout((uint16_t)v); break; }
          case 6: { const int v = atoi(buf); if (v >= 2 && v <= 30 && v != config.store.screensaverNpDuration) config.setScreensaverNpDuration((uint8_t)v); break; }
        }
        mqttPublishScreensaver(true);
        return;
      }
    }
  }

#if defined(ORIENT_ENABLE) && ORIENT_ENABLE
  // <root>cmd/rotmode: "Off"/"Auto 180"/"Auto All" or 0/1/2.  <root>cmd/rotlock: ON/OFF or 1/0.
  {
    char t[160];
    snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "cmd/rotmode");
    if (strcmp(topic, t) == 0) {
      const size_t n = (len < 15) ? len : 15;
      char buf[16]; strncpy(buf, payload, n); buf[n] = '\0';
      uint8_t m;
      if (strcasecmp(buf, "off") == 0) m = 0;
      else if (strcasecmp(buf, "auto 180") == 0) m = 1;
      else if (strcasecmp(buf, "auto all") == 0) m = 2;
      else m = (uint8_t)atoi(buf);
      orient_setRotmode(m, true);
      mqttPublishOrient(true);
      return;
    }
    snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "cmd/rotlock");
    if (strcmp(topic, t) == 0) {
      const size_t n = (len < 7) ? len : 7;
      char buf[8]; strncpy(buf, payload, n); buf[n] = '\0';
      const bool on = (strcasecmp(buf, "on") == 0) || (strcasecmp(buf, "true") == 0) || (atoi(buf) != 0);
      orient_setLock(on, true);
      mqttPublishOrient(true);
      return;
    }
  }
#endif

  // Dedicated command topic: <root>cmd/balance (HA number, -16..16)
  {
    char t[160];
    snprintf(t, sizeof(t), "%s%s", MQTT_ROOT_TOPIC, "cmd/balance");
    if (strcmp(topic, t) == 0) {
      const size_t n = (len < 15) ? len : 15;
      char buf[16];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      // Trim whitespace
      char* s = buf;
      while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
      int v = atoi(s);
      if (v < -16) v = -16;
      if (v > 16)  v = 16;
      const int8_t want = (int8_t)v;
      if (config.store.balance == want) {
        mqttPublishBalance(true);
        return;
      }
      config.setBalance(want);
      mqttPublishBalance(true);
      mqttPublishStatus();
      return;
    }
  }

  // Dedicated command topics: treble/middle/bass (HA numbers, -16..16)
  {
    auto parseTone = [&](const char* suffix, int8_t* out) -> bool {
      if (!out) return false;
      char t[160];
      snprintf(t, sizeof(t), "%s%s%s", MQTT_ROOT_TOPIC, "cmd/", suffix);
      if (strcmp(topic, t) != 0) return false;
      const size_t n = (len < 15) ? len : 15;
      char buf[16];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      char* s = buf;
      while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
      int v = atoi(s);
      if (v < -16) v = -16;
      if (v > 16)  v = 16;
      *out = (int8_t)v;
      return true;
    };

    int8_t v = 0;
    if (parseTone("treble", &v)) {
      if (config.store.trebble == v) { mqttPublishTone(true); return; }
      config.setTone(config.store.bass, config.store.middle, v);
      mqttPublishTone(true);
      mqttPublishStatus();
      return;
    }
    if (parseTone("middle", &v)) {
      if (config.store.middle == v) { mqttPublishTone(true); return; }
      config.setTone(config.store.bass, v, config.store.trebble);
      mqttPublishTone(true);
      mqttPublishStatus();
      return;
    }
    if (parseTone("bass", &v)) {
      if (config.store.bass == v) { mqttPublishTone(true); return; }
      config.setTone(v, config.store.middle, config.store.trebble);
      mqttPublishTone(true);
      mqttPublishStatus();
      return;
    }
  }

  // Dedicated command topic: <root>cmd/sleep
  {
    char sleepTopic[160];
    snprintf(sleepTopic, sizeof(sleepTopic), "%s%s", MQTT_ROOT_TOPIC, "cmd/sleep");
    if (strcmp(topic, sleepTopic) == 0) {
      const size_t n = (len < 31) ? len : 31;
      char buf[32];
      strncpy(buf, payload, n);
      buf[n] = '\0';
      if (isTruthyPayload(buf)) mqttEnterSleep();
      return;
    }
  }

  if(len<20){
    char buf[len+1];
    strncpy(buf, payload, len);
    buf[len]='\0';
    if (strcmp(buf, "sleep") == 0 || strcmp(buf, "deepsleep") == 0) { mqttEnterSleep(); return; }
    if (strcmp(buf, "prev") == 0) { player.prev(); return; }
    if (strcmp(buf, "next") == 0) { player.next(); return; }
    if (strcmp(buf, "toggle") == 0) { player.sendCommand({PR_TOGGLE, 0}); return; }
    if (strcmp(buf, "stop") == 0) { player.sendCommand({PR_STOP, 0}); return; }
    if (strcmp(buf, "start") == 0 || strcmp(buf, "play") == 0) { player.sendCommand({PR_PLAY, config.lastStation()}); return; }
    if (strcmp(buf, "boot") == 0 || strcmp(buf, "reboot") == 0) { ESP.restart(); return; }
    if (strcmp(buf, "volm") == 0) {
      player.stepVol(false);
      return;
    }
    if (strcmp(buf, "volp") == 0) {
      player.stepVol(true);
      return;
    }
    if (strcmp(buf, "turnoff") == 0) {
      uint8_t sst = config.store.smartstart;
      config.setDspOn(0);
      player.sendCommand({PR_STOP, 0});
      delay(100);
      config.saveValue(&config.store.smartstart, sst);
      return;
    }
    if (strcmp(buf, "turnon") == 0) {
      config.setDspOn(1);
      if (config.store.smartstart == 1) player.sendCommand({PR_PLAY, config.lastStation()});
      return;
    }
    int volume;
    if ( sscanf(buf, "vol %d", &volume) == 1) {
      if (volume < 0) volume = 0;
      if (volume > 100) volume = 100;
      player.setVol(volume);
      return;
    }
    int sb;
    if (sscanf(buf, "play %d", &sb) == 1 ) {
      if (sb < 1) sb = 1;
      uint16_t cs = config.playlistLength();
      if (sb >= cs) sb = cs;
      player.sendCommand({PR_PLAY, (uint16_t)sb});
      return;
    }

#ifdef USE_SD
    // Mode switch: "mode -1" toggles WEB<->SD (matches encoder double-click behavior),
    // "mode 0" forces WEB, "mode 1" forces SD, "mode 2" forces Podcast.
    int newMode;
    if (sscanf(buf, "mode %d", &newMode) == 1) {
      config.changeMode(newMode);
      return;
    }
#endif
  }else{
    if(len>MQTT_BURL_SIZE) return;
    strncpy(player.burl, payload, len);
    player.burl[len]='\0';
    player.sendCommand({PR_BURL, 0});
    return;
  }
  /*if (strstr(buf, "http")==0){
    if(len+1>sizeof(player.burl)) return;
    strlcpy(player.burl, payload, len+1);
    return;
  }*/
}

#endif // #ifdef MQTT_ROOT_TOPIC
