#include "ldo2ctrl.h"
#include "options.h"
#include <Arduino.h>
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rom/ets_sys.h"

#if defined(LDO2_ENABLE) && (LDO2_ENABLE != 255)
static bool s_ldo2On = false;
static uint32_t s_ldo2OnMs = 0;
#endif

bool ldo2_available() {
#if defined(LDO2_ENABLE) && (LDO2_ENABLE != 255)
  return true;
#else
  return false;
#endif
}

bool ldo2_isOn() {
#if defined(LDO2_ENABLE) && (LDO2_ENABLE != 255)
  return s_ldo2On;
#else
  return false;
#endif
}

void ldo2_set(bool on) {
#if defined(LDO2_ENABLE) && (LDO2_ENABLE != 255)
  gpio_hold_dis((gpio_num_t)LDO2_ENABLE);
  pinMode(LDO2_ENABLE, OUTPUT);
  digitalWrite(LDO2_ENABLE, on ? HIGH : LOW);
  s_ldo2On = on;
  if (on) s_ldo2OnMs = millis();
#else
  (void)on;
#endif
}

void ldo2_initOn() {
  if (!ldo2_available()) return;
  ldo2_set(true);
}

void ldo2_initOff() {
  if (!ldo2_available()) return;
  ldo2_set(false);
}

static void ldo2_delayMs(uint32_t ms) {
  if (!ms) return;
  if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) {
    vTaskDelay(pdMS_TO_TICKS(ms));
  } else {
    ets_delay_us(ms * 1000UL);
  }
}

void ldo2_powerCycle(uint32_t offMs, uint32_t onSettleMs) {
  if (!ldo2_available()) return;
  ldo2_set(false);
  ldo2_delayMs(offMs ? offMs : 120);
  ldo2_set(true);
  ldo2_delayMs(onSettleMs ? onSettleMs : 250);
}

void ldo2_holdOffForSleep() {
#if defined(LDO2_ENABLE) && (LDO2_ENABLE != 255)
  gpio_hold_dis((gpio_num_t)LDO2_ENABLE);
  pinMode(LDO2_ENABLE, OUTPUT);
  digitalWrite(LDO2_ENABLE, LOW);
  s_ldo2On = false;
  // GPIO39 is not RTC; ESP32-S3 can still latch a digital pad through deep sleep
  // when gpio_hold_en is paired with gpio_deep_sleep_hold_en (already used for AMP_EN).
  gpio_hold_en((gpio_num_t)LDO2_ENABLE);
  gpio_deep_sleep_hold_en();
#endif
}

void ldo2_waitBoostSettle() {
#if defined(LDO2_ENABLE) && (LDO2_ENABLE != 255)
  if (!s_ldo2On) ldo2_set(true);
#ifndef AMP_EN_AFTER_BOOST_MS
  const uint32_t need = 50;
#else
  const uint32_t need = (uint32_t)AMP_EN_AFTER_BOOST_MS;
#endif
  if (!need) return;
  const uint32_t elapsed = (uint32_t)(millis() - s_ldo2OnMs);
  if (elapsed < need) ldo2_delayMs(need - elapsed);
#endif
}
