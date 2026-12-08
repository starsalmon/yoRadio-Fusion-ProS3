#include "backlight.h"
#include <Arduino.h>
#include <Wire.h>
#include "../../core/config.h"
#include "../../core/display.h"
#include "../../core/network.h"
#include "../../core/options.h"
#ifdef MQTT_ROOT_TOPIC
#include "../../core/mqtt.h"
#endif

#if (BRIGHTNESS_PIN != 255)

#define DEFAULT_DIM_LEVEL     2
#define DEFAULT_DIM_INTERVAL  60

#ifndef FADE_STEP
#define FADE_STEP 1
#endif

#ifndef FADE_PERIOD
    #define FADE_PERIOD 1000
#endif

BacklightPlugin backlightPlugin; // Global Instance

BacklightPlugin::BacklightPlugin() {}

// ---- Optional BH1750 ambient light sensor (no extra deps) ----
// Enabled via build flags/macros (typically in myoptions.h).
#if defined(BH1750_ENABLE) && (BH1750_ENABLE != 0)
namespace {
// Default I2C address: 0x23 (ADDR pin low), alternate: 0x5C (ADDR pin high)
#ifndef BH1750_I2C_ADDR
  #define BH1750_I2C_ADDR 0x23
#endif
#ifndef BH1750_UPDATE_MS
  #define BH1750_UPDATE_MS 1000u
#endif
#ifndef BH1750_LUX_MIN
  #define BH1750_LUX_MIN 1.0f
#endif
#ifndef BH1750_LUX_MAX
  #define BH1750_LUX_MAX 800.0f
#endif
#ifndef BH1750_BRIGHTNESS_MIN_PCT
  #define BH1750_BRIGHTNESS_MIN_PCT 5
#endif
#ifndef BH1750_BRIGHTNESS_MAX_PCT
  #define BH1750_BRIGHTNESS_MAX_PCT 100
#endif
#ifndef BH1750_SMOOTH_ALPHA_X100
  // 0..100 (higher = faster response). 25 = ~4s to settle at 1Hz updates.
  #define BH1750_SMOOTH_ALPHA_X100 25
#endif
#ifndef BH1750_GAMMA
  // <1.0 biases brighter at low lux; >1.0 biases darker at low lux.
  #define BH1750_GAMMA 0.60f
#endif
#ifndef BH1750_RESPECT_USER_MAX
  // If 1: user's brightness slider caps auto brightness.
  #define BH1750_RESPECT_USER_MAX 1
#endif
#ifndef BH1750_DIAG_LOG
  #define BH1750_DIAG_LOG 0
#endif

static uint32_t s_lastBhReadMs = 0;

static bool bhWrite1(uint8_t cmd) {
  Wire.beginTransmission((uint8_t)BH1750_I2C_ADDR);
  Wire.write(cmd);
  return Wire.endTransmission() == 0;
}

static bool bhReadLux_x10(uint16_t* outLux_x10) {
  if (!outLux_x10) return false;
  const uint8_t want = 2;
  const uint8_t got = Wire.requestFrom((uint8_t)BH1750_I2C_ADDR, want);
  if (got != want) return false;
  const uint16_t raw = ((uint16_t)Wire.read() << 8) | (uint16_t)Wire.read();
  // BH1750: raw / 1.2 = lux. Keep lux*10 to avoid floats in the hot path.
  const float lux = (float)raw / 1.2f;
  uint32_t lx10 = (uint32_t)lroundf(max(0.0f, lux) * 10.0f);
  if (lx10 > 65535u) lx10 = 65535u;
  *outLux_x10 = (uint16_t)lx10;
  return true;
}

static uint8_t bhLuxToBrightnessPct(uint16_t lux_x10, uint8_t userCapPct) {
  // Prefer runtime tuning via config.store (MQTT/HA), fall back to compile-time defaults.
  const uint16_t luxMin_x10 = (config.store.alsLuxMin_x10 != 0) ? config.store.alsLuxMin_x10 : (uint16_t)lroundf(BH1750_LUX_MIN * 10.0f);
  const uint16_t luxMax_x10 = (config.store.alsLuxMax_x10 != 0) ? config.store.alsLuxMax_x10 : (uint16_t)lroundf(BH1750_LUX_MAX * 10.0f);
  const uint8_t  pctMin = config.store.alsMinPct;
  const uint8_t  pctMax = config.store.alsMaxPct;
  const float    gamma = (float)config.store.alsGammaX100 / 100.0f;

  float lux = (float)lux_x10 / 10.0f;
  float luxMin = (float)luxMin_x10 / 10.0f;
  float luxMax = (float)luxMax_x10 / 10.0f;
  if (lux < luxMin) lux = luxMin;
  if (lux > luxMax) lux = luxMax;

  float n = 0.0f;
  if (luxMax > luxMin) {
    n = (lux - luxMin) / (luxMax - luxMin);
  }
  n = powf(n, gamma);
  float pct = (float)pctMin + n * (float)((int)pctMax - (int)pctMin);

  int ip = (int)lroundf(pct);
  if (ip < 0) ip = 0;
  if (ip > 100) ip = 100;
#if BH1750_RESPECT_USER_MAX
  if (ip > (int)userCapPct) ip = (int)userCapPct;
#endif
  return (uint8_t)ip;
}
} // namespace
#endif // BH1750_ENABLE


