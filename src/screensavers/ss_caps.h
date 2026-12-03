#pragma once
#include "../core/options.h"

// Which boards run the animated screensavers (Game of Life / Fluid) in addition to the clock.
// They draw into a PSRAM RGB565 frame and push it through the generic Adafruit_SPITFT path
// (dsp.setAddrWindow + writePixels), so any panel that path works on can use them:
//   ILI9341 320x240 (ProS3)       - original target
//   ST7789  240x240 (April's Pirate Audio HAT, GRAM offsets handled by the driver per rotation)
// Override with -DSS_ANIMATED_ENABLED=0/1.
#ifndef SS_ANIMATED_ENABLED
  #if defined(BOARD_HAS_PSRAM) && (DSP_MODEL == DSP_ILI9341 || DSP_MODEL == DSP_ST7789_240)
    #define SS_ANIMATED_ENABLED 1
  #else
    #define SS_ANIMATED_ENABLED 0
  #endif
#endif
