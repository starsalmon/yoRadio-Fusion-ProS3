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
// Height (px) of the band while it is shown or being erased; 0 if none.
int  screensaver_np_bandHeight();
// After overlay ends, fluid should OR these strip bits for one blit to repaint without ghosting.
void screensaver_np_healStrips(uint8_t* stripMask, int stripCount);
// Composite a bottom band into an RGB565 frame and mark affected blit strips dirty.
void screensaver_np_paintFb(uint16_t* fb, int w, int h, uint8_t* stripMask);
// Clock screensaver: draw the band directly on the panel (shared SPI bus, short transaction).
void screensaver_np_drawClockBand();
void screensaver_np_tick();

// Brief mode-name popup after a MODE triple-tap. Same bottom-band look as the
// now-playing overlay, but a separate lifetime so leave()/reset() does not
// cancel it, and so it can also show on the player page.
enum : int { SS_TOAST_OFF = 0, SS_TOAST_CLOCK = 1, SS_TOAST_GOL = 2, SS_TOAST_FLUID = 3 };
void ss_toast_show(int mode);          // display task only
void ss_toast_tick();
bool ss_toast_isActive();
bool ss_toast_needsFrame();            // active, or one frame still needed to erase
int  ss_toast_bandHeight();
// Composite into an RGB565 frame (fluid / GoL) and mark dirty blit strips.
void ss_toast_paintFb(uint16_t* fb, int w, int h, uint8_t* stripMask);
void ss_toast_healStrips(uint8_t* stripMask, int stripCount);
// Clock saver or player page: draw (or erase) directly on the panel, bus-locked.
void ss_toast_drawPanel(bool onPlayer = false);
// True once after the popup expires, for the player page to restore its footer.
bool ss_toast_consumePlayerHeal();
