#pragma once
#include <stdint.h>

// FeatherS3 / ProS3 LDO2 (3V3_AUX / 3V3_2) helpers.
// April: LDO2 powers the Node (3V3_2), the vertical STEMMA QT 3V3, and the onboard
// NeoPixel. Once Cain wires the 5 V boost SHDN to 3V3_2 (4.7 k pulldown to GND), it
// also enables the boost. LDO2 is ON for the whole Feather awake period (audio
// included) and is driven LOW and pad-held in doSleep / doSleepW. The only other
// off period is a deliberate nodeflash power-cycle (Node reset / download mode).
// It is not cut when BT is idle.

bool ldo2_available();
bool ldo2_isOn();
void ldo2_initOn();          // pinMode + HIGH; safe to call more than once (including from a constructor)
void ldo2_initOff();         // pinMode + LOW
void ldo2_set(bool on);
void ldo2_powerCycle(uint32_t offMs, uint32_t onSettleMs);
// Sleep only: drive LOW and gpio_hold so GPIO39 stays off through deep sleep (not an RTC pin).
void ldo2_holdOffForSleep();
// Wait until AMP_EN_AFTER_BOOST_MS after LDO2 rose (boost soft-start once SHDN is on 3V3_2).
void ldo2_waitBoostSettle();
