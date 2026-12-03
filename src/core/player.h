#ifndef player_h
#define player_h

#include "../audioI2S/Audio.h"  //"audio_change"

#ifndef MQTT_BURL_SIZE
  #define MQTT_BURL_SIZE  512
#endif

#ifndef PLQ_SEND_DELAY
  #define PLQ_SEND_DELAY pdMS_TO_TICKS(1000) //portMAX_DELAY
#endif

enum playerRequestType_e : uint8_t { PR_PLAY = 1, PR_STOP = 2, PR_PREV = 3, PR_NEXT = 4, PR_VOL = 5, PR_CHECKSD = 6, PR_VUTONUS = 7, PR_BURL = 8, PR_TOGGLE = 9, PR_SWITCH_PLAYLIST = 10 }; //DLNA mod
struct playerRequestParams_t
{
  playerRequestType_e type;
  int payload;
};

enum plStatus_e : uint8_t{ PLAYING = 1, STOPPED = 2 };

void player_boostHardOff(bool holdThroughSleep);
/* GPIO only; safe from a static constructor. Both rails off, sleep holds released. */
void player_audioRailsEarlyOff();

class Player: public Audio {
  private:
    uint32_t    _volTicks;   /* delayed volume save  */
    bool        _volTimer;   /* delayed volume save  */
    uint32_t    _resumeFilePos;
    plStatus_e  _status;
    bool        _speakerForceMuted = false;
    bool        _speakerUnmutePending = false;
    uint32_t    _speakerUnmuteAtMs = 0;
    // Podcast resume: UI hint so the on-screen counter doesn't flash "00:00"
    // while the decoder applies an HTTP range seek.
    uint32_t    _podcastResumeHintSec = 0;
    uint32_t    _podcastResumeHintUntilMs = 0;
    //char        _plError[PLERR_LN];
  private:
    void _stop(bool alreadyStopped = false);
    void _play(uint16_t stationId);
    void _loadVol(uint8_t volume);
    bool _hasError;
  public:
    bool lockOutput = true;
    bool resumeAfterUrl = false;
    volatile bool connproc = true;
    uint32_t sd_min, sd_max;
    #ifdef MQTT_ROOT_TOPIC
    char      burl[MQTT_BURL_SIZE];  /* buffer for browseUrl  */
    #endif
  public:
    volatile int16_t pendingPlayStation;
    volatile uint32_t pendingPlayAt;
    Player();
    void init();
    void loop();
    void checkAutoStartStop();  /* -------- Auto On-Off Timer -------- */
    void initHeaders(const char *file);
    void setError();
    void setError(const char *e);
    //bool hasError() { return strlen(_plError)>0; }
    void sendCommand(playerRequestParams_t request);
    void resetQueue();
    #ifdef MQTT_ROOT_TOPIC
    void browseUrl();
    #endif
    bool remoteStationName = false;
    plStatus_e status() { return _status; }
    void prev();
    void next();
    void toggle();
    void stepVol(bool up);
    void setVol(uint8_t volume);
    uint8_t volToI2S(uint8_t volume);
    void stopInfo();
    void setOutputPins(bool isPlaying);
    void setSpeakerForceMuted(bool v);
    void scheduleSpeakerUnmute(uint32_t delayMs);
    bool speakerForceMuted() const { return _speakerForceMuted; }
    bool releaseI2sBusToCompanion();
    bool reclaimI2sBusFromCompanion();
    void setResumeFilePos(uint32_t pos) { _resumeFilePos = pos; }
    uint32_t podcastResumeHintSec() const {
      if (_podcastResumeHintUntilMs == 0) return 0u;
      const uint32_t now = millis();
      // Show hint while now <= until (wrap-safe).
      return ((uint32_t)(_podcastResumeHintUntilMs - now) < 0x80000000u) ? _podcastResumeHintSec : 0u;
    }
    #ifdef USE_DLNA
    void switchToWebPlaylist();  // Switch from DLNA back to web playlist
    #endif
};

extern Player player;

// Audio perf telemetry (updated from Player::loop). Used by UI throttles.
extern volatile uint32_t g_audioLoopUsLast;
extern volatile uint32_t g_audioLoopUsAvg;

extern __attribute__((weak)) void player_on_start_play();
extern __attribute__((weak)) void player_on_stop_play();
extern __attribute__((weak)) void player_on_track_change();
extern __attribute__((weak)) void player_on_station_change();

#endif
