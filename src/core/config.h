#ifndef config_h
#define config_h
#pragma once
#include "Arduino.h"
#include <SPI.h>
#include <SPIFFS.h>
#include <EEPROM.h>
#include "../displays/widgets/widgetsconfig.h" //BitrateFormat

#define EEPROM_SIZE       1024  //860-nál járok 2025.10.21 >> 1024 is bőven elég lesz majd
#define EEPROM_START      500
#define EEPROM_START_IR   0
#define EEPROM_START_2    10
#ifndef BUFLEN
  #define BUFLEN            170
#endif
#define PLAYLIST_PATH     "/data/playlist.csv"
#define PODCASTS_PATH     "/data/podcasts.csv"
#define PLAYLIST_PODCAST_PATH "/data/podcast_episodes.csv"
#define PLAYLIST_PODCAST_TMP_PATH "/data/podcast_episodes.tmp"
#define SSIDS_PATH        "/data/wifi.csv"
#define IR_CSV_PATH       "/data/ircodes.csv"
#define TMP_PATH          "/data/tmpfile.txt"
#define INDEX_PATH        "/data/index.dat"
#define INDEX_PODCAST_PATH "/data/index_podcast.dat"
#define INDEX_PODCAST_TMP_PATH "/data/index_podcast.tmp"

#define PLAYLIST_SD_PATH     "/data/playlistsd.csv"
#define INDEX_SD_PATH        "/data/indexsd.dat"
#ifdef USE_DLNA //DLNA mod
  #define PLAYLIST_DLNA_PATH "/data/playlist_dlna.csv"  //DLNA mod
  #define INDEX_DLNA_PATH    "/data/indexdlna.dat"     //DLNA mod

  #define REAL_PLAYL \
   (config.getMode()==PM_SDCARD ? PLAYLIST_SD_PATH : \
    config.getMode()==PM_PODCAST ? PLAYLIST_PODCAST_PATH : \
    config.store.playlistSource==PL_SRC_DLNA ? PLAYLIST_DLNA_PATH : \
    PLAYLIST_PATH)

  #define REAL_INDEX \
   (config.getMode()==PM_SDCARD ? INDEX_SD_PATH : \
    config.getMode()==PM_PODCAST ? INDEX_PODCAST_PATH : \
    config.store.playlistSource==PL_SRC_DLNA ? INDEX_DLNA_PATH : \
    INDEX_PATH)
#else
  #define REAL_PLAYL (config.getMode()==PM_WEB?PLAYLIST_PATH:(config.getMode()==PM_PODCAST?PLAYLIST_PODCAST_PATH:PLAYLIST_SD_PATH))
  #define REAL_INDEX (config.getMode()==PM_WEB?INDEX_PATH:(config.getMode()==PM_PODCAST?INDEX_PODCAST_PATH:INDEX_SD_PATH))
#endif

#define MAX_PLAY_MODE   4
#define WEATHERKEY_LENGTH 58
#define MDNS_LENGTH 24

#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  #define ESP_ARDUINO_3 1
#endif

#define CONFIG_VERSION  26

enum playMode_e : uint8_t {  //DLNA mod
  PM_WEB    = 0,
  PM_SDCARD = 1,
  PM_PODCAST = 2,
  // PM 3 reserved for DLNA UI overlay (playlistSource), not stored in play_mode.
  PM_BLUETOOTH = 4,
};


enum PlaylistSource : uint8_t {
  PL_SRC_WEB  = 0,
  PL_SRC_DLNA = 1
};

#if IR_PIN != 255
extern QueueHandle_t irQueue;
#endif

void u8fix(char *src);

void checkAllTasksStack();

