#include "orient.h"
// Modified ("vol_step")
#include "Arduino.h"
#include "options.h"
#include "config.h"
#include "controls.h"

#include "player.h"
#include "display.h"
#include "network.h"
#include "netserver.h"
#include "bt_companion.h"
#include "driver/rtc_io.h"
#include "../pluginsManager/pluginsManager.h"
#include "timing.h"

// Run control polling (buttons/encoders/IR/touch) on a separate core so
// Audio::loop() stalls on core 1 don't make input feel unresponsive.
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

long encOldPosition  = 0;
long enc2OldPosition  = 0;
int lpId = -1;

#if defined(APRIL_A_HOLD_SLEEP) && APRIL_A_HOLD_SLEEP
// Hold-A-to-sleep state (April). s_aSleepArmed is decided at long-press start: only on the player
// (or screensaver) screens, so hold-to-repeat still works for volume / list scrolling elsewhere.
static bool     s_aSleepArmed = false;
static uint32_t s_aHoldStartMs = 0;
static int      s_evtPhys = -1;  // physical button index for the event being handled
// After an ext1 button wake, ignore the press that woke the chip (otherwise A = volume step,
// Y = mode, etc. on release).
static uint32_t s_wakeSwallowUntil = 0;
#endif

uint32_t wakeCheckUntil = 0;
bool     waitingForWakeIr = false;

#if DSP_MODEL==DSP_DUMMY
#define DUMMYDISPLAY
#endif

#define ISPUSHBUTTONS BTN_LEFT!=255 || BTN_CENTER!=255 || BTN_RIGHT!=255 || ENC_BTNB!=255 || BTN_UP!=255 || BTN_DOWN!=255 || ENC2_BTNB!=255 || BTN_MODE!=255
#if ISPUSHBUTTONS
#include "../OneButton/OneButton.h"
OneButton button[] {{BTN_LEFT, true, BTN_INTERNALPULLUP}, {BTN_CENTER, true, BTN_INTERNALPULLUP}, {BTN_RIGHT, true, BTN_INTERNALPULLUP}, {ENC_BTNB, true, ENC_INTERNALPULLUP}, {BTN_UP, true, BTN_INTERNALPULLUP}, {BTN_DOWN, true, BTN_INTERNALPULLUP}, {ENC2_BTNB, true, ENC2_INTERNALPULLUP}, {BTN_MODE, true, BTN_INTERNALPULLUP}};
constexpr uint8_t nrOfButtons = sizeof(button) / sizeof(button[0]);
#endif

// ---- Controls task (optional, DISABLED by default) ----
// Default behavior (recommended for audio stability) is to poll controls on every
// Arduino `loop()` via `loopControls()` (the original behavior).
//
// To enable the extra controls polling task, add to `myoptions.h`:
//   #define CONTROLS_TASK_ENABLE 1
//
// To force-disable (even if enabled elsewhere):
//   #define CONTROLS_TASK_DISABLE 1
#ifdef CONTROLS_TASK_DISABLE
  #undef CONTROLS_TASK_ENABLE
  #define CONTROLS_TASK_ENABLE 0
#endif
#ifndef CONTROLS_TASK_ENABLE
  #define CONTROLS_TASK_ENABLE 0
#endif

#ifndef CONTROLS_TASK_CORE_ID
  // Keep controls polling off the audio core so it can't steal time from AAC decode.
  // Display is already on core 0 (DspTask), and button polling is very light.
  #define CONTROLS_TASK_CORE_ID 0
#endif

#ifndef CONTROLS_TASK_PRIORITY
  // Lower than the Arduino loop task; audio stability comes first.
  #define CONTROLS_TASK_PRIORITY 1
#endif

#ifndef CONTROLS_TASK_PERIOD_MS
  // Lower tick rate reduces any chance of interfering with display timing.
  #define CONTROLS_TASK_PERIOD_MS 10
#endif

static TaskHandle_t s_controlsTaskHandle = nullptr;

enum : uint8_t { CE_CLICK=1, CE_DBL=2, CE_LP_START=3, CE_LP_STOP=4, CE_LP_DURING=5, CE_MULTI=6 };
struct controls_evt_t { uint8_t type; int8_t id; int8_t phys; };
static QueueHandle_t s_controlsEvtQ = nullptr;
// Set when a MODE button event is queued. Lets long blocking work in loop() (podcast
// indexing wait) notice a MODE press without touching/reordering the event queue.
static volatile bool s_modePressPending = false;

bool controls_takeModePress(){
  const bool v = s_modePressPending;
  s_modePressPending = false;
  return v;
}

