#include "driver/gpio.h"
#include "dsplog.h"
// Modified ("vol_step") by Tamás Várai
#include "options.h"
#include "ldo2ctrl.h"
#include "player.h"
#include "boostprobe.h"
#include "config.h"
#include "telnet.h"
#include "display.h"
#include "sdmanager.h"
#include "netserver.h"
#include "timekeeper.h"
#include "podcasts.h"
#include "podcast_resume.h"
#include "bt_companion.h"
#include <time.h> /* ----- Auto On-Off Timer ----- */
#include "../displays/tools/l10n.h"
#include "../pluginsManager/pluginsManager.h"
#ifdef USE_NEXTION
#include "../displays/nextion.h"
#endif
Player player;
QueueHandle_t playerQueue;

volatile uint32_t g_audioLoopUsLast = 0;
volatile uint32_t g_audioLoopUsAvg  = 0;

// Podcast resume pending seek state (keyed by current config.station.url).
static uint32_t s_podcastPendingSec = 0;
static uint32_t s_podcastPendingSetAtMs = 0;
static uint8_t  s_podcastPendingAttempts = 0;

#if VS1053_CS!=255 && !I2S_INTERNAL
  #if VS_HSPI
    Player::Player(): Audio(VS1053_CS, VS1053_DCS, VS1053_DREQ, &SPI2),
                      pendingPlayStation(-1),
                      pendingPlayAt(0) {}
  #else
    Player::Player(): Audio(VS1053_CS, VS1053_DCS, VS1053_DREQ, &SPI),
                      pendingPlayStation(-1),
                      pendingPlayAt(0) {}
  #endif

  void ResetChip(){
    pinMode(VS1053_RST, OUTPUT);
    digitalWrite(VS1053_RST, LOW);
    delay(30);
    digitalWrite(VS1053_RST, HIGH);
    delay(100);
  }

#else

  #if !I2S_INTERNAL
    Player::Player() :
      pendingPlayStation(-1),
      pendingPlayAt(0) {}
  #else
    Player::Player() :
      Audio(true, I2S_DAC_CHANNEL_BOTH_EN),
      pendingPlayStation(-1),
      pendingPlayAt(0) {}
  #endif

#endif

void Player::init() {
  Serial.print("##[BOOT]#\tplayer.init\t");
  playerQueue=NULL;
  _resumeFilePos = 0;
  _hasError=false;
  playerQueue = xQueueCreate( 8, sizeof( playerRequestParams_t ) ); //volt 5
  // Ensure pins used in setOutputPins() are configured before first write.
  if (REAL_LEDBUILTIN != 255) pinMode(REAL_LEDBUILTIN, OUTPUT);
  if (MUTE_PIN != 255) pinMode(MUTE_PIN, OUTPUT);
  if (BOOST_EN_PIN != 255) pinMode(BOOST_EN_PIN, OUTPUT);
  if (AMP_EN_PIN != 255) pinMode(AMP_EN_PIN, OUTPUT);
  setOutputPins(false);
  delay(50);
#ifdef MQTT_ROOT_TOPIC
  memset(burl, 0, MQTT_BURL_SIZE);
#endif
  #if I2S_DOUT!=255
    #if !I2S_INTERNAL
      #ifndef I2S_MCLK
        setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT);
      #else
        setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT, I2S_MCLK);
      #endif
    #endif
  #else
    SPI.begin();
    if(VS1053_RST>0) ResetChip();
    begin();
  #endif

  // Optional: pin the internal Audio decode/play task to a specific core.
  // Helpful when UI work (DspTask) is pinned and you want to reduce contention.
  // Example in myoptions.h:
  //   #define AUDIO_TASK_CORE_ID 0
  //   #define DSP_TASK_CORE_ID   1
  #ifdef AUDIO_TASK_CORE_ID
    setAudioTaskCore((uint8_t)AUDIO_TASK_CORE_ID);
    Serial.printf("##[BOOT]#\taudio.task.core\t%u\n", (unsigned)AUDIO_TASK_CORE_ID);
  #endif

  Serial.printf("##[BOOT]#\tplayer.core\t%u\n", (unsigned)xPortGetCoreID());
  setBalance(config.store.balance);
  setTone(config.store.bass, config.store.middle, config.store.trebble);
  setVolumeSteps(100); // "audio_change" "vol_step" Új beállítás, a maximális hangerő.
  setVolume(0);
  _status = STOPPED;
  _volTimer=false;
  //randomSeed(analogRead(0));
  #if PLAYER_FORCE_MONO
    forceMono(true);
  #endif
  _loadVol(config.store.volume);
  setConnectionTimeout(CONNECTION_TIMEOUT, CONNECTION_TIMEOUT_SSL);
  Serial.println("done");
}