// ---- Optional analog ambient light sensor (FeatherS3[D] onboard ALS-PT19 on IO4 / ADC1_CH3) ----
// Reuses this plugin: the user's brightness (web/HA slider) stays the MAXIMUM, the sensor only dims below it.
// Pipeline: oversampled analogReadMilliVolts -> EMA -> log-scale map -> hysteresis latch -> slow ramp.
// The PT19 phototransistor is read across a 100k load (not lux): the span below is in raw mV and must be
// tuned on the bench using the "[ALS]" log line / "als_raw_mv" MQTT topic.
#if defined(ALS_ANALOG_ENABLE) && (ALS_ANALOG_ENABLE != 0)
#ifndef ALS_ANALOG_PIN
  #define ALS_ANALOG_PIN 4
#endif
#ifndef ALS_ANALOG_SAMPLE_MS
  #define ALS_ANALOG_SAMPLE_MS 400u      // sample period (the plugin ticker runs every 0.5 s / 1 s, so effective ~0.5 s)
#endif
#ifndef ALS_ANALOG_OVERSAMPLE
  #define ALS_ANALOG_OVERSAMPLE 8        // ADC reads averaged per sample
#endif
#ifndef ALS_ANALOG_EMA_X100
  #define ALS_ANALOG_EMA_X100 15         // 0..100 per sample; 15 @ ~0.5 s is a ~3 s time constant
#endif
#ifndef ALS_ANALOG_MV_DARK
  #define ALS_ANALOG_MV_DARK 40.0f       // at/below this -> ALS_ANALOG_MIN_PCT
#endif
#ifndef ALS_ANALOG_MV_BRIGHT
  #define ALS_ANALOG_MV_BRIGHT 1800.0f   // at/above this -> ALS_ANALOG_MAX_PCT
#endif
#ifndef ALS_ANALOG_MIN_PCT
  #define ALS_ANALOG_MIN_PCT 10          // floor: the screen never goes fully dark
#endif
#ifndef ALS_ANALOG_MAX_PCT
  #define ALS_ANALOG_MAX_PCT 100
#endif
#ifndef ALS_ANALOG_GAMMA
  #define ALS_ANALOG_GAMMA 1.0f          // applied on top of the log scale; <1 brighter in the dark, >1 darker
#endif
#ifndef ALS_ANALOG_HYST_PCT
  #define ALS_ANALOG_HYST_PCT 4          // target only moves when the mapped value differs by at least this
#endif
#ifndef ALS_ANALOG_RAMP_UP
  #define ALS_ANALOG_RAMP_UP 2           // % per sample towards brighter
#endif
#ifndef ALS_ANALOG_RAMP_DOWN
  #define ALS_ANALOG_RAMP_DOWN 1         // % per sample towards darker (slower)
#endif
#ifndef ALS_ANALOG_DIAG_LOG
  #define ALS_ANALOG_DIAG_LOG 1          // serial "[ALS] ..." line on change, at most every 2 s
#endif
#if (ALS_ANALOG_MIN_PCT > ALS_ANALOG_MAX_PCT) || (ALS_ANALOG_MAX_PCT > 100)
  #error "ALS_ANALOG_MIN_PCT must be <= ALS_ANALOG_MAX_PCT <= 100"