static inline void controlsEvtSend(uint8_t type, int id, int phys = -1){
#if defined(APRIL_A_HOLD_SLEEP) && APRIL_A_HOLD_SLEEP
  if (s_wakeSwallowUntil && (int32_t)(millis() - s_wakeSwallowUntil) < 0 &&
      type != CE_LP_STOP && type != CE_LP_DURING) return;
#endif
  // If the controls task/queue isn't enabled, fall back to original behavior:
  // execute handlers immediately in the current context (Arduino loop).
  if (!s_controlsEvtQ) {
#if defined(APRIL_A_HOLD_SLEEP) && APRIL_A_HOLD_SLEEP
    s_evtPhys = phys;
#endif
    switch (type) {
      case CE_CLICK:     onBtnClick(id); break;
      case CE_DBL:       onBtnDoubleClick(id); break;
      case CE_MULTI:     onBtnMultiClick(id); break;
      case CE_LP_START:  onBtnLongPressStart(id); break;
      case CE_LP_STOP:   onBtnLongPressStop(id); break;
      case CE_LP_DURING: onBtnDuringLongPress(id); break;
      default: break;
    }
    return;
  }
  controls_evt_t e;
  e.type = type;
  e.id = (int8_t)id;
  e.phys = (int8_t)phys;
  // New presses only (click, double, hold start); not the repeating DURING events of a
  // hold that may have started the mode switch itself.
  if (id == EVT_BTNMODE && (type == CE_CLICK || type == CE_DBL || type == CE_MULTI || type == CE_LP_START)) s_modePressPending = true;
  (void)xQueueSend(s_controlsEvtQ, &e, 0);
}

static void pollButtonsTick(){
#if ISPUSHBUTTONS
  for (unsigned i = 0; i < nrOfButtons; i++) {
    if ((i == 0 && BTN_LEFT == 255) || (i == 1 && BTN_CENTER == 255) || (i == 2 && BTN_RIGHT == 255) || (i == 3 && ENC_BTNB == 255) || (i == 4 && BTN_UP == 255) || (i == 5 && BTN_DOWN == 255) || (i == 6 && ENC2_BTNB == 255) || (i == 7 && BTN_MODE == 255)) continue;
    button[i].tick();
    if (lpId >= 0) {
      controlsEvtSend(CE_LP_DURING, lpId);
    }
  }
#endif
}

static void controlsTaskFn(void*){
  Serial.printf("##[BOOT]#\tcontrols.task.core\t%u\n", (unsigned)xPortGetCoreID());
  for(;;){
    pollButtonsTick();
    vTaskDelay(pdMS_TO_TICKS(CONTROLS_TASK_PERIOD_MS));
  }
}

bool controlsTaskRunning(){
  return s_controlsTaskHandle != nullptr;
}

bool startControlsTask(){
#if defined(CONTROLS_TASK_ENABLE) && (CONTROLS_TASK_ENABLE==1)
  if (!s_controlsEvtQ) {
    s_controlsEvtQ = xQueueCreate(16, sizeof(controls_evt_t));
  }
  if (s_controlsTaskHandle) return true;
  BaseType_t ok = xTaskCreatePinnedToCore(
    controlsTaskFn,
    "ControlsTask",
    1024 * 4,
    nullptr,
    CONTROLS_TASK_PRIORITY,
    &s_controlsTaskHandle,
    CONTROLS_TASK_CORE_ID
  );
  if (ok != pdPASS) {
    s_controlsTaskHandle = nullptr;
    Serial.println("##[BOOT]#\tcontrols.task\tFAILED");
    return false;
  }
  return true;
#else
  return false;
#endif
}

void processControlsEvents(){
  if (!s_controlsEvtQ) return;
  controls_evt_t e;
  while (xQueueReceive(s_controlsEvtQ, &e, 0) == pdTRUE) {
    switch (e.type) {
      case CE_CLICK:    onBtnClick((int)e.id); break;
      case CE_DBL:      onBtnDoubleClick((int)e.id); break;
      case CE_MULTI:    onBtnMultiClick((int)e.id); break;
      case CE_LP_START:
#if defined(APRIL_A_HOLD_SLEEP) && APRIL_A_HOLD_SLEEP
        s_evtPhys = (int)e.phys;
#endif
        onBtnLongPressStart((int)e.id); break;
      case CE_LP_STOP:
#if defined(APRIL_A_HOLD_SLEEP) && APRIL_A_HOLD_SLEEP
        s_evtPhys = (int)e.phys;
#endif
        onBtnLongPressStop((int)e.id); break;
      case CE_LP_DURING:onBtnDuringLongPress((int)e.id); break;
      default: break;
    }
  }
}

#if ENC_HALFQUARD==false
#define ENCODER_STEPS 4
#elif ENC_HALFQUARD==true
#define ENCODER_STEPS 2
#elif ENC_HALFQUARD==255
#define ENCODER_STEPS 1
#endif
#if ENC2_HALFQUARD==false
#define ENCODER2_STEPS 4
#elif ENC2_HALFQUARD==true
#define ENCODER2_STEPS 2
#elif ENC2_HALFQUARD==255
#define ENCODER2_STEPS 1
#endif

#if (ENC_BTNL!=255 && ENC_BTNR!=255) || (ENC2_BTNL!=255 && ENC2_BTNR!=255)
  #include "../yoEncoder/yoEncoder.h"
  #if (ENC_BTNL!=255 && ENC_BTNR!=255)
    yoEncoder encoder = yoEncoder(ENC_BTNL, ENC_BTNR, ENCODER_STEPS, ENC_INTERNALPULLUP);
  #endif
  #if (ENC2_BTNL!=255 && ENC2_BTNR!=255)
    yoEncoder encoder2 = yoEncoder(ENC2_BTNL, ENC2_BTNR, ENCODER2_STEPS, ENC2_INTERNALPULLUP);
  #endif
#endif

#if (TS_MODEL!=TS_MODEL_UNDEFINED) && (DSP_MODEL!=DSP_DUMMY)
  #include "touchscreen.h"
  TouchScreen touchscreen;
#endif

#if IR_PIN!=255
#include <assert.h>