/* ----- Auto On-Off Timer --Timed auto start/stop --- */
void Player::checkAutoStartStop() {
    static int lastCheckedMinute = -1;
    time_t now = time(nullptr);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    int curMinute = tm_now.tm_hour * 60 + tm_now.tm_min;

    if (curMinute == lastCheckedMinute) return; // only once per minute
    lastCheckedMinute = curMinute;

    auto timeToMinutes = [](const char* hhmm) -> int {
        if (strlen(hhmm) != 5 || hhmm[2] != ':') return -1;
        int h = (hhmm[0] - '0') * 10 + (hhmm[1] - '0');
        int m = (hhmm[3] - '0') * 10 + (hhmm[4] - '0');
        if (h < 0 || h > 23 || m < 0 || m > 59) return -1;
        return h * 60 + m;
    };

    int startMinute = timeToMinutes(config.store.autoStartTime);
    int stopMinute  = timeToMinutes(config.store.autoStopTime);
    // --- auto start ---
    if (startMinute == curMinute && !isRunning()) {
        display.putRequest(NEWMODE, PLAYER);
        sendCommand({PR_PLAY, config.lastStation()});
    }
    // --- auto stop ---
    if (stopMinute == curMinute && isRunning()) {
        sendCommand({PR_STOP, 0});
    }
}
/* ----- Auto On-Off Timer --Timed auto start/stop --- */

void Player::sendCommand(playerRequestParams_t request){
  if(playerQueue==NULL) return;
  xQueueSend(playerQueue, &request, PLQ_SEND_DELAY);
}

void Player::resetQueue(){
  if(playerQueue!=NULL) xQueueReset(playerQueue);
}

void Player::stopInfo() {
  config.setSmartStart(0);
  netserver.requestOnChange(MODE, 0);
}

void Player::setError(){
  _hasError=true;
  config.setTitle(config.tmpBuf);
  telnet.printf("##ERROR#:\t%s\n", config.tmpBuf);
}

void Player::setError(const char *e){
  strlcpy(config.tmpBuf, e, sizeof(config.tmpBuf));
  setError();
}

void Player::_stop(bool alreadyStopped){
  log_i("%s called", __func__);
  //if(config.getMode()==PM_SDCARD && !alreadyStopped) config.sdResumePos = player.getAudioFilePosition();
  if (config.getMode() == PM_SDCARD && !alreadyStopped) {
    const uint32_t pos = player.getAudioFilePosition();
    const uint32_t curSec = player.getAudioCurrentTime();
    const uint32_t durSec = player.getAudioFileDuration();
    config.stopedSdStationId = config.lastStation();

    // Persist SD resume position (absolute file position).
    // If we're effectively at EOF, clear resume so the next start begins at 0.
    //
    // NOTE: SD byte offsets can be unreliable with large input buffers (file pos vs buffered bytes),
    // so prefer persisting time when available. We encode "time resume" by setting the high bit.
    uint32_t persisted = 0;
    if (durSec > 0 && curSec > 0) {
      // Near-EOF: don't resume into the last couple seconds.
      if (curSec >= (durSec > 2 ? (durSec - 2) : durSec)) {
        persisted = 0;
      } else {
        persisted = 0x80000000u | (curSec & 0x7FFFFFFFu);
      }
    } else {
      // Fallback to byte position.
      persisted = pos;
      if (player.sd_max > player.sd_min + 4096 && persisted >= (player.sd_max - 4096)) {
        persisted = 0;
      }
    }
    config.saveValue(&config.store.lastSdResumePos, (uint32_t)persisted);
    // Keep the runtime resume value in sync with what we persisted.
    config.sdResumePos = persisted;
  }

  if (config.getMode() == PM_PODCAST && !alreadyStopped) {
    const uint32_t curSec = player.getAudioCurrentTime();
    const uint32_t durSec = player.getAudioFileDuration();
    if (durSec > 0 && curSec > 0) {
      podcast_resume_update_sec(config.station.url, curSec, durSec, true);
    }
  }
  _status = STOPPED;
  setOutputPins(false);
#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
  if (config.getMode() == PM_BLUETOOTH) {
    setOutputPins(false);
  }
#endif
  if (!_hasError && config.getMode() != PM_BLUETOOTH) {
    config.setTitle((display.mode() == LOST || display.mode() == UPDATING) ? "" : LANG::const_PlStopped);
  }
  config.station.bitrate = 0;
  config.setBitrateFormat(BF_UNKNOWN);
  #ifdef USE_NEXTION
    nextion.bitrate(config.station.bitrate);
  #endif
  //setDefaults();
  if(!alreadyStopped) stopSong();
  netserver.requestOnChange(BITRATE, 0);
  display.putRequest(DBITRATE);
  display.putRequest(PSTOP);
  //setDefaults();
  //if(!alreadyStopped) stopSong();
  if(!lockOutput) stopInfo();
  if (player_on_stop_play) player_on_stop_play();
  pm.on_stop_play();

  // If we're in Podcast mode and stopped (e.g. error), it's a good time to refresh
  // the episode list without fighting for sockets with active playback.
  if (config.getMode() == PM_PODCAST) {
    podcasts_requestBuild(false);
  }
}