#endif

namespace {
static bool     s_alsLock = false;          // try-lock: on_ticker runs on two cores (0.5 s on display, 1 s on player)
static bool     s_alsSeeded = false;
static uint32_t s_alsLastMs = 0;
static float    s_alsEmaMv = 0.0f;
static uint16_t s_alsRawMv = 0;             // last oversampled reading (unsmoothed)
static uint8_t  s_alsTargetPct = 100;       // latched (hysteresis) ambient limit; 100 until first sample

static uint16_t alsReadMv() {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < ALS_ANALOG_OVERSAMPLE; i++) sum += analogReadMilliVolts(ALS_ANALOG_PIN);
  return (uint16_t)(sum / ALS_ANALOG_OVERSAMPLE);
}

static uint8_t alsMvToPct(float mv) {
  if (mv < ALS_ANALOG_MV_DARK) mv = ALS_ANALOG_MV_DARK;
  if (mv > ALS_ANALOG_MV_BRIGHT) mv = ALS_ANALOG_MV_BRIGHT;
  float n = logf(mv / ALS_ANALOG_MV_DARK) / logf(ALS_ANALOG_MV_BRIGHT / ALS_ANALOG_MV_DARK);
  n = powf(n, ALS_ANALOG_GAMMA);
  float pct = (float)ALS_ANALOG_MIN_PCT + n * (float)(ALS_ANALOG_MAX_PCT - ALS_ANALOG_MIN_PCT);
  int ip = (int)lroundf(pct);
  if (ip < ALS_ANALOG_MIN_PCT) ip = ALS_ANALOG_MIN_PCT;
  if (ip > ALS_ANALOG_MAX_PCT) ip = ALS_ANALOG_MAX_PCT;
  return (uint8_t)ip;
}

// Latch with hysteresis; the extremes (floor/ceiling) are always reachable.
static void alsLatchTarget(uint8_t mapped) {
  const int d = abs((int)mapped - (int)s_alsTargetPct);
  const bool extreme = (mapped == ALS_ANALOG_MIN_PCT || mapped == ALS_ANALOG_MAX_PCT);
  if (d >= ALS_ANALOG_HYST_PCT || (extreme && d > 0)) s_alsTargetPct = mapped;
}

// Take one sample if due (or forced to seed). Returns true when this call took a new sample.
static bool alsAnalogSample(uint32_t now, bool seed) {
  if (!seed && s_alsSeeded && (uint32_t)(now - s_alsLastMs) < (uint32_t)ALS_ANALOG_SAMPLE_MS) return false;
  if (s_alsLock) return false;
  s_alsLock = true;
  if (!s_alsSeeded) {
    // Arduino-ESP32 3.x: pinMode() claims the pin as a GPIO, so a following analogSetPinAttenuation()
    // logs "Pin is not configured as analog channel". One throw-away analogReadMilliVolts() attaches the
    // pin to the ADC oneshot driver first; then the attenuation can be set (default is 11 dB anyway).
    (void)analogReadMilliVolts(ALS_ANALOG_PIN);
    analogSetPinAttenuation(ALS_ANALOG_PIN, ADC_11db);  // ~0..3.1 V
  }
  const uint16_t mv = alsReadMv();
  s_alsRawMv = mv;
  s_alsLastMs = now;
  if (!s_alsSeeded) {
    s_alsEmaMv = (float)mv;
    s_alsTargetPct = alsMvToPct(s_alsEmaMv);
    s_alsSeeded = true;
  } else {
    const float a = (float)ALS_ANALOG_EMA_X100 / 100.0f;
    s_alsEmaMv += a * ((float)mv - s_alsEmaMv);
    alsLatchTarget(alsMvToPct(s_alsEmaMv));
  }
  s_alsLock = false;
  return true;
}
} // namespace