struct theme_t {
  uint16_t background;
  uint16_t meta;
  uint16_t metabg;
  uint16_t metafill;
  uint16_t title1;
  uint16_t title2;
  uint16_t digit;
  uint16_t div;
  uint16_t weather;
  uint16_t vumax;
  uint16_t vumin;
  uint16_t clock;
  uint16_t clockbg;
  uint16_t seconds;
  uint16_t dow;
  uint16_t date;
  uint16_t heap;
  uint16_t buffer;
  uint16_t ip;
  uint16_t vol;
  uint16_t rssi;
  uint16_t bitrate;
  uint16_t volbarout;
  uint16_t volbarin;
  uint16_t plcurrent;
  uint16_t plcurrentbg;
  uint16_t plcurrentfill;
  uint16_t playlist[5];
};
struct config_t
{
  uint16_t  config_set; //must be 4262
  uint16_t  version;
  uint8_t   volume;
  int8_t    balance;
  int8_t    trebble;
  int8_t    middle;
  int8_t    bass;
  uint16_t  lastStation;
  uint16_t  lastDlnaStation;  //DLNA mod
  uint16_t  countStation;
  uint8_t   lastSSID;
  bool      audioinfo;
  uint8_t   smartstart;
  int8_t    tzHour;
  int8_t    tzMin;
  uint16_t  timezoneOffset;
  bool      vumeter;
  uint8_t   softapdelay;
  bool      flipscreen;
  bool      invertdisplay;
  bool      numplaylist;
  uint8_t   vuLayout = 3;      /* ------ WEB UI STYLE 0: Default, 1: StreamLine, 2: BoomBox, 3: Studio ----- */
  uint8_t   vuBarCountDef;     // 8..64
  uint8_t   vuBarGapDef;       // 0..6
  uint8_t   vuBarCountStr;     // 8..64
  uint8_t   vuBarGapStr;       // 0..6
  uint8_t   vuBarCountBbx;     // 8..64
  uint8_t   vuBarGapBbx;       // 0..6
  uint8_t   vuBarCountStd;     // 8..64
  uint8_t   vuBarGapStd;       // 0..6
  uint8_t   vuFadeSpeedDef;    // 0..10
  uint8_t   vuFadeSpeedStr;    // 0..10
  uint8_t   vuFadeSpeedBbx;    // 0..10
  uint8_t   vuFadeSpeedStd;    // 0..10
  uint8_t   vuBarHeightDef, vuBarHeightStr, vuBarHeightBbx, vuBarHeightStd;   // 5..50
  uint8_t   vuAlphaUpDef,  vuAlphaUpStr,  vuAlphaUpBbx,  vuAlphaUpStd;   // 0..100
  uint8_t   vuAlphaDnDef,  vuAlphaDnStr,  vuAlphaDnBbx,  vuAlphaDnStd;   // 0..100
  uint8_t   vuPeakUpDef,   vuPeakUpStr,   vuPeakUpBbx,   vuPeakUpStd;    // 0..100
  uint8_t   vuPeakDnDef,   vuPeakDnStr,   vuPeakDnBbx,   vuPeakDnStd;    // 0..100
  uint8_t   vuExpoDef, vuExpoStr,  vuExpoBbx,  vuExpoStd;   // expo = value/100.0f
  uint8_t   vuFloorDef, vuFloorStr, vuFloorBbx, vuFloorStd;  // % alsó küszöb (zajkapu)
  uint8_t   vuCeilDef, vuCeilStr, vuCeilBbx, vuCeilStd;   // % felső határ (headroom)
  uint8_t   vuGainDef, vuGainStr, vuGainBbx, vuGainStd;   // szorzó = value/100.0f
  uint8_t   vuKneeDef, vuKneeStr, vuKneeBbx, vuKneeStd;   // % “puha” küszöb szélesség
  uint8_t   vuMidPctDef;   // default 60  (0.6)
  uint8_t   vuMidPctStr;   // default 60  (0.6)
  uint8_t   vuMidPctBbx;   // default 60  (0.6)
  uint8_t   vuMidPctStd;   // default 60  (0.6)
  uint8_t   vuHighPctDef;  // default 80  (0.8)
  uint8_t   vuHighPctStr;  // default 80  (0.8)
  uint8_t   vuHighPctBbx;  // default 80  (0.8)
  uint8_t   vuHighPctStd;  // default 80  (0.8)
  uint16_t  vuPeakColor;  // RGB565 (pl. 0xFFFF)
  uint16_t  vuMidColor;
  uint8_t   vuMidOn; 
  uint8_t   vuPeakOn; 
  uint16_t  vuMidUserColor;
  uint16_t  vuPeakUserColor;
  uint8_t   dateFormat;   // 0..5
  uint8_t   showNameday;
  uint8_t   clockFontId;
  bool      stationLine;  // 0 = default, 1 = line
  bool      shortWeather;  // 0 = default, 1 = short
  uint8_t   monoTheme;   // 0 = normal, 1 = mono style
  uint8_t   blDimEnable;
  uint8_t   blDimLevel;  // Down level (min fényerő) százalékban
  uint16_t  blDimInterval;  // Down interval (inaktivitás idő)
  uint16_t  vuLabelBgColor;   // label háttér
  uint16_t  vuLabelTextColor; // L/R betű
  uint8_t   vuLabelHeightDef, vuLabelHeightStr, vuLabelHeightBbx, vuLabelHeightStd;   // label magasság
  uint8_t   weatherIconSet;
  uint8_t   playlistMode;
  uint8_t   stallWatchdog;
  bool      fliptouch;
  bool      dbgtouch;
  bool      dspon;
  uint8_t   brightness;
  uint8_t   contrast;
  char      sntp1[35];
  char      sntp2[35];
  bool      showweather;
  char      weatherlat[10];
  char      weatherlon[10];
  uint16_t  grndHeight;
  uint16_t  pressureSlope_x1000;  // hPa/m * 1000  (pl. 120 = 0.120)
  char      weatherkey[WEATHERKEY_LENGTH];
  uint16_t  _reserved;
  uint16_t  lastSdStation;
  bool      sdsnuffle;
  uint8_t   volsteps;
  uint16_t  encacc;
  uint8_t   play_mode;  //0 WEB, 1 SD
  uint8_t   irtlp;
  bool      btnpullup;
  uint16_t  btnlongpress;
  uint16_t  btnclickticks;
  uint16_t  btnpressticks;
  bool      encpullup;
  bool      enchalf;
  bool      enc2pullup;
  bool      enc2half;
  bool      forcemono;
  bool      i2sinternal;
  bool      rotate90;
  bool      screensaverEnabled;
  uint16_t  screensaverTimeout;
  bool      screensaverBlank;
  bool      screensaverPlayingEnabled;
  uint16_t  screensaverPlayingTimeout;
  bool      screensaverPlayingBlank;
  char      mdnsname[24];
  bool      skipPlaylistUpDown;
  char      autoStartTime[8]; /* ----- Auto On-Off Timer --format: "HH:MM--- */
  char      autoStopTime[8];  /* ----- Auto On-Off Timer --format: "HH:MM--- */
  uint8_t   ttsEnabled;          // 0/1
  uint8_t   ttsInterval;  // 15..240
  char      ttsDndStart[8]; 
  char      ttsDndStop[8]; 
  bool      ttsDuringPlayback;
  bool      clockFontMono;
  uint8_t   metaStNameSkip;
  uint8_t   directChannelChange;        // 0/1
  uint8_t   stationsListReturnTime;     // 2..30 sec
  uint8_t   hours12;        // 0/1
  uint16_t  abuff;
  bool      telnet;
  bool      watchdog;
  uint16_t  timeSyncInterval;
  uint16_t  timeSyncIntervalRTC;
  uint16_t  weatherSyncInterval;
  uint8_t   playlistSource; 
  uint8_t   lastPlayedSource;
  // ledstrip plugin settings (2 reserved byte felhasználva + 2 új)
  uint8_t   lsEnabled;       // 0=off, 1=on
  uint8_t   lsSsEnabled;     // screensaver alatt is fusson: 0=off, 1=on
  uint8_t   lsModel;         // 0=VU (default), további modellek később
  uint8_t   lsBrightness;    // 0..100 (%)