void Player::initHeaders(const char *file) {
  if(strlen(file)==0 || true) return; //TODO Read TAGs
  connecttoFS(sdman,file);
  //eofHeader = false;
  //while(!eofHeader) Audio::loop();
  //netserver.requestOnChange(SDPOS, 0);
  //setDefaults();
}
void resetPlayer(){
  if(!config.store.watchdog) return;
  player.resetQueue();
  player.sendCommand({PR_STOP, 0});
  player.loop();
}

#ifndef PL_QUEUE_TICKS
  #define PL_QUEUE_TICKS 0
#endif
#ifndef PL_QUEUE_TICKS_ST
  #define PL_QUEUE_TICKS_ST 15
#endif
void Player::loop() {
if (pendingPlayStation >= 0 && millis() >= pendingPlayAt) {
  int st = pendingPlayStation;
  pendingPlayStation = -1;

  Serial.printf("[Deferred PLAY safe] %d\n", st);
  sendCommand({PR_PLAY, st});
}

  if(playerQueue==NULL) return;
  playerRequestParams_t requestP;
  if(xQueueReceive(playerQueue, &requestP, isRunning()?PL_QUEUE_TICKS:PL_QUEUE_TICKS_ST)){
    switch (requestP.type){
      case PR_STOP: _stop(); break;
      case PR_PLAY: {
        uint16_t st = (uint16_t)abs(requestP.payload);

#ifdef USE_DLNA
        // DLNA is a WEB-mode playlist source, not a playback mode.
        // Do not let a stale playlistSource override Podcast/SD behavior.
        if (config.getMode() == PM_WEB && config.store.playlistSource == PL_SRC_DLNA) {
          config.store.lastDlnaStation = st;
          config.saveValue(&config.store.lastDlnaStation, (uint16_t)st);
          config.sdResumePos = 0;
          config.saveValue(&config.store.lastPlayedSource, (uint8_t)PL_SRC_DLNA);
          _play(st);
          netserver.requestOnChange(GETINDEX, 0);
          break;
        }
#endif

        // ==== EREDETI VISSELKEDÉS (WEB / SD) ====
        if (requestP.payload > 0) {
          config.setLastStation(st);
        }
#ifdef USE_DLNA
        config.saveValue(&config.store.lastPlayedSource, (uint8_t)PL_SRC_WEB);
#endif
        _play(st);
        if (player_on_station_change) player_on_station_change();
        pm.on_station_change();
        break;
      }
      case PR_TOGGLE: {
#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
        if (config.getMode() == PM_BLUETOOTH) {
          btcompanion_rxToggleMute();
          break;
        }
#endif
        toggle();
        break;
      }
      case PR_VOL: {
        config.setVolume(requestP.payload);
#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
        if (config.getMode() == PM_BLUETOOTH) {
          btcompanion_setRxVolume((uint8_t)requestP.payload);
        } else {
          Audio::setVolume(volToI2S(requestP.payload));
        }
#else
        Audio::setVolume(volToI2S(requestP.payload));
#endif
        break;
      }
      #ifdef USE_SD
      case PR_CHECKSD: {
        if (sdman.indexing()) break;
        if(config.getMode()==PM_SDCARD){
          if(!sdman.cardPresent()){
            sdman.stop();
            config.changeMode(PM_WEB);
          }
        }
        break;
      }
      #endif
      case PR_VUTONUS: {
        if(config.vuRefLevel>10) config.vuRefLevel -=10;
        break;
      }
      case PR_BURL: {
      #ifdef MQTT_ROOT_TOPIC
        if(strlen(burl)>0){
          browseUrl();
        }
      #endif
        break;
      }
      case PR_SWITCH_PLAYLIST: {
      #ifdef USE_DLNA
        // Switch playlist source (payload: 0=WEB, 1=DLNA, 2=SD)
        if(requestP.payload == 0) {
          // Switch to WEB playlist
          config.store.playlistSource = PL_SRC_WEB;
          config.saveValue(&config.store.playlistSource, (uint8_t)PL_SRC_WEB);
          config.saveValue(&config.store.lastPlayedSource, (uint8_t)PL_SRC_WEB);
          config.saveValue(&config.store.play_mode, (uint8_t)PM_WEB);
          telnet.print("##INFO#:\tSwitched to web playlist\n");
          // Stop current playback and switch to last web station
          if(isRunning()) {
            _stop();
          }
          // Optionally auto-play last web station
          // sendCommand({PR_PLAY, config.store.lastStation});
        } else if(requestP.payload == 1) {
          // Switch to DLNA playlist
          config.store.playlistSource = PL_SRC_DLNA;
          config.saveValue(&config.store.playlistSource, (uint8_t)PL_SRC_DLNA);
          config.saveValue(&config.store.lastPlayedSource, (uint8_t)PL_SRC_DLNA);
          config.saveValue(&config.store.play_mode, (uint8_t)PM_WEB);
          telnet.print("##INFO#:\tSwitched to DLNA playlist\n");
          if(isRunning()) {
            _stop();
          }
        } else if(requestP.payload == 2) {
          // Switch to SD card
#ifdef USE_SD
          if(SDC_CS != 255 && sdman.cardPresent()) {
            config.store.playlistSource = PL_SRC_WEB; // SD uses WEB source internally
            config.saveValue(&config.store.playlistSource, (uint8_t)PL_SRC_WEB);
            config.saveValue(&config.store.lastPlayedSource, (uint8_t)PL_SRC_WEB);
            config.saveValue(&config.store.play_mode, (uint8_t)PM_SDCARD);
            telnet.print("##INFO#:\tSwitched to SD card\n");
            if(isRunning()) {
              _stop();
            }
          } else {
            telnet.print("##ERROR#:\tSD card not available\n");
          }
#endif
        }
      #endif
        break;
      }

      default: break;
    }
  }
  checkAutoStartStop();   /* ----- Auto On-Off Timer ----- */

  // --- Audio decode/network loop ---
  uint32_t audioLoopUs = 0;
  {
    const uint32_t t0 = micros();
    Audio::loop();
    audioLoopUs = micros() - t0;
  }

  // Podcast resume: apply a pending seek once the decoder knows bitrate/duration.
  {
    if (config.getMode() == PM_PODCAST && isRunning() && s_podcastPendingSec > 0) {
      const uint32_t now = millis();
      if (s_podcastPendingSetAtMs != 0 && (uint32_t)(now - s_podcastPendingSetAtMs) <= 15000u && s_podcastPendingAttempts < 6) {
        const uint32_t dur = getAudioFileDuration();
        const uint32_t cur = getAudioCurrentTime();
        // Once the decoder reports a time near our target, clear the UI hint.
        if (_podcastResumeHintSec > 0 && (cur + 1 >= _podcastResumeHintSec)) {
          _podcastResumeHintSec = 0;
          _podcastResumeHintUntilMs = 0;
        }
        if (dur > 0 && s_podcastPendingSec + 2 < dur && cur + 2 < s_podcastPendingSec) {
          // setAudioPlayTime() needs bitrate; once dur is known it’s generally safe to try.
          if (setAudioPlayTime((uint16_t)min<uint32_t>(s_podcastPendingSec, 0xFFFFu))) {
            s_podcastPendingSec = 0;
          }
          s_podcastPendingAttempts++;
        }
      } else {
        // Give up.
        s_podcastPendingSec = 0;
      }
    }
  }

  g_audioLoopUsLast = audioLoopUs;
  // Simple EWMA so UI can react to sustained load, not spikes.
  if (g_audioLoopUsAvg == 0) g_audioLoopUsAvg = audioLoopUs;
  else g_audioLoopUsAvg = (uint32_t)(((uint64_t)g_audioLoopUsAvg * 15ULL + (uint64_t)audioLoopUs) / 16ULL);

  // Optional: lightweight 1Hz audio diagnostics (stream/decoder perf).
  // Enable in myoptions.h:
  //   #define AUDIO_DIAG_LOG 1
  //   #define AUDIO_DIAG_LOG_INTERVAL_MS 1000
  #ifdef AUDIO_DIAG_LOG
    #ifndef AUDIO_DIAG_LOG_INTERVAL_MS
      #define AUDIO_DIAG_LOG_INTERVAL_MS 1000
    #endif
    static uint32_t s_lastLogMs = 0;
    static uint32_t s_accLoopUs = 0;
    static uint32_t s_accCalls  = 0;
    static uint32_t s_maxLoopUs = 0;
    static uint32_t s_lastBufMs = 0;
    static uint32_t s_lastBuf   = 0;

    s_accLoopUs += audioLoopUs;
    s_accCalls++;
    if (audioLoopUs > s_maxLoopUs) s_maxLoopUs = audioLoopUs;

    const uint32_t now = millis();
    if (s_lastLogMs == 0) { s_lastLogMs = now; s_lastBufMs = now; s_lastBuf = inBufferFilled(); }
    if ((uint32_t)(now - s_lastLogMs) >= (uint32_t)AUDIO_DIAG_LOG_INTERVAL_MS) {
      const uint32_t filled = inBufferFilled();
      const uint32_t total  = getInBufferSize();
      const uint32_t pct    = (total > 0) ? (uint32_t)((uint64_t)filled * 100ULL / (uint64_t)total) : 0u;

      int32_t dBps = 0;
      const uint32_t dtMs = now - s_lastBufMs;
      if (dtMs > 0) dBps = (int32_t)((int64_t)((int32_t)filled - (int32_t)s_lastBuf) * 1000LL / (int64_t)dtMs);
      s_lastBuf = filled;
      s_lastBufMs = now;

      const uint32_t logDtMs   = now - s_lastLogMs;
      const uint32_t totLoopUs = s_accLoopUs;
      const uint32_t avgLoopUs = (s_accCalls > 0) ? (s_accLoopUs / s_accCalls) : 0u;
      uint32_t busyPct = (logDtMs > 0) ? (uint32_t)((uint64_t)totLoopUs * 100ULL / ((uint64_t)logDtMs * 1000ULL)) : 0u;
      if (busyPct > 100u) busyPct = 100u;

      Serial.printf(
        "[AUD] core=%u run=%u codec=%s sr=%lu ch=%u br=%lu buf=%lu/%lu(%lu%%) d=%ldB/s loop=%luus avg=%luus max=%luus cpu=%lu%% aTaskHW=%lu\n",
        (unsigned)xPortGetCoreID(),
        (unsigned)(isRunning() ? 1 : 0),
        getCodecname(),
        (unsigned long)getSampleRate(),
        (unsigned)getChannels(),
        (unsigned long)getBitRate(),
        (unsigned long)filled,
        (unsigned long)total,
        (unsigned long)pct,
        (long)dBps,
        (unsigned long)audioLoopUs,
        (unsigned long)avgLoopUs,
        (unsigned long)s_maxLoopUs,
        (unsigned long)busyPct,
        (unsigned long)getHighWatermark()
      );

      s_accLoopUs = 0;
      s_accCalls  = 0;
      s_maxLoopUs = 0;
      s_lastLogMs = now;
    }
  #endif

#ifdef USE_SD
// SD EOF fallback: only advance when we have valid bounds and we're at the end.
// (The previous "filePosition==0" heuristic could trigger at track start and cause reboot loops.)
if (config.getMode() == PM_SDCARD && !isRunning() && _status == PLAYING) {
  // Prefer time-based EOF when the decoder reports duration.
  // This is more reliable than file-position bounds for some containers.
  if (!_hasError) {
    const uint32_t durSec = player.getAudioFileDuration();
    const uint32_t curSec = player.getAudioCurrentTime();
    if (durSec > 0 && curSec + 1 >= durSec) {
      Serial.println("[SD] EOF(time) -> next()");
      next();
      return;
    }
  }

  // Fallback: byte-position bounds (only if they look valid).
  if (!_hasError && player.sd_max > player.sd_min + 4096) {
    const uint32_t pos = player.getAudioFilePosition();
    if (pos >= (player.sd_max - 4096)) {
      Serial.println("[SD] EOF(pos) -> next()");
      next();
      return;
    }
  }
}
#endif

  if(_volTimer){
    if((millis()-_volTicks)>3000){
      config.saveVolume();
      _volTimer=false;
    }
  }

  // Deferred speaker unmute (used when switching from BT output back to speaker).
  if (_speakerUnmutePending && (int32_t)(millis() - _speakerUnmuteAtMs) >= 0) {
    _speakerUnmutePending = false;
    _speakerUnmuteAtMs = 0;
    if (config.store.outputDevice == 0) {
      setSpeakerForceMuted(false);
    }
  }
  
  
  /*
#ifdef MQTT_ROOT_TOPIC
  if(strlen(burl)>0){
    browseUrl();
  }
#endif*/
}