// Latest ambient brightness limit (100 = no limit). Seeds itself on first use so the very first backlight
// write after boot/wake is already ambient-limited (no full-brightness flash in a dark room).
uint8_t backlightAlsCeilingPct() {
  if (!config.store.alsEnable) return 100;
  if (!s_alsSeeded) alsAnalogSample(millis(), true);
  return s_alsSeeded ? s_alsTargetPct : 100;
}
uint16_t backlightAlsRawMv() { return s_alsSeeded ? s_alsRawMv : 0; }
uint16_t backlightAlsSmoothMv() { return s_alsSeeded ? (uint16_t)lroundf(s_alsEmaMv) : 0; }
static inline uint8_t alsCapPct(uint8_t p) { const uint8_t c = backlightAlsCeilingPct(); return p < c ? p : c; }
#else
static inline uint8_t alsCapPct(uint8_t p) { return p; }
#endif // ALS_ANALOG_ENABLE

void backlightPluginInit() {
    pm.add(&backlightPlugin);
   if (!config.store.blDimLevel)    config.store.blDimLevel = DEFAULT_DIM_LEVEL;
   if (!config.store.blDimInterval) config.store.blDimInterval = DEFAULT_DIM_INTERVAL;
}

bool BacklightPlugin::isFading() const {
    return state == FADING;
}

bool BacklightPlugin::isDimmed() const {
    return state == DIMMED;
}

void BacklightPlugin::notifyActivity() {
    activity();
}

void BacklightPlugin::activity() {
    lastActivity = millis();
}

void BacklightPlugin::setUserBrightness(uint8_t pct, bool save) {
    if (pct > 100) pct = 100;

    // Update baseline so future wake() doesn't revert to an old value.
    normalBrightness = pct;
    currentBrightness = pct;
    targetBrightness = pct;
    brightnessCaptured = true;

    config.store.brightness = pct;
    config.setBrightness(save);
    currentBrightness = alsCapPct(pct);  // hardware was written ambient-limited (analog ALS builds)

    lastUiWakeMs = millis();
    lastActivity = millis();
    lastFadeStep = millis();
    state = WAIT;

#ifdef MQTT_ROOT_TOPIC
    mqttPublishStatus(); // also updates retained brightness topic
#endif
}

bool BacklightPlugin::justWoke() const {
    return (millis() - lastUiWakeMs) < 500; // After waking up, it ignores touches for this amount of time.
}


void BacklightPlugin::wake() {
    if (!config.store.blDimEnable) return;

    // Ha még nincs baseline, most rögzítsük
    if (!brightnessCaptured) {
        // "User brightness" (manual slider) is our awake baseline / cap.
        normalBrightness  = config.store.brightness;
        currentBrightness = normalBrightness;
        targetBrightness  = normalBrightness;
        brightnessCaptured = true;
    }

    currentBrightness = alsCapPct(normalBrightness);
    targetBrightness  = normalBrightness;

    // Hardware only (do not overwrite the user's brightness setting).
    config.setBrightnessRaw(currentBrightness);

    lastUiWakeMs = millis();
    lastActivity = millis();
    lastFadeStep = millis();
    state = WAIT;
}

#if defined(ALS_ANALOG_ENABLE) && (ALS_ANALOG_ENABLE != 0)
// Analog ALS: one sample per ALS_ANALOG_SAMPLE_MS, then one ramp step towards
// min(user brightness, ambient limit). Never while dimmed/fading (wake() re-applies the limit).
// Called from tick() in every display mode. In SCREENBLANK / panel asleep the sensor is still sampled
// (EMA stays current) but nothing is written to the backlight.
void BacklightPlugin::alsAnalogTick() {
  const bool dimEnabled = (config.store.blDimEnable != 0);
  const uint32_t now = millis();
  // Analog ALS: one sample per ALS_ANALOG_SAMPLE_MS, then one ramp step towards
  // min(user brightness, ambient limit). Never while dimmed/fading (wake() re-applies the limit).
  if (alsAnalogSample(now, false)) {
      const bool blanked = (display.mode() == SCREENBLANK) || display.panelAsleep;
    if (!blanked && (!dimEnabled || state == WAIT)) {
          const int cap  = normalBrightness ? (int)normalBrightness : (int)config.store.brightness;
          const int amb  = config.store.alsEnable ? (int)s_alsTargetPct : 100;
          const int want = min(cap, amb);
          const int cur  = (int)currentBrightness;
          if (cur != want) {
              int next = cur;
              if (cur < want) next = min(want, cur + (int)ALS_ANALOG_RAMP_UP);
              else            next = max(want, cur - (int)ALS_ANALOG_RAMP_DOWN);
              currentBrightness = (uint8_t)next;
              config.setBrightnessRaw(currentBrightness);
          }
      }
#if ALS_ANALOG_DIAG_LOG
      {
          static uint32_t s_lastLogMs = 0;
          static uint16_t s_lastMv = 0;
          static uint8_t  s_lastTgt = 255, s_lastCur = 255;
          const bool changed = (abs((int)s_alsRawMv - (int)s_lastMv) >= 20) ||
                               (s_alsTargetPct != s_lastTgt) || (currentBrightness != s_lastCur);
          if (changed && (s_lastLogMs == 0 || (uint32_t)(now - s_lastLogMs) >= 2000u)) {
              s_lastLogMs = now;
              s_lastMv = s_alsRawMv;
              s_lastTgt = s_alsTargetPct;
              s_lastCur = currentBrightness;
              Serial.printf("[ALS] raw=%umV ema=%umV tgt=%u%% user=%u%% cur=%u%% en=%d state=%d\n",
                            (unsigned)s_alsRawMv, (unsigned)lroundf(s_alsEmaMv), (unsigned)s_alsTargetPct,
                            (unsigned)(normalBrightness ? normalBrightness : config.store.brightness),
                            (unsigned)currentBrightness, (int)config.store.alsEnable, (int)state);
          }
      }
#endif
  }
}
#endif