#include "../IRremoteESP8266/IRrecv.h"
#include "../IRremoteESP8266/IRremoteESP8266.h"
#include "../IRremoteESP8266/IRac.h"
#include "../IRremoteESP8266/IRtext.h"
#include "../IRremoteESP8266/IRutils.h"
uint8_t irVolRepeat = 0;
//const uint16_t kCaptureBufferSize = 1024;
const uint16_t kMinUnknownSize = 12;
#define LEGACY_TIMING_INFO false

IRrecv irrecv(IR_PIN, IR_BUFSIZE, IR_TIMEOUT, true);
decode_results irResults;
#endif

#if ENC_BTNL!=255
void IRAM_ATTR readEncoderISR()
{
  if((SDC_CS==255 && display.mode()==LOST) || display.mode()==UPDATING) return;
  encoder.readEncoder_ISR();
}
#endif
#if ENC2_BTNL!=255
void IRAM_ATTR readEncoder2ISR()
{
  if((SDC_CS==255 && display.mode()==LOST) || display.mode()==UPDATING) return;
  encoder2.readEncoder_ISR();
}
#endif

void initControls() {
  #if defined(IR_WAKE_DIAG_LOG) && IR_WAKE_DIAG_LOG
    Serial.printf("Wake cause: %d\n", esp_sleep_get_wakeup_cause());
  #endif
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1) {
    #if defined(IR_WAKE_DIAG_LOG) && IR_WAKE_DIAG_LOG
      Serial.println("Wake from button/IR");
    #endif
    waitingForWakeIr = true;
    wakeCheckUntil = millis() + 600;
#if defined(APRIL_A_HOLD_SLEEP) && APRIL_A_HOLD_SLEEP
    s_wakeSwallowUntil = millis() + 1500;
#endif
  }

#if ENC_BTNL!=255
  encoder.begin();
  encoder.setup(readEncoderISR);
  encoder.setBoundaries(0, 254, true);
  encoder.setAcceleration(config.store.encacc);
#endif
#if ENC2_BTNL!=255
  encoder2.begin();
  encoder2.setup(readEncoder2ISR);
  encoder2.setBoundaries(0, 254, true);
  encoder2.setAcceleration(config.store.encacc);
#endif

#if ISPUSHBUTTONS
  for (int i = 0; i < nrOfButtons; i++)
  {
    if ((i == 0 && BTN_LEFT == 255) || (i == 1 && BTN_CENTER == 255) || (i == 2 && BTN_RIGHT == 255) || (i == 3 && ENC_BTNB == 255) || (i == 4 && BTN_UP == 255) || (i == 5 && BTN_DOWN == 255) || (i == 6 && ENC2_BTNB == 255) || (i == 7 && BTN_MODE == 255)) continue;
    button[i].attachClick([](void* p) {
      controlsEvtSend(CE_CLICK, orient_remapButton((int)p));
    }, (void*)i);
    button[i].attachDoubleClick([](void* p) {
      controlsEvtSend(CE_DBL, orient_remapButton((int)p));
    }, (void*)i);
    button[i].attachLongPressStart([](void* p) {
      const int phys = (int)p;
      controlsEvtSend(CE_LP_START, orient_remapButton(phys), phys);
    }, (void*)i);
    button[i].attachLongPressStop([](void* p) {
      const int phys = (int)p;
      controlsEvtSend(CE_LP_STOP, orient_remapButton(phys), phys);
    }, (void*)i);
    button[i].setClickTicks(BTN_CLICK_TICKS);
    button[i].setPressTicks(BTN_PRESS_TICKS);
#if defined(ORIENT_REMAP_BUTTONS) && ORIENT_REMAP_BUTTONS
    // Auto-rotating panel (April's speaker): the MODE role moves between the four physical buttons
    // with the screen, and any button can be a hold-to-repeat volume/scroll key. So keep the normal
    // hold time on all of them (MODE deep sleep is disabled there anyway) and let a triple-tap on
    // whichever physical button currently holds the MODE role cycle the screensaver.
    button[i].attachMultiClick([](void* p) {
      const int pi = (int)p;
      if (button[pi].getNumberClicks() == 3) {
        const int role = orient_remapButton(pi);
        if (role == EVT_BTNMODE) controlsEvtSend(CE_MULTI, EVT_BTNMODE);
      }
    }, (void*)i);
#else
    if (i == EVT_BTNMODE) {
      // setPressTicks is this OneButton's millisecond setter (there is no setPressMs).
      // Apply the longer hold only to MODE so encoder long-press is unchanged.
      button[i].setPressTicks(MODE_BUTTON_SLEEP_MS);
      button[i].attachMultiClick([](void* p) {
        // attachMultiClick also fires for 4+ clicks; only a triple cycles the saver.
        if (button[EVT_BTNMODE].getNumberClicks() == 3) {
          controlsEvtSend(CE_MULTI, EVT_BTNMODE);
        }
        (void)p;
      }, (void*)i);
    }
#endif
  }
#endif
#if (TS_MODEL!=TS_MODEL_UNDEFINED) && (DSP_MODEL!=DSP_DUMMY)
  touchscreen.init(display.width(), display.height());
#endif
#if IR_PIN!=255
  pinMode(IR_PIN, INPUT);
  assert(irutils::lowLevelSanityCheck() == 0);