static int audioRailsBoostPin() {
  if (BOOST_EN_PIN != 255) return BOOST_EN_PIN;
  return MUTE_PIN;
}

static int audioRailsAmpPin() {
  const int amp = AMP_EN_PIN;
  const int boost = audioRailsBoostPin();
  if (amp == 255 || amp == boost) return 255;
  return amp;
}

static void audioRailsWritePin(int pin, bool on, int onLevel) {
  if (pin == 255 || pin < 0) return;
  digitalWrite(pin, on ? onLevel : (onLevel == HIGH ? LOW : HIGH));
}

static void audioRailsHoldDis(int pin) {
  if (pin == 255 || pin < 0) return;
  gpio_hold_dis((gpio_num_t)pin);
}

static void audioRailsHoldEn(int pin) {
  if (pin == 255 || pin < 0) return;
  gpio_hold_en((gpio_num_t)pin);
}

static void audioRailsDelayMs(uint32_t ms) {
  if (!ms) return;
  if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) {
    vTaskDelay(pdMS_TO_TICKS(ms));
  } else {
    ets_delay_us(ms * 1000UL);
  }
}

static bool s_audioRailsOn = false;

// Drive the 5V boost and (if present) the amp enable. On: boost first, then amp after
// AMP_EN_AFTER_BOOST_MS. Off: amp first, then boost after BOOST_OFF_AFTER_AMP_MS.
// sequential=false is for early boot / hard-off: both rails go off immediately.
static void audioRailsApply(bool on, bool sequential) {
  const int boostPin = audioRailsBoostPin();
  const int ampPin = audioRailsAmpPin();
  if (boostPin == 255 && ampPin == 255) return;

  if (on == s_audioRailsOn) {
    // Still (re)write the levels so a first call after reset matches the flags.
    if (on) {
      audioRailsWritePin(boostPin, true, BOOST_EN_ON);
      audioRailsWritePin(ampPin, true, AMP_EN_ON);
    } else {
      audioRailsWritePin(ampPin, false, AMP_EN_ON);
      audioRailsWritePin(boostPin, false, BOOST_EN_ON);
    }
    return;
  }

  if (on) {
    if (boostPin != 255) boostprobe_beforeOn();
    audioRailsWritePin(boostPin, true, BOOST_EN_ON);
    if (sequential && ampPin != 255) {
      // Boost present: wait after the rail comes up. Boost unused (April): I2S is already
      // clocking when setOutputPins(true) runs; a short settle before SD_MODE avoids a pop.
      // April also waits out AMP_EN_AFTER_BOOST_MS from LDO2-on (boost SHDN is wired to 3V3_2).
#if defined(YORADIO_BOARD_APRILS_SPEAKER)
      ldo2_waitBoostSettle();
      audioRailsDelayMs(AMP_EN_AFTER_I2S_MS);
#else
      audioRailsDelayMs((boostPin != 255) ? AMP_EN_AFTER_BOOST_MS : AMP_EN_AFTER_I2S_MS);
#endif
    }
    audioRailsWritePin(ampPin, true, AMP_EN_ON);
  } else {
    audioRailsWritePin(ampPin, false, AMP_EN_ON);
    if (sequential && ampPin != 255 && boostPin != 255) audioRailsDelayMs(BOOST_OFF_AFTER_AMP_MS);
    audioRailsWritePin(boostPin, false, BOOST_EN_ON);
  }
  s_audioRailsOn = on;
  DSPLOG("RAILS boost GPIO%d=%s amp GPIO%d=%s",
         boostPin, on ? "ON" : "OFF", ampPin, on ? "ON" : "OFF");
  Serial.printf("[BTC] rails %s boost=GPIO%d amp=GPIO%d\n",
                on ? "ON" : "OFF", boostPin, ampPin);
}