void BacklightPlugin::tick() {
    const bool dimEnabled = (config.store.blDimEnable != 0);

    // baseline brightness rögzítés
    if (!brightnessCaptured) {
        normalBrightness = config.store.brightness;
        currentBrightness = alsCapPct(normalBrightness);  // boot write was ALS-limited; do not ramp from the user value
        brightnessCaptured = true;
        lastActivity = millis();
    }

#if defined(ALS_ANALOG_ENABLE) && (ALS_ANALOG_ENABLE != 0)
    // Analog ALS runs in every display mode, including SCREENSAVER (adjust) and SCREENBLANK / panel asleep
    // (sample only: the backlight stays off, the smoothed value is current when the screen wakes).
    alsAnalogTick();
    if (display.mode() == SCREENSAVER) return;
#endif
    if (display.mode() == SCREENSAVER || display.mode() == SCREENBLANK) return;
    if (network.status == SOFT_AP) return;
    if (!display.ready()) return;

    displayMode_e m = display.mode();
    if (m != lastMode) {
        lastMode = m;
        // If dimming is disabled, treat any mode change as "activity" (no fade state machine).
        if (!dimEnabled) activity();
        else {
            if (state == DIMMED || state == FADING) wake();
            else activity();
        }
    }

    uint32_t now = millis();

#if defined(BH1750_ENABLE) && (BH1750_ENABLE != 0)
    // Ambient auto-brightness: update once per second (or configured interval),
    // adjust the "normal" (awake) brightness smoothly.
    if (config.store.alsEnable && bh1750Ready &&
        (s_lastBhReadMs == 0 || (uint32_t)(now - s_lastBhReadMs) >= (uint32_t)config.store.alsUpdateMs)) {
        s_lastBhReadMs = now;
        uint16_t lux_x10 = 0;
        if (bhReadLux_x10(&lux_x10)) {
            // Exponential smoothing on lux (integer domain).
            if (bh1750Lux_x10 == 0) bh1750Lux_x10 = lux_x10;
            const uint32_t a = (uint32_t)config.store.alsAlphaX100;
            bh1750Lux_x10 = (uint16_t)((((uint32_t)bh1750Lux_x10 * (100u - a)) + ((uint32_t)lux_x10 * a)) / 100u);

            // Use the user's current brightness as a cap (if enabled).
            const uint8_t userCap = normalBrightness ? normalBrightness : config.store.brightness;
            bhTargetBrightness = bhLuxToBrightnessPct(bh1750Lux_x10, userCap);

            // If we're not dimmed, gently move current brightness toward ambient target.
            if (!dimEnabled || state == WAIT) {
                const int cur = (int)currentBrightness;
                const int tgt = (int)normalBrightness;
                // Aim for the ambient target but never exceed the user baseline/cap.
                const int want = min(tgt, (int)bhTargetBrightness);
                if (cur != want) {
                    const int step = 2;
                    int next = cur;
                    if (cur < want) next = min(want, cur + step);
                    else            next = max(want, cur - step);
                    currentBrightness = (uint8_t)next;
                    config.setBrightnessRaw(currentBrightness);
                }
            }

#if BH1750_DIAG_LOG
            {
                static uint32_t s_lastLogMs = 0;
                static uint16_t s_lastLux_x10 = 0;
                static uint8_t  s_lastTgt = 255;
                static uint8_t  s_lastCur = 255;
                const bool changed =
                    (abs((int)bh1750Lux_x10 - (int)s_lastLux_x10) >= 50) || // 5 lux
                    (bhTargetBrightness != s_lastTgt) ||
                    (currentBrightness != s_lastCur);
                if (changed && (s_lastLogMs == 0 || (uint32_t)(now - s_lastLogMs) >= 2000u)) {
                    s_lastLogMs = now;
                    s_lastLux_x10 = bh1750Lux_x10;
                    s_lastTgt = bhTargetBrightness;
                    s_lastCur = currentBrightness;
                    Serial.printf("[BH1750] lux=%.1f cap=%u tgt=%u cur=%u dim=%d\n",
                                  (double)((float)bh1750Lux_x10 / 10.0f),
                                  (unsigned)userCap,
                                  (unsigned)bhTargetBrightness,
                                  (unsigned)currentBrightness,
                                  (int)(state != WAIT));
                }
            }
#endif
        }
    }
#endif

    // In "ambient only" mode (dimming disabled), we're done.
    if (!dimEnabled) return;

    switch (state) {

        case WAIT:
            if (now - lastActivity > (uint32_t)config.store.blDimInterval * 1000) {
                targetBrightness = config.store.blDimLevel;
                state = FADING;
                lastFadeStep = now;
            }
            break;

        case FADING:
            if (now - lastFadeStep < FADE_PERIOD) break;
            lastFadeStep = now;

            if (currentBrightness > targetBrightness) {

                if (currentBrightness <= targetBrightness + FADE_STEP) {
                    currentBrightness = targetBrightness;
                } else {
                    currentBrightness -= FADE_STEP;
                }

                // Hardware only (do not overwrite the user's brightness setting).
                config.setBrightnessRaw(currentBrightness);

            } else {
                state = DIMMED;
            }
            break;

        case DIMMED:
            break;
    }
}