#if DECODE_HASH
  irrecv.setUnknownThreshold(kMinUnknownSize);
#endif  // DECODE_HASH
  irrecv.setTolerance(config.store.irtlp);
  irrecv.enableIRIn();
#endif // IR_PIN!=255
}

void loopControls() {
  if(display.mode()==UPDATING || display.mode()==SDCHANGE) return;
  if(SDC_CS==255 && display.mode()==LOST) return;
  if(ctrls_on_loop) ctrls_on_loop();
#if ENC_BTNL!=255
  encoder1Loop();
#endif
#if ENC2_BTNL!=255
  encoder2Loop();
#endif
#if ISPUSHBUTTONS
  if (!controlsTaskRunning()) {
    pollButtonsTick();
  }
#endif
#if IR_PIN!=255
  irLoop();
#endif
#if (TS_MODEL!=TS_MODEL_UNDEFINED) && (DSP_MODEL!=DSP_DUMMY)
  if (network.status == CONNECTED || network.status==SDREADY || config.getMode() == PM_SDCARD) touchscreen.loop();
#endif
}
#if ENC_BTNL!=255 || ENC2_BTNL!=255
void encodersLoop(yoEncoder *enc, bool first){
  if (network.status != CONNECTED && network.status!=SDREADY && config.getMode() != PM_SDCARD) return;
  if(display.mode()==LOST) return;
  int8_t encoderDelta = enc->encoderChanged();
  if (encoderDelta!=0)
  {
    uint8_t encBtnState = digitalRead(first?ENC_BTNB:ENC2_BTNB);
#   if defined(DUMMYDISPLAY) && !defined(USE_NEXTION)
    first = first?(first && encBtnState):(!encBtnState);
    if(first){
      int nv = config.store.volume+encoderDelta;
      if(nv<0) nv=0;
      if(nv>254) nv=254;
      player.setVol((uint8_t)nv);  
    }else{
      if(encoderDelta > 0) player.next(); else player.prev();
    }
#   else
    if(first){
      controlsEvent(encoderDelta > 0, encoderDelta);
    }else{
      if (encBtnState == HIGH && display.mode() == PLAYER) {
        if(config.store.skipPlaylistUpDown){
          if(encoderDelta > 0) player.next(); else player.prev();
          return;
        }
        display.putRequest(NEWMODE, STATIONS);
        return; // removed blocking wait
      }
      controlsEvent(encoderDelta > 0, encoderDelta);
    }
#   endif
  }
}
#endif

#if ENC_BTNL!=255
void encoder1Loop() {
  encodersLoop(&encoder, true);
}
#endif

#if ENC2_BTNL!=255
void encoder2Loop() {
  encodersLoop(&encoder2, false);
}
#endif

#if IR_PIN != 255
void irBlink() {
    if (REAL_LEDBUILTIN == 255) return;
    if (player.status() == STOPPED) {
        for (uint8_t i = 0; i < 7; i++) {
            digitalWrite(REAL_LEDBUILTIN, !digitalRead(REAL_LEDBUILTIN));
            delay(100);
        }
    }
}

void irNumber(uint8_t num) {
    uint16_t s;
    if (display.numOfNextStation == 0 && num == 0) return;
    display.putRequest(NEWMODE, NUMBERS);
    if (display.numOfNextStation > UINT16_MAX / 10) return;
    s = display.numOfNextStation * 10 + num;
    if (s > config.playlistLength()) return;
    display.numOfNextStation = s;
    display.putRequest(NEXTSTATION, s);
}

void irBackspace() {
    uint16_t s = display.numOfNextStation;
    if (s == 0) {
        display.putRequest(NEWMODE, PLAYER);
        return;
    }
    s = s / 10;
    display.numOfNextStation = s;
    display.putRequest(NEWMODE, NUMBERS);
    if (s > 0) {
        display.putRequest(NEXTSTATION, s);
    } else {
        display.putRequest(NEXTSTATION, 0);
    }
}
/*----- IR wake-up: called from setup(); if not a POWER code, go back to sleep. -----*/
void irWakeup() {
    auto wake = esp_sleep_get_wakeup_cause();
    if (wake == ESP_SLEEP_WAKEUP_EXT1) {
        uint64_t mask = esp_sleep_get_ext1_wakeup_status();
        if (mask & (1ULL << IR_PIN)) {
          #if defined(IR_WAKE_DIAG_LOG) && IR_WAKE_DIAG_LOG
            Serial.println("IR wake: waiting for POWER code");
          #endif
            rtc_gpio_deinit((gpio_num_t)IR_PIN); // RTC to GPIO
            pinMode(IR_PIN, INPUT);
            irrecv.enableIRIn();
            bool          valid = false;
            unsigned long start = millis();
            unsigned long timeout = 800; // initial window
            while (millis() - start < timeout) {
                if (irrecv.decode(&irResults)) {
                    uint32_t code = irResults.value;
                    // repeat -> extend timeout window only
                    if (code == 0xFFFFFFFF) {
                        timeout = 800;
                        irrecv.resume();
                        continue;
                    }
                    // only evaluate real codes (non-repeat)
                    if (isIrPowerCode(code)) {
                      #if defined(IR_WAKE_DIAG_LOG) && IR_WAKE_DIAG_LOG
                        Serial.printf("POWER: 0x%X\n", (unsigned)code);
                      #endif
                        valid = true;
                        break;
                    } else {
                      #if defined(IR_WAKE_DIAG_LOG) && IR_WAKE_DIAG_LOG
                        Serial.printf("Not POWER: 0x%X\n", (unsigned)code);
                      #endif
                    }
                }
            }
            if (!valid) {
              #if defined(IR_WAKE_DIAG_LOG) && IR_WAKE_DIAG_LOG
                Serial.println("No POWER: sleeping again");
              #endif
                Serial.flush();
                delay(20);
                config.doSleepW();
            }
          #if defined(IR_WAKE_DIAG_LOG) && IR_WAKE_DIAG_LOG
            Serial.println("POWER: starting up");
          #endif
        }
    }
}

