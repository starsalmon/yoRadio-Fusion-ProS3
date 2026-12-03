#pragma once
#include <stdint.h>

// FeatherS3 / ProS3 LDO2 (3V3_AUX / 3V3_2) helpers.
// April: LDO2 powers the Node (3V3_2), the vertical STEMMA QT 3V3, and the onboard NeoPixel.
// It is OFF by default and only enabled while the BT companion is needed (RX or TX) or during
// nodeflash. doSleep / doSleepW also drive it LOW.
// A power-cycle is the Node reset / download-mode entry (EN is not wired).

bool ldo2_available();
bool ldo2_isOn();
void ldo2_initOn();          // pinMode + HIGH; safe to call more than once (including from a constructor)
void ldo2_initOff();         // pinMode + LOW; April boot default
void ldo2_set(bool on);
void ldo2_powerCycle(uint32_t offMs, uint32_t onSettleMs);