void BacklightPlugin::restoreNow() {
  if (!brightnessCaptured) {
    normalBrightness  = config.store.brightness;
    currentBrightness = normalBrightness;
    targetBrightness  = normalBrightness;
    brightnessCaptured = true;
  }

  currentBrightness = alsCapPct(normalBrightness);
  targetBrightness  = normalBrightness;
  config.setBrightnessRaw(currentBrightness);

  lastActivity = millis();
  lastFadeStep = millis();
  state = WAIT;
}

void BacklightPlugin::on_setup() {
#if defined(BH1750_ENABLE) && (BH1750_ENABLE != 0)
    // Share the same I2C pins as the MAX17048 battery gauge (ProS3: GPIO8/9).
    // Safe even if battery init already called Wire.begin() with the same pins.
    #if defined(BATTERY_SDA) && defined(BATTERY_SCL)
      Wire.begin(BATTERY_SDA, BATTERY_SCL);
    #else
      Wire.begin();
    #endif
    // Power on + reset
    const bool ok1 = bhWrite1(0x01);
    const bool ok2 = bhWrite1(0x07);
    // Continuous H-Resolution mode (1 lx, 120ms typical)
    const bool ok3 = bhWrite1(0x10);
    bh1750Ready = ok1 && ok2 && ok3;
#if BH1750_DIAG_LOG
    Serial.printf("[BH1750] init addr=0x%02X ok=%d\n", (unsigned)BH1750_I2C_ADDR, (int)bh1750Ready);
    if (!bh1750Ready) {
        Serial.println("[BH1750] init failed (check wiring, addr strap, and I2C pins)");
    }
#endif
#endif
}

void BacklightPlugin::on_ticker() {
    tick();
}

void BacklightPlugin::on_start_play() {
    wake();
}

void BacklightPlugin::on_stop_play() {
    wake();
}

void BacklightPlugin::on_track_change() {
    // wake();
}

void BacklightPlugin::on_btn_click(controlEvt_e& btnid) {
    wake();
}

void BacklightPlugin::on_display_player() {
    wake();
}

#endif