/*----- Compare against the stored POWER codes -----*/
bool isIrPowerCode(uint32_t code) {
    for (int i = 0; i < 3; i++) {
      #if defined(IR_WAKE_DIAG_LOG) && IR_WAKE_DIAG_LOG
        Serial.printf("Stored[%d]: 0x%08X\n", i, (unsigned)(uint32_t)config.ircodes.irVals[IR_POWER][i]);
      #endif
        if (config.ircodes.irVals[IR_POWER][i] == code) { return true; }
    }
    return false;
}

void irLoop() {
    if (irrecv.decode(&irResults)) {
        if (irResults.value < 256) { return; }
        if (netserver.irRecordEnable) {
            IRCommand ircmd;
            while (xQueueReceive(irQueue, &ircmd, 0)) {
                if (ircmd.hasBtnId) {
                    config.irBtnId = ircmd.irBtnId;
                  #if defined(IR_RECORD_DIAG_LOG) && IR_RECORD_DIAG_LOG
                    Serial.printf("irLoop: update config.irBtnId=%d\n", config.irBtnId);
                  #endif
                }
                if (ircmd.hasBank) {
                    config.irBankId = ircmd.irBankId;
                  #if defined(IR_RECORD_DIAG_LOG) && IR_RECORD_DIAG_LOG
                    Serial.printf("irLoop: update config.irBankId=%d\n", config.irBankId);
                  #endif
                }
            }
          #if defined(IR_RECORD_DIAG_LOG) && IR_RECORD_DIAG_LOG
            Serial.print(resultToHumanReadableBasic(&irResults));
            Serial.println("-------------------------------");
          #endif
            config.ircodes.irVals[config.irBtnId][config.irBankId] = irResults.value;
            // Serial.printf("irLoop run on core: %d\n", xPortGetCoreID());
          #if defined(IR_RECORD_DIAG_LOG) && IR_RECORD_DIAG_LOG
            Serial.printf("irLoop: value=%08llX btnId=%d bankId=%d\n\n", irResults.value, config.irBtnId, config.irBankId);
          #endif
            netserver.irToWs(typeToString(irResults.decode_type, irResults.repeat).c_str(), irResults.value);
            return;
        }
        // if (!irResults.repeat /* && irResults.command!=0*/) { irVolRepeat = 0; }
        if (irResults.repeat) {
            switch (irVolRepeat) {
                case 1: controlsEvent(display.mode() == STATIONS ? false : true); break;

                case 2: controlsEvent(display.mode() == STATIONS ? true : false); break;
            }
        } else {
            irVolRepeat = 0;
        }
        for (int target = 0; target < 19; target++) {
            for (int j = 0; j < 3; j++) {
                // Serial.printf("Comparing with target %d, slot %d: 0x%08lX == 0x%08lX\n", target, j, (uint32_t)config.ircodes.irVals[target][j], (uint32_t)irResults.value);
                if (config.ircodes.irVals[target][j] == irResults.value) {
                    if (network.status != CONNECTED && network.status != SDREADY && target != IR_MODE) return;
                    if (target != IR_MODE && display.mode() == LOST) return;
                    if (display.mode() == SCREENSAVER || display.mode() == SCREENBLANK) {
                        display.putRequest(NEWMODE, PLAYER);
                        return;
                    }
                    switch (target) {
                        case IR_POWER: {
                          #if defined(IR_WAKE_DIAG_LOG) && IR_WAKE_DIAG_LOG
                            Serial.println("IR POWER -> sleep");
                          #endif
                            // Enter deep sleep immediately. Only switching the UI to SLEEPING can
                            // leave the device half-alive (audio task running, controls gated).
                            display.putRequest(NEWMODE, SLEEPING);
                            delay(40);
                            Serial.flush();
                            config.doSleepW();
                            break;
                        }
                        case IR_PLAY_STOP: {
                            irBlink();
                            if (display.mode() == NUMBERS) {
                                display.putRequest(NEWMODE, PLAYER);
                                player.sendCommand({PR_PLAY, display.numOfNextStation});
                                display.numOfNextStation = 0;
                                break;
                            }
                            onBtnClick(1);
                            break;
                        }
                        case IR_BACK: {
                            if (display.mode() == STATIONS) display.putRequest(NEWMODE, PLAYER);
                            if (display.mode() == NUMBERS) irBackspace();
                            break;
                        }
                        case IR_PREV: {
                            if (display.mode() == STATIONS) {
                                controlsEvent(true);
                                break;
                            } else {
                                player.prev();
                            }
                            break;
                        }
                        case IR_NEXT: {
                            if (display.mode() == STATIONS) {
                                controlsEvent(false);
                                break;
                            } else {
                                player.next();
                            }
                            break;
                        }
                        case IR_LIST: {
                            if (display.mode() == NUMBERS) {
                                display.putRequest(NEWMODE, PLAYER);
                                display.numOfNextStation = 0;
                                break;
                            }
                            display.putRequest(NEWMODE, display.mode() == PLAYER ? STATIONS : PLAYER);
                            break;
                        }
                        case IR_VOLUME_DOWN: {
                            controlsEvent(display.mode() == STATIONS ? true : false);
                            irVolRepeat = 2;
                            break;
                        }
                        case IR_VOLUME_UP: {
                            controlsEvent(display.mode() == STATIONS ? false : true);
                            irVolRepeat = 1;
                            break;
                        }
                        case IR_MODE: {
                            onBtnClick(EVT_BTNMODE);
                            break;
                        }
                        case IR_0: {
                            irNumber(0);
                            break;
                        }
                        case IR_1: {
                            irNumber(1);
                            break;
                        }
                        case IR_2: {
                            irNumber(2);
                            break;
                        }
                        case IR_3: {
                            irNumber(3);
                            break;
                        }
                        case IR_4: {
                            irNumber(4);
                            break;
                        }
                        case IR_5: {
                            irNumber(5);
                            break;
                        }
                        case IR_6: {
                            irNumber(6);
                            break;
                        }
                        case IR_7: {
                            irNumber(7);
                            break;
                        }
                        case IR_8: {
                            irNumber(8);
                            break;
                        }
                        case IR_9: {
                            irNumber(9);
                            break;
                        }

                    } /* switch (target) */
                    target = 19;
                    break;
                } /* if(config.ircodes.irVals[target][j]==irResults.value) */
            } /* for(int j=0; j<3; j++) */
        } /* for(int target=0; target<19; target++) */
    } /* if (irrecv.decode(&irResults)) */
}
#endif // if IR_PIN!=255