void player_audioRailsEarlyOff() {
  const int boostPin = audioRailsBoostPin();
  const int ampPin = audioRailsAmpPin();
  for (int pin : {boostPin, ampPin}) {
    if (pin == 255 || pin < 0) continue;
    gpio_hold_dis((gpio_num_t)pin);
    gpio_set_direction((gpio_num_t)pin, GPIO_MODE_OUTPUT);
    const int onLevel = (pin == ampPin) ? AMP_EN_ON : BOOST_EN_ON;
    gpio_set_level((gpio_num_t)pin, onLevel == HIGH ? 0 : 1);
  }
  s_audioRailsOn = false;
}

void Player::setOutputPins(bool isPlaying) {
  if(REAL_LEDBUILTIN!=255) digitalWrite(REAL_LEDBUILTIN, LED_INVERT?!isPlaying:isPlaying);
  // Boost/amp stays ON continuously once I2S has carried audio in a playback mode
  // ("armed"); track start/stop/end no longer toggle it (each edge glitched the shared SPI bus:
  // SD crc errors + white screens). It only goes OFF on BT handover, output=headphones,
  // deep sleep / restart (player_boostHardOff).
  static bool s_ampArmed = false;
  bool wantOn = false;
#if defined(BT_COMPANION_ENABLE) && (BT_COMPANION_ENABLE != 0)
  // BT receive: companion drives I2S; keep the 5V rail and amp on even though player is stopped.
  // Only once it has confirmed it is I2S master (plus a settle delay); otherwise the
  // amp enables onto a floating/unsettled bus and pops (boot, handover).
  if (config.getMode() == PM_BLUETOOTH) {
    s_ampArmed = false;   // bus belongs to the companion; re-arm only after playback restarts
    wantOn = btcompanion_rxBusReady();
  } else if (btcompanion_rxActive()) {
    // Leaving BT: companion still owns/releases the bus. Keep the rails off until we reclaim it.
    s_ampArmed = false;
    wantOn = false;
  } else
#endif
  if (MUTE_LOCK) {
    wantOn = true;
  } else if (_speakerForceMuted) {
    wantOn = false;
  } else if (AMP_EN_PIN != 255 && audioRailsBoostPin() == 255) {
    // April: no boost pin; amp follows play (on after I2S starts, off before stopSong).
    // ProS3 keeps the "armed" 5V rail so start/stop edges do not glitch the shared SPI bus.
    wantOn = isPlaying;
  } else {
    if (isPlaying) s_ampArmed = true;          // first playback => I2S running: arm
    wantOn = s_ampArmed;
  }
  if (wantOn != s_audioRailsOn) {
    Serial.printf("[BTC] rails %s (mode=%d playing=%d forceMute=%d)\n",
                  wantOn ? "ON" : "OFF",
                  (int)config.getMode(), isPlaying ? 1 : 0, _speakerForceMuted ? 1 : 0);
  }
  audioRailsApply(wantOn, true);
}

