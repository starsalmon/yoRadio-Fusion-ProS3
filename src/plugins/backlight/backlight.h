#ifndef BACKLIGHT_PLUGIN_H
#define BACKLIGHT_PLUGIN_H

#include "../../pluginsManager/pluginsManager.h"
#include "../../core/options.h"   // ALS_ANALOG_ENABLE (board header via myoptions.h) before the guarded declaration below

class BacklightPlugin : public Plugin {
  public:
    BacklightPlugin();

    void on_setup() override;
    void on_ticker() override;
    void on_start_play() override;
    void on_stop_play() override;
    void on_track_change() override;
    void on_display_player() override;
    void on_btn_click(controlEvt_e& btnid) override;

    bool isDimmed() const;
    bool isFading() const;
    void wake();
    void notifyActivity(); // <<< ÚJ
    void activity();
    void setUserBrightness(uint8_t pct, bool save = true);
    void restoreNow();
    bool justWoke() const;
    uint8_t getCurrentBrightnessPct() const { return currentBrightness; }
    uint16_t getAlsLux_x10() const { return bh1750Lux_x10; }
    bool isAlsReady() const { return bh1750Ready; }

  private:
    void tick();
#if defined(ALS_ANALOG_ENABLE) && (ALS_ANALOG_ENABLE != 0)
    void alsAnalogTick();
#endif

    uint32_t      lastActivity = 0;
    uint32_t      lastFadeStep = 0;
    uint32_t      lastUiWakeMs = 0;
    uint8_t       currentBrightness = 0;
    uint8_t       targetBrightness = 0;
    uint8_t       normalBrightness = 0;
    bool          brightnessCaptured = false;
    displayMode_e lastMode = PLAYER;

    // Optional ambient-light auto brightness (BH1750 over I2C).
    bool          bh1750Ready = false;
    uint16_t      bh1750Lux_x10 = 0; // lux * 10 (smoothed)
    uint8_t       bhTargetBrightness = 0;

    enum State { WAIT, FADING, DIMMED };

    State state = WAIT;
};

void backlightPluginInit();

#if defined(ALS_ANALOG_ENABLE) && (ALS_ANALOG_ENABLE != 0)
// Analog ALS (April's FeatherS3[D] ALS-PT19, IO4). Ceiling = ambient brightness limit in % (100 = none).
uint8_t  backlightAlsCeilingPct();
uint16_t backlightAlsRawMv();     // last unsmoothed reading, mV (0 before the first sample)
uint16_t backlightAlsSmoothMv();  // EMA-smoothed reading, mV
#endif
extern BacklightPlugin backlightPlugin;


#endif