void onBtnLongPressStart(int id) {
#if defined(APRIL_A_HOLD_SLEEP) && APRIL_A_HOLD_SLEEP
  // Physical HAT A (button[] index 0) is always the sleep button. At the rest pose
  // ORIENT_QUARTER_OFFSET is 2, so physical A is remapped to MODE and the hold used
  // to do nothing (MODE long-press sleep is disabled on April). Role-A (top-left of
  // the displayed screen) still arms sleep too.
  const bool physA = (s_evtPhys == 0);
  const bool roleA = (id == EVT_BTNLEFT);
  if (physA || roleA) {
    s_aSleepArmed = (display.mode() == PLAYER || display.mode() == SCREENSAVER || display.mode() == SCREENBLANK);
    s_aHoldStartMs = millis();
    if (s_aSleepArmed) {
      lpId = EVT_BTNLEFT;
      return;
    }
  }
#endif
  switch ((controlEvt_e)id) {
    case EVT_BTNLEFT:
    case EVT_BTNRIGHT:
    case EVT_BTNUP:
    case EVT_BTNDOWN: {
        lpId = id;
        break;
      }
    case EVT_BTNCENTER:
    case EVT_ENCBTNB: {
#       if defined(DUMMYDISPLAY) && !defined(USE_NEXTION)
        break;
#       endif
        display.putRequest(NEWMODE, display.mode() == PLAYER ? STATIONS : PLAYER);
        break;
      }
    case EVT_ENC2BTNB: {
#       if defined(DUMMYDISPLAY) && !defined(USE_NEXTION)
        break;
#       endif
        display.putRequest(NEWMODE, display.mode() == PLAYER ? VOL : PLAYER);
        break;
      }
    case EVT_BTNMODE: {
#if !defined(MODE_BUTTON_LONG_PRESS_SLEEP) || MODE_BUTTON_LONG_PRESS_SLEEP
        // Give immediate UI feedback, then deep sleep.
        display.putRequest(NEWMODE, SLEEPING);
        delay(40);
        Serial.flush();
        config.doSleepW();
#endif
        break;
      }
    default: break;
  }
}

void onBtnLongPressStop(int id) {
#if defined(APRIL_A_HOLD_SLEEP) && APRIL_A_HOLD_SLEEP
  if (s_aSleepArmed || s_evtPhys == 0 || id == EVT_BTNLEFT) {
    s_aSleepArmed = false;
    lpId = -1;
    if (s_evtPhys == 0 || id == EVT_BTNLEFT) return;
  }
#endif
  switch ((controlEvt_e)id) {
    case EVT_BTNLEFT:
    case EVT_BTNRIGHT:
    case EVT_BTNUP:
    case EVT_BTNDOWN: {
        lpId = -1;
        break;
      }
    case EVT_BTNMODE: {
#if !defined(MODE_BUTTON_LONG_PRESS_SLEEP) || MODE_BUTTON_LONG_PRESS_SLEEP
        config.doSleepW();
#endif
        break;
      }
    default:
        break;
  }
}

uint32_t lpdelay;