// Drive the amp, then the boost, off immediately; optionally latch them through deep sleep.
void player_boostHardOff(bool holdThroughSleep) {
  const int boostPin = audioRailsBoostPin();
  const int ampPin = audioRailsAmpPin();
  audioRailsHoldDis(boostPin);
  audioRailsHoldDis(ampPin);
  if (boostPin != 255) pinMode(boostPin, OUTPUT);
  if (ampPin != 255) pinMode(ampPin, OUTPUT);
  audioRailsApply(false, false);
  if (holdThroughSleep) {
    audioRailsHoldEn(boostPin);
    audioRailsHoldEn(ampPin);
    if (boostPin != 255 || ampPin != 255) gpio_deep_sleep_hold_en();
  }
}

void Player::setSpeakerForceMuted(bool v) {
  if (_speakerForceMuted == v) return;
  _speakerForceMuted = v;
  if (v) {
    // Cancel any pending unmute if we're explicitly forcing mute.
    _speakerUnmutePending = false;
    _speakerUnmuteAtMs = 0;
  }
  setOutputPins(_status == PLAYING);
}

void Player::scheduleSpeakerUnmute(uint32_t delayMs) {
  _speakerUnmutePending = true;
  _speakerUnmuteAtMs = millis() + delayMs;
}

bool Player::releaseI2sBusToCompanion() {
#if I2S_DOUT == 255
  return false;
#else
  stopSong();
  return releaseI2sGpioBus(I2S_BCLK, I2S_LRC, I2S_DOUT);
#endif
}