  // Added at the end on purpose so older EEPROM layouts stay compatible.
  // Absolute file position for SD resume (0 = disabled).
  uint32_t  lastSdResumePos;

  // Output device persistence (fork extension).
  // 0 = internal speaker/amp, 1 = BT companion (Classic-BT A2DP TX).
  uint8_t   outputDevice;
  // Remember last volume per output so switching feels instant.
  uint8_t   volumeSpeaker;
  uint8_t   volumeBt;

  // Podcast mode: remember the last selected episode index.
  // Kept separate from `lastStation` so podcast browsing doesn't clobber radio.
  uint16_t  lastPodcastStation;

  // Podcast mode: unix epoch (seconds) of last successful RSS index/build.
  // Used to throttle re-indexing when switching into Podcast mode.
  uint32_t  lastPodcastIndexEpoch;

  // Bi-amp DSP (fork extension; runtime-configurable via MQTT).
  // These are NO-OPs unless the firmware is built with BIAMP_ENABLE=1.
  uint8_t   biampEnable;         // 0/1
  uint8_t   biampLowOnLeft;      // 0/1  (1 => low->L, high->R)
  uint16_t  biampCrossoverHz;    // e.g. 2500
  // Extra tweeter protection high-pass on the *high* channel only.
  // 0 disables. 2 = add a 2nd-order (12 dB/oct) HP. 4 = add a 4th-order (24 dB/oct) HP.
  uint8_t   biampTweeterHpOrder; // 0/2/4
  uint16_t  biampTweeterHpHz;    // e.g. 3500

