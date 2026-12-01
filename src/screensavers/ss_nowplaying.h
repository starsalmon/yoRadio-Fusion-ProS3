#pragma once
#include <stdint.h>

// Song-info overlay while the visual screensaver is on screen (clock / fluid / GoL).
// Wired from metadata change hooks; does not show on screensaver enter (only real updates).

void screensaver_np_reset();
// Seed the current title signature without showing a band (call after enter, once leave()'s reset has run).
void screensaver_np_onEnter();
void screensaver_np_onMetadata();
bool screensaver_np_isActive();
// True while the band is visible or the next frame must erase it (fluid partial blit).
bool screensaver_np_needsFrame();
// After overlay ends, fluid should OR these strip bits for one blit to repaint without ghosting.
void screensaver_np_healStrips(uint8_t* stripMask, int stripCount);
// Composite a bottom band into an RGB565 frame and mark affected blit strips dirty.
void screensaver_np_paintFb(uint16_t* fb, int w, int h, uint8_t* stripMask);
// Clock screensaver: draw the band directly on the panel (shared SPI bus, short transaction).
void screensaver_np_drawClockBand();
void screensaver_np_tick();