void onBtnDuringLongPress(int id) {
#if defined(APRIL_A_HOLD_SLEEP) && APRIL_A_HOLD_SLEEP
  // Hold A on the player screen: no volume repeat, deep sleep once held long enough.
  if (id == EVT_BTNLEFT && s_aSleepArmed) {
    if ((uint32_t)(millis() - s_aHoldStartMs) + (uint32_t)BTN_PRESS_TICKS >= (uint32_t)APRIL_SLEEP_HOLD_MS) {
      s_aSleepArmed = false;
      lpId = -1;
      Serial.println("[sleep] A held, going to deep sleep");
      display.putRequest(NEWMODE, SLEEPING);
      delay(40);
      Serial.flush();
      config.doSleepW();
    }
    return;
  }
#endif
  if (network.status != CONNECTED && network.status!=SDREADY && config.getMode() != PM_SDCARD) return;
  if (yoEveryMs((uint32_t)BTN_LONGPRESS_LOOP_DELAY, lpdelay)) {
    switch ((controlEvt_e)id) {
      case EVT_BTNLEFT: {
          controlsEvent(false);
          break;
        }
      case EVT_BTNRIGHT: {
          controlsEvent(true);
          break;
        }
      case EVT_BTNUP:
      case EVT_BTNDOWN: {
          if (display.mode() == PLAYER) {
            display.putRequest(NEWMODE, STATIONS);
          }
          if (display.mode() == STATIONS) {
            controlsEvent(id == EVT_BTNDOWN);
          }
          break;
        }
      default:
          break;
    }
  }
}

void controlsEvent(bool toRight, int8_t volDelta) {
  if (display.mode() == NUMBERS) {
    display.numOfNextStation = 0;
    display.putRequest(NEWMODE, PLAYER);
  }
  if (display.mode() != STATIONS) {
    #if !defined(DUMMYDISPLAY) || defined(USE_NEXTION)
      display.putRequest(NEWMODE, VOL);          // Switch to volume screen.
    #endif
   if (volDelta != 0) {
#if defined(BTN_VOLUME_INVERT_LR) && BTN_VOLUME_INVERT_LR
      volDelta = (int8_t)(-volDelta);   // board buttons: A = up, B = down
#endif
      int nv = config.store.volume + volDelta * config.store.volsteps;
      if (nv < 0)
        nv = 0;
      if (nv > 100)            // Modified ("vol_step")
        nv = 100; 
      player.setVol((uint8_t)nv);
    } else {
#if defined(BTN_VOLUME_INVERT_LR) && BTN_VOLUME_INVERT_LR
      player.stepVol(!toRight);
#else
      player.stepVol(toRight);
#endif
    }
  }
  if (display.mode() == STATIONS) {
#if defined(BTN_STATIONS_INVERT_LR) && BTN_STATIONS_INVERT_LR
    toRight = !toRight;   // playlist scroll direction matches the board's button order
#endif
    display.resetQueue();
    int p = toRight ? display.currentPlItem + 1 : display.currentPlItem - 1;
    uint16_t cs = config.playlistLength();
    if (p < 1) p = cs;
    if (p > cs) p = 1;
    display.currentPlItem = p;
    display.putRequest(DRAWPLAYLIST, p);
  }
}

void onBtnClick(int id) {
  bool passBnCenter = (controlEvt_e)id==EVT_BTNCENTER || (controlEvt_e)id==EVT_ENCBTNB || (controlEvt_e)id==EVT_ENC2BTNB;
  controlEvt_e btnid = static_cast<controlEvt_e>(id);
  pm.on_btn_click(btnid);
  if (network.status != CONNECTED && network.status!=SDREADY && config.getMode() != PM_SDCARD &&
      config.getMode() != PM_BLUETOOTH &&
      (controlEvt_e)id!=EVT_BTNMODE && !passBnCenter) return;
  switch (btnid) {
    case EVT_BTNLEFT: {
        controlsEvent(false);
        break;
      }
    case EVT_BTNCENTER:
    case EVT_ENCBTNB:
    case EVT_ENC2BTNB: {
        if (display.mode() == NUMBERS) {
          display.numOfNextStation = 0;
          display.putRequest(NEWMODE, PLAYER);
        }
        if (display.mode() == PLAYER) {
#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
          if (config.getMode() == PM_BLUETOOTH) {
            btcompanion_rxToggleMute();
            break;
          }
#endif
          player.toggle();
        }
        if (display.mode() == SCREENSAVER || display.mode() == SCREENBLANK) {
          display.putRequest(NEWMODE, PLAYER);
          #ifdef DSP_LCD
            delay(200);
          #endif
        }
        if (display.mode() == STATIONS) {
          display.putRequest(NEWMODE, PLAYER);
          #ifdef DSP_LCD
            delay(200);
          #endif
          display.putRequest(CLOSEPLAYLIST, display.currentPlItem);
          //player.sendCommand({PR_PLAY, display.currentPlItem});
        }
        if(network.status==SOFT_AP || display.mode()==LOST){
          #ifdef USE_SD
            config.changeMode();
          #endif
        }
        break;
      }
    case EVT_BTNRIGHT: {
        controlsEvent(true);
        break;
      }
    case EVT_BTNUP:
    case EVT_BTNDOWN: {
        if (DSP_MODEL == DSP_DUMMY) {
          if (id == EVT_BTNUP) {
            player.next();
          } else {
            player.prev();
          }
        } else {
          if (display.mode() == PLAYER) {
            if(config.store.skipPlaylistUpDown || ENC2_BTNL!=255){
              if (id == EVT_BTNUP) {
                player.prev();
              } else {
                player.next();
              }
            }else{
              display.putRequest(NEWMODE, STATIONS);
            }
          }
          if (display.mode() == STATIONS) {
            controlsEvent(id == EVT_BTNDOWN);
          }
        }
        break;
      }
    #ifdef USE_SD
    case EVT_BTNMODE: {
      //config.changeMode();
      config.toggleMode();
      break;
    }
    #endif
    default: break;
  }
}