  // Runtime mono fold-down (stereo -> mono). Independent of BIAMP.
  // 0 = stereo (default), 1 = mono.
  uint8_t   forceMono;

  // NeoStatus LED runtime knobs (EEPROM-compatible fields).
  // neoStatusBrightnessPct: 0..100 (MQTT slider). 0% must turn LEDs fully off.
  uint8_t   neoStatusBrightnessPct;
  // neoStatusFollowScreen: 0/1 (MQTT switch). Scales within neoStatusBrightnessPct.
  uint8_t   neoStatusFollowScreen;

  // Ambient light sensor (ALS) auto-brightness (Backlight plugin).
  // If 1: automatically adjust backlight toward target from ALS.
  uint8_t   alsEnable;
  // Brightness bounds for ALS mapping (percent).
  uint8_t   alsMinPct;
  uint8_t   alsMaxPct;
  // Update interval (ms) for ALS reads (e.g. 1000).
  uint16_t  alsUpdateMs;
  // Smoothing alpha 0..100 (higher = faster response).
  uint8_t   alsAlphaX100;
  // Gamma x100 (e.g. 60 = 0.60). <100 brighter at low lux; >100 darker at low lux.
  uint8_t   alsGammaX100;
  // Lux clamp (x10) for BH1750 mapping (e.g. 10=1.0 lux, 8000=800.0 lux).
  uint16_t  alsLuxMin_x10;
  uint16_t  alsLuxMax_x10;

  // Screensaver visual style (0=clock, 1=fluid, 2=GoL). Animated styles use PSRAM on ILI9341 builds.
  uint8_t   screensaverStyle;
  // GoL palette: 0..6 = white/rainbow/heatmap/neon/plasma/fire; 7 = rotate style on auto-reseed.
  uint8_t   screensaverGolStyle;
  // Now-playing overlay on screensavers: visible duration in seconds (2..30).
  uint8_t   screensaverNpDuration;
};

#if IR_PIN != 255
struct IRCommand {
    int irBtnId;
    int irBankId;
    bool hasBtnId;
    bool hasBank;
};

struct ircodes_t {
    uint64_t irVals[20][3];
};
#endif

struct station_t
{
  // Stable station name from the playlist (used for lookups like SPIFFS logos).
  // `name` may be updated at runtime from ICY metadata.
  char playlistName[BUFLEN];
  char name[BUFLEN];
  char url[BUFLEN];
  char title[BUFLEN];
  uint16_t bitrate;
  int  ovol;
};

struct neworkItem
{
  char ssid[30];
  char password[40];
};

class Config {
  public:
/* ----- Auto On-Off Timer --original in private class--- */
    template <class T>
    int eepromWrite(int ee, const T& value) {
        const uint8_t* p = (const uint8_t*)(const void*)&value;
        int i;
        for (i = 0; i < sizeof(value); i++)
            EEPROM.write(ee++, *p++);
        EEPROM.commit();
        return i;
    }