bool Player::reclaimI2sBusFromCompanion() {
#if I2S_DOUT == 255
  return false;
#else
  return restoreI2sGpioBus(I2S_BCLK, I2S_LRC, I2S_DOUT);
#endif
}

void Player::_play(uint16_t stationId) {
  log_i("%s called, stationId=%d", __func__, stationId);
  _hasError=false;
  //setDefaults();
  _status = STOPPED;
  setOutputPins(false);
  remoteStationName = false;
  
  if(!config.prepareForPlaying(stationId)) return;
  _loadVol(config.store.volume);
  
  // Mark "connection in progress" so other network users can optionally wait.
  connproc = false;
  bool isConnected = false;

  // Podcast resume: look up saved position by enclosure URL, then apply it
  // once playback is actually running (bitrate/duration known).
  if (config.getMode() == PM_PODCAST) {
    uint32_t sec = 0;
    if (podcast_resume_get_sec(config.station.url, &sec) && sec > 0) {
      s_podcastPendingSec = sec;
      s_podcastPendingSetAtMs = millis();
      s_podcastPendingAttempts = 0;
      _podcastResumeHintSec = sec;
      _podcastResumeHintUntilMs = millis() + 8000u;
    } else {
      s_podcastPendingSec = 0;
      s_podcastPendingSetAtMs = 0;
      s_podcastPendingAttempts = 0;
      _podcastResumeHintSec = 0;
      _podcastResumeHintUntilMs = 0;
    }
  } else {
    s_podcastPendingSec = 0;
    s_podcastPendingSetAtMs = 0;
    s_podcastPendingAttempts = 0;
    _podcastResumeHintSec = 0;
    _podcastResumeHintUntilMs = 0;
  }
  if (config.getMode() == PM_SDCARD && SDC_CS != 255) {
    // connecttoFS doesn't support start offsets for SD -> use -1 and start from the beginning.
    isConnected = connecttoFS(sdman, config.station.url, -1);
  } else {
#ifdef USE_DLNA //DLNA mod
    // Historically the web player path forced PM_WEB here. With PM_PODCAST added,
    // we must not clobber the active playback mode during connect/play.
    if (config.getMode() == PM_WEB) {
      config.saveValue(&config.store.play_mode, static_cast<uint8_t>(PM_WEB));
    }
#endif
  }
  if (config.getMode() == PM_WEB || config.getMode() == PM_PODCAST) {
    isConnected = connecttohost(config.station.url);
  }

  connproc = true;
  if(isConnected){
    _status = PLAYING;
    config.configPostPlaying(stationId);
    setOutputPins(true);
    // Best-effort early seek (we also retry in Player::loop()).
    if (config.getMode() == PM_PODCAST && s_podcastPendingSec > 0 && s_podcastPendingAttempts < 1) {
      const uint32_t dur = getAudioFileDuration();
      if (dur > 0 && s_podcastPendingSec + 2 < dur) {
        (void)setAudioPlayTime((uint16_t)min<uint32_t>(s_podcastPendingSec, 0xFFFFu));
        s_podcastPendingAttempts++;
      }
    }
    if (player_on_start_play) player_on_start_play();
    pm.on_start_play();
  }else{
    telnet.printf("##ERROR#:\tError connecting to %.128s\n", config.station.url);
    snprintf(config.tmpBuf, sizeof(config.tmpBuf), "Error connecting to %.128s", config.station.url); setError();
#ifdef USE_DLNA
    // If DLNA connection failed, fall back to web playlist (similar to SD card behavior)
    if (config.getMode() == PM_WEB && config.store.playlistSource == PL_SRC_DLNA) {
      telnet.print("##INFO#:\tDLNA failed, switching to web playlist\n");
      config.store.playlistSource = PL_SRC_WEB;
      config.saveValue(&config.store.playlistSource, (uint8_t)PL_SRC_WEB);
      config.saveValue(&config.store.lastPlayedSource, (uint8_t)PL_SRC_WEB);
      // Optionally reload playlist or switch to last known good web station
      // config.setLastStation(config.store.lastStation);
    }
#endif
    _stop(true);
  };
}