static void toggleAudioOutputFromUi(controlEvt_e srcBtn) {
  // Let plugins react (e.g. mode-button LED pulse, NeoStatus cues, etc).
  pm.on_btn_click(srcBtn);
#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
  // In BT receive mode the HiGrow is the phone's A2DP sink. Toggling "output = BT speaker"
  // here sent CONNECT/SR (TX-mode commands) and, on the second toggle, DISCONNECT + SLEEP,
  // which deep-slept the HiGrow and dropped the phone. Ignore the double-click in BT RX.
  if (config.getMode() == PM_BLUETOOTH) {
    Serial.println("[BT2] output toggle ignored in BT RX mode");
    return;
  }
#if defined(BT_COMPANION_PINS_TODO) && BT_COMPANION_PINS_TODO
  // Companion not wired yet: don't save output=BT (it would mute nothing, but switch the volume
  // memory and footer icon to BT while audio stays on the speaker).
  if (config.store.outputDevice != 1) {
    Serial.println("[BT2] output toggle ignored (BT_COMPANION_PINS_TODO)");
    return;
  }
#endif
  const bool wasBt = (config.store.outputDevice == 1);

  // Remember current volume for the currently active output.
  const uint8_t curVol = config.store.volume;
  if (wasBt) config.saveValue(&config.store.volumeBt, curVol, false);
  else       config.saveValue(&config.store.volumeSpeaker, curVol, false);

  const bool nowBt = !wasBt;
  config.saveValue(&config.store.outputDevice, (uint8_t)(nowBt ? 1 : 0));

  #if defined(BT2_DIAG_LOG) && BT2_DIAG_LOG
    Serial.printf("[BT2] %s double-click -> output=%s\n",
                  (srcBtn == EVT_BTNMODE) ? "MODE" : "ENC",
                  nowBt ? "BT" : "SPK");
  #endif

  // Restore the last volume for the newly selected output *before* unmuting the speaker.
  // This prevents a brief loud burst when switching from BT (often louder) to speaker.
  const uint8_t newVol = nowBt ? config.store.volumeBt : config.store.volumeSpeaker;
  config.setVolume(newVol);
  player.setVol(newVol);

  if (nowBt) {
    // Switching to BT: mute speaker immediately, then enable companion.
    player.setSpeakerForceMuted(true);
    btcompanion_setEnabled(true);
  } else {
    // Switching to speaker: disable companion and keep speaker muted briefly so the new
    // volume has time to propagate through the audio pipeline before unmuting.
    btcompanion_setEnabled(false);
    player.setSpeakerForceMuted(true);
    player.scheduleSpeakerUnmute(SPEAKER_UNMUTE_DELAY_MS);
  }
#else
  // Companion feature not compiled in: ignore output toggles.
  (void)srcBtn;
#endif
}

void onBtnMultiClick(int id) {
  if ((controlEvt_e)id != EVT_BTNMODE) return;
  config.cycleScreensaverMode();
}

void onBtnDoubleClick(int id) {
  if (display.mode() == SCREENSAVER || display.mode() == SCREENBLANK) {
    display.putRequest(NEWMODE, PLAYER);
    return;
  }
  switch ((controlEvt_e)id) {
    case EVT_BTNLEFT: {
        if (display.mode() != PLAYER) return;
        if (network.status != CONNECTED && network.status!=SDREADY && config.getMode() != PM_SDCARD) return;
        player.prev();
        break;
      }
    case EVT_BTNCENTER:
    case EVT_ENCBTNB:
    case EVT_ENC2BTNB: {
        // Rotary/center double-click: toggle audio output (internal speaker vs BT companion).
        toggleAudioOutputFromUi((controlEvt_e)id);
        break;
      }
    case EVT_BTNRIGHT: {
        if (display.mode() != PLAYER) return;
        if (network.status != CONNECTED && network.status!=SDREADY && config.getMode() != PM_SDCARD) return;
        player.next();
        break;
      }
    case EVT_BTNMODE: {
        controlEvt_e evt = EVT_BTNMODE;
        pm.on_btn_click(evt);
#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
        if (config.getMode() == PM_BLUETOOTH) {
          uint8_t back = config.playModeBeforeBluetooth;
          if (back == PM_BLUETOOTH || back > MAX_PLAY_MODE) back = PM_WEB;
          config.changeMode((int)back);
        } else {
          config.changeMode(PM_BLUETOOTH);
        }
#endif
        break;
      }
    default:
        break;
  }
}

void setIRTolerance(uint8_t tl){
  config.saveValue(&config.store.irtlp, tl);
#if IR_PIN!=255
  irrecv.setTolerance(config.store.irtlp);
#endif
}
void setEncAcceleration(uint16_t acc){
  config.saveValue(&config.store.encacc, acc);
#if ENC_BTNL!=255
  encoder.setAcceleration(config.store.encacc);
#endif
#if ENC2_BTNL!=255
  encoder2.setAcceleration(config.store.encacc);
#endif
}
void flipTS(){
#if (TS_MODEL!=TS_MODEL_UNDEFINED) && (DSP_MODEL!=DSP_DUMMY)
  touchscreen.flip();
#endif
}