    template <class T>
    int eepromRead(int ee, T& value) {
        uint8_t* p = (uint8_t*)(void*)&value;
        int i;
        for (i = 0; i < sizeof(value); i++)
            *p++ = EEPROM.read(ee++);
        return i;
    }
/* ----- Auto On-Off Timer --original in private class--- */
    config_t store;
    station_t station;
    theme_t   theme;
#if IR_PIN != 255
    int       irBtnId;
    uint8_t   irBankId;
    ircodes_t ircodes;
#endif
    BitrateFormat configFmt = BF_UNKNOWN;
    neworkItem ssids[5];
    uint8_t ssidsCount;
    uint16_t sleepfor;
    uint32_t sdResumePos;
    uint16_t stopedSdStationId = -1; // "módosítás" új változó a player.stop ad neki értéket.
    bool     emptyFS;
    uint16_t vuRefLevel;
    uint16_t screensaverTicks;
    uint16_t screensaverPlayingTicks;
    bool     isScreensaver;
    int      newConfigMode;
    // Play mode to restore when leaving PM_BLUETOOTH via MODE double-click (not persisted).
    uint8_t  playModeBeforeBluetooth = PM_WEB;
    char      tmpBuf[BUFLEN];
    char     tmpBuf2[BUFLEN];
    char       ipBuf[16];
    char _stationBuf[BUFLEN/2];
    // (podcast selection is now persisted in store.lastPodcastStation)
  public:
    Config() {};
    //void save();
#if IR_PIN!=255
    void saveIR();
    bool exportIR();
    bool importIR();
#endif
    void init();
    void loadTheme();
    void loadThemeFromHFile();  /* ------------------myTheme webUI upload---------------*/
    void applyThemeColor(const String& name, uint16_t color); /* ------------------myTheme webUI upload---------------*/
    uint8_t setVolume(uint8_t val);
    void saveVolume();
    void setTone(int8_t bass, int8_t middle, int8_t trebble);
    void setBalance(int8_t balance);
    uint8_t setLastStation(uint16_t val);
    uint8_t setCountStation(uint16_t val);
    uint8_t setLastSSID(uint8_t val);
    void setTitle(const char* title);
    void setStation(const char* station);
    void escapeQuotes(const char* input, char* output, size_t maxLen);
    bool parseCSV(const char* line, char* name, char* url, int &ovol);
    bool parseJSON(const char* line, char* name, char* url, int &ovol);
    bool parseWsCommand(const char* line, char* cmd, char* val, uint8_t cSize);
    bool parseSsid(const char* line, char* ssid, char* pass);
    bool loadStation(uint16_t station);
    bool initNetwork();
    bool saveWifi();
    void setTimeConf();
    bool saveWifiFromNextion(const char* post);
    void setSmartStart(uint8_t ss);
    void setBitrateFormat(BitrateFormat fmt) { configFmt = fmt; }
    void initPlaylist();
    void indexPlaylist();
    void initPodcastPlaylist();
    void indexPodcastPlaylist();
#ifdef USE_DLNA //DLNA mod
    void indexDLNAPlaylist();
    void initDLNAPlaylist();
    bool resumeAfterModeChange;
    bool isBooting;
#endif
    void initSDPlaylist();
    void changeMode(int newmode=-1);
    void toggleMode(); //DLNA mod
    void applyPlayModeStrings();
    void refreshPlayModeDisplay();
    void startBluetoothRxSession();
    uint16_t playlistLength();
    uint32_t playlistGen() const { return _plGen; }
    void     playlistChanged() { _plGen++; _plLenAt = 0; }
    volatile bool sdForceReindex = false;
    uint16_t lastStation(){
#ifdef USE_SD
      if (getMode() == PM_SDCARD) return store.lastSdStation;
#endif
      if (getMode() == PM_PODCAST) return store.lastPodcastStation;
#ifdef USE_DLNA
      if (store.playlistSource == PL_SRC_DLNA) return store.lastDlnaStation;
#endif
      return store.lastStation;
    }
    void lastStation(uint16_t newstation){
#ifdef USE_SD
      if (getMode() == PM_SDCARD) {
        saveValue(&store.lastSdStation, newstation);
        return;
      }
#endif
      if (getMode() == PM_PODCAST) {
        saveValue(&store.lastPodcastStation, newstation);
        return;
      }
#ifdef USE_DLNA
      if (store.playlistSource == PL_SRC_DLNA) {
        saveValue(&store.lastDlnaStation, newstation);
        return;
      }
#endif
      saveValue(&store.lastStation, newstation);
    }
    char * stationByNum(uint16_t num);
    void setTimezone(int8_t tzh, int8_t tzm);
    void setTimezoneOffset(uint16_t tzo);
    uint16_t getTimezoneOffset();
    void setBrightness(bool dosave=false);
    void setBrightnessRaw(uint8_t percent);
    void setDspOn(bool dspon, bool saveval = true);
    void sleepForAfter(uint16_t sleepfor, uint16_t sleepafter=0);
    void bootInfo();
    void doSleepW();
    void setSnuffle(bool sn);
    uint8_t getMode() { return store.play_mode/* & 0b11*/; }
    void initPlaylistMode();
    void reset();
    void enableScreensaver(bool val);
    void setScreensaverTimeout(uint16_t val);
    void setScreensaverBlank(bool val);
    void setScreensaverPlayingEnabled(bool val);
    void setScreensaverPlayingTimeout(uint16_t val);
    void setScreensaverPlayingBlank(bool val);
    void setScreensaverStyle(uint8_t val);
    void setScreensaverGolStyle(uint8_t val);
    void setScreensaverNpDuration(uint8_t val);
    // Power/MODE triple-tap: off -> clock -> gol -> fluid -> off (persists like the web UI).
    void cycleScreensaverMode();
    void setSntpOne(const char *val);
    void setShowweather(bool val);
    void setShowlogos(bool val);
    bool getShowlogos() const;
    void setWeatherKey(const char *val);
    void setSDpos(uint32_t val);
#if IR_PIN!=255
    void setIrBtn(int val);
#endif
    void resetSystem(const char *val, uint8_t clientId);
    bool spiffsCleanup();
    void waitConnection();
    char * ipToStr(IPAddress ip);
    bool prepareForPlaying(uint16_t stationId);
    void configPostPlaying(uint16_t stationId);
    FS* SDPLFS(){ return _SDplaylistFS; }
    bool isRTCFound(){ return _rtcFound; };
    template <typename T>
    size_t getAddr(const T *field) const {
      return (size_t)((const uint8_t *)field - (const uint8_t *)&store) + EEPROM_START;
    }
    template <typename T>
    void saveValue(T *field, const T &value, bool commit=true, bool force=false){
      if(*field == value && !force) return;
      *field = value;
      size_t address = getAddr(field);
      EEPROM.put(address, value);
      if(commit)
        EEPROM.commit();
    }
    void saveValue(char *field, const char *value, size_t N, bool commit=true, bool force=false) {
      if (strcmp(field, value) == 0 && !force) return;
      strlcpy(field, value, N);
      size_t address = getAddr(field);
      size_t fieldlen = strlen(field);
      for (size_t i = 0; i <=fieldlen ; i++) EEPROM.write(address + i, field[i]);
      if(commit)
        EEPROM.commit();
    }
    uint32_t getChipId(){
      uint32_t chipId = 0;
      for(int i=0; i<17; i=i+8) {
        chipId |= ((ESP.getEfuseMac() >> (40 - i)) & 0xff) << i;
      }
      return chipId;
    }
  private:
    //template <class T> int eepromWrite(int ee, const T& value);  /* ----- Auto On-Off Timer --original in private class--- */
    //template <class T> int eepromRead(int ee, T& value);  /* ----- Auto On-Off Timer --original in private class--- */
    bool _bootDone;
    bool _rtcFound;
    FS* _SDplaylistFS;
    void setDefaults();
    static void doSleep();
    uint16_t color565(uint8_t r, uint8_t g, uint8_t b);
    void _setupVersion();
    void _initHW();
    bool _isFSempty();
    uint16_t _randomStation(){
      randomSeed(esp_random() ^ millis());
      uint16_t station = random(1, store.countStation);
      return station;
    }
  private:
    uint32_t _plGen = 1;
    uint32_t _plLenAt = 0;
    uint16_t _plLenVal = 0;
    uint8_t  _plLenMode = 0xFF;
};

extern Config config;

#if DSP_HSPI || TS_HSPI || VS_HSPI
extern SPIClass  SPI2;
#endif

#define REF_BY_LAYOUT(store, field, ly) \
  ((ly)==1 ? (store).field##Str : (ly)==2 ? (store).field##Bbx : (ly)==3 ? (store).field##Std : (store).field##Def)

#endif