#ifdef MQTT_ROOT_TOPIC
void Player::browseUrl(){
  _hasError=false;
  remoteStationName = true;
  config.setDspOn(1);
  resumeAfterUrl = _status==PLAYING;
  display.putRequest(PSTOP);
  setOutputPins(false);
  config.setTitle(LANG::const_PlConnect);
  connproc = false;
  if (connecttohost(burl)){
    _status = PLAYING;
    config.setTitle("");
    netserver.requestOnChange(MODE, 0);
    setOutputPins(true);
    display.putRequest(PSTART);
    if (player_on_start_play) player_on_start_play();
    pm.on_start_play();
  }else{
    telnet.printf("##ERROR#:\tError connecting to %.128s\n", burl);
    snprintf(config.tmpBuf, sizeof(config.tmpBuf), "Error connecting to %.128s", burl); setError();
    _stop(true);
  }
  connproc = true;
  //memset(burl, 0, MQTT_BURL_SIZE);
}
#endif

void Player::prev() {
  uint16_t lastStation = config.lastStation();
  if (config.getMode() != PM_SDCARD) {
    // WEB + DLNA: always sequential wrap
    if (lastStation <= 1) config.lastStation(config.playlistLength());
    else config.lastStation(lastStation - 1);
  } else {
    // SD: sequential unless snuffle enabled (SD-only feature)
    if (!config.store.sdsnuffle) {
      if (lastStation <= 1) config.lastStation(config.playlistLength());
      else config.lastStation(lastStation - 1);
    } else {
      config.lastStation(random(1, config.playlistLength() + 1));
    }
  }
  config.stopedSdStationId = -1;  // Reseteli a seek hez mentett SD fájl sorszámát.
  sendCommand({PR_PLAY, config.lastStation()});
}

void Player::next() {
  uint16_t lastStation = config.lastStation();
  if (config.getMode() != PM_SDCARD) {
    // WEB + DLNA: always sequential wrap
    if (lastStation >= config.playlistLength()) config.lastStation(1);
    else config.lastStation(lastStation + 1);
  } else {
    // SD: sequential unless snuffle enabled
    if (!config.store.sdsnuffle) {
      if (lastStation >= config.playlistLength()) config.lastStation(1);
      else config.lastStation(lastStation + 1);
    } else {
      config.lastStation(random(1, config.playlistLength() + 1));
    }
  }
  config.stopedSdStationId = -1;  // Reseteli a seek hez mentett SD fájl sorszámát.
  sendCommand({PR_PLAY, config.lastStation()});
}

void Player::toggle() {
  if (_status == PLAYING) {
    sendCommand({PR_STOP, 0});
  } else {
    sendCommand({PR_PLAY, config.lastStation()});
  }
}

void Player::stepVol(bool up) {
  if (up) {
    if (config.store.volume <= 100 - config.store.volsteps) setVol(config.store.volume + config.store.volsteps);
    else setVol(100);
  } else {
    if (config.store.volume >= config.store.volsteps) setVol(config.store.volume - config.store.volsteps);
    else setVol(0);
  }
}

uint8_t Player::volToI2S(uint8_t volume) {
  int vol = map(volume, 0, 100 - config.station.ovol , 0, 100);  // Módosítás "vol_step"
  if (vol > 100) vol = 100;
  if (vol < 0) vol = 0;
  return vol;
}

void Player::_loadVol(uint8_t volume) {
  setVolume(volToI2S(volume));
}

void Player::setVol(uint8_t volume) {
  _volTicks = millis();
  _volTimer = true;
  player.sendCommand({PR_VOL, volume});
}

#ifdef USE_DLNA
void Player::switchToWebPlaylist() {
  sendCommand({PR_SWITCH_PLAYLIST, 0});  // 0 = PL_SRC_WEB
}
#endif

