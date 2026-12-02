#ifndef display_h
#define display_h
#include "common.h"

#if DSP_MODEL==DSP_DUMMY
#define DUMMYDISPLAY
#endif

#ifndef DUMMYDISPLAY
class ScrollWidget;
class PlayListWidget;
class BitrateWidget;
class StationNumWidget;
class PlayModeWidget;
class StatusWidget;
class FillWidget;
class SliderWidget;
class Pager;
class Page;
class VuWidget;
class NumWidget;
class ClockWidget;
class DateWidget;
class TextWidget;
class WeatherIconWidget;
class BitmapWidget;
class RgbImageWidget;
    
class Display {
  public:
    uint16_t currentPlItem;
    uint16_t numOfNextStation;
    displayMode_e _mode;
  public:
    Display() {};
    ~Display();
    displayMode_e mode() { return _mode; }
    void mode(displayMode_e m) { _mode=m; }
    void init();
    void loop();
    void _start();
    bool ready() { return _bootStep==2; }
    // True once the display task has finished drawing the boot logo (its SPI transaction ended).
    bool bootLogoDrawn() { return _bootStep>=1; }
    void resetQueue();
    void putRequest(displayRequestType_e type, int payload=0);
    void flip();
    void invert();
    void requestReconfigure();
    void setSpeechActive(bool v);
    void setBlfadeActive(bool v);
    void setLstripActive(bool v);
    bool deepsleep();
    void wakeup();
    bool onDspTask();               // true when called from the display task
    void requestPanelRecover(uint32_t delayMs);   // any task: re-init panel + full redraw on the display task
    volatile uint32_t _panelRecoverAt = 0;
    bool _pagerBuilt = false;
    void _panelRecover();
    void _panelHwReinit();          // TFT_RST pulse + init sequence + full redraw (display task only)
    volatile bool panelAsleep = false;  // ILI9341 in SLPIN/DISPOFF (normally-white panel!)
    bool _ssWidgetsLocked = false;      // clock/date locked by an animated screensaver
    void setContrast();
    void lock()   { _locked=true; }
    void unlock() { _locked=false; }
    uint16_t width();
    uint16_t height();
  private:
    ScrollWidget *_meta, *_title1, *_plcurrent, *_weather, *_title2, *_trackpos;
    PlayListWidget *_plwidget;
    BitrateWidget *_fullbitrate;
    StationNumWidget *_stationNum = nullptr;
    PlayModeWidget   *_playMode   = nullptr;
    StatusWidget     *_speechWidget = nullptr;
    StatusWidget     *_blfadeWidget = nullptr;
    StatusWidget     *_lstripWidget = nullptr;
    FillWidget *_metabackground, *_plbackground;
    SliderWidget *_volbar, *_heapbar;
    Pager *_pager;
    Page *_footer;
    Pager* _oldPager = nullptr;
    Page*  _oldPages[4] = {nullptr,nullptr,nullptr,nullptr};
    VuWidget *_vuwidget;
    NumWidget *_nums;
    ClockWidget *_clock;
    DateWidget *_date;
    WeatherIconWidget *_weatherIcon = nullptr;
    RgbImageWidget *_stationLogo = nullptr;
    uint16_t _stationLogoW = 0;
    uint16_t _stationLogoH = 0;
    int16_t _stationLogoX = -1;
    int16_t _stationLogoY = -1;
    int16_t _stationLogoMoveW = -1;
    const uint16_t* _stationLogoLastPixels = nullptr;
    uint16_t* _stationLogoScaled = nullptr;
    char _stationLogoLastKey[9] = {0}; // 8 hex chars + NUL (or "default")
    bool _stationLogoUsedDefault = false;
    uint32_t _sdStationChangedAt = 0;
    uint32_t _sdPstartAt = 0;
    bool _trackposVisible = false;
    bool _trackposHidWeather = false;
    Page *_boot;
    TextWidget *_bootstring, *_volip, *_voltxt, *_rssi, *_bitrate;
    TextWidget* _battxt = nullptr;
    BitmapWidget* _ipIcon = nullptr;
    BitmapWidget* _btIcon = nullptr;
    BitmapWidget* _volIcon = nullptr;
    BitmapWidget* _rssiIcon = nullptr;
    BitmapWidget* _batIcon = nullptr;
    BitmapWidget* _batChgIcon = nullptr;
    bool _locked = false;
    volatile uint8_t _bootStep;   // written by the display task, polled by setup()
    void _time(bool redraw = false);
    void _apScreen();
    void _swichMode(displayMode_e newmode);
    void _restartScreensaver();
    void _restoreAfterToast();
    void _drawPlaylist();
    void _volume();
    void _title();
    void _btProgressTick();   // BT RX: elapsed/total line + slim progress bar
    bool _btProgShown = false;
    void _utf8_clean(char *s);  // modification
    void _station();
    void _drawNextStationNum(uint16_t num);
    void _createDspTask();
    void _showDialog(const char *title);
    void _buildPager();
    void _bootScreen();
    void _layoutChange(bool played);
    void _setRSSI(int rssi);
    void _beginRebuild();
    void _destroyWidgets();
    void _destroyWidgets_detached(Pager* oldPager, Page* oldPages[4]);
    void _rebuildUI();
    void _endRebuild();
    void _refreshWeatherUI();
    void _kickWeatherRefresh();
    void _updateStationLogo();
    void _layoutStationLogo();
    // SD album art removed (JPEG decode was unstable on this target).
};

#else

class Display {
  public:
    uint16_t currentPlItem;
    uint16_t numOfNextStation;
    displayMode_e _mode;
  public:
    Display() {};
    displayMode_e mode() { return _mode; }
    void mode(displayMode_e m) { _mode=m; }
    void init();
    void _start();
    void putRequest(displayRequestType_e type, int payload=0);
    void loop(){}
    bool ready() { return true; }
    bool bootLogoDrawn() { return true; }
    void resetQueue(){}
    void centerText(const char* text, uint8_t y, uint16_t fg, uint16_t bg){}
    void rightText(const char* text, uint8_t y, uint16_t fg, uint16_t bg){}
    void flip(){}
    void invert(){}
    void setContrast(){}
    bool deepsleep(){return true;}
    void wakeup(){}
    bool onDspTask(){ return true; }
    void requestPanelRecover(uint32_t){}
    volatile bool panelAsleep = false;
    void printPLitem(uint8_t pos, const char* item){}
    void lock()   {}
    void unlock() {}
    uint16_t width(){ return 0; }
    uint16_t height(){ return 0; }
  private:
    void _createDspTask();
};

#endif

extern Display display;


#endif
