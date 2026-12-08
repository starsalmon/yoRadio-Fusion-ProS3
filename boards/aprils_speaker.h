/* April's Speaker: Unexpected Maker FeatherS3[D] (ESP32-S3, 16 MB QSPI flash, 8 MB QSPI PSRAM)
 * + Pimoroni Pirate Audio 3W Amp HAT (ST7789 240x240, 2x MAX98357A I2S DAC+3 W amp, 4 buttons)
 * + microSD breakout on the display's SPI bus + Node ESP32 BT companion.
 *
 *   pio run -e aprils-speaker                 build
 *   pio run -e aprils-speaker -t upload       (refused unless upload_port is the FeatherS3 and it is the
 *                                              only Espressif USB device, see platformio_private.ini.example)
 * Pins: running in the hand-wired speaker (7 Dec 2026); the PCB is not laid out yet. Table + reasons:
 * docs/APRILS_SPEAKER.md. Schematic/PCB reference (power tree, net list): docs/APRILS_SPEAKER_HARDWARE.md.
 * Board is the FeatherS3[D] (2025 UM pinout card), not the original FeatherS3. Header GPIOs are
 * the same set: 0, 1, 3, 5, 6, 7, 8, 9, 10, 11, 12, 14, 17, 18, 33, 35, 36, 37, 38, 43, 44.
 * Header pad 13 is LDO2 3V3 out, NOT GPIO13. GPIO13 is still the onboard blue LED (not broken out).
 * Onboard only: IO4 ALS, IO34 VBUS, IO39 LDO2 EN, IO40 RGB, IO41 antenna switch (LOW=onboard,
 * HIGH=u.FL; leave alone), USB 19/20, straps 45/46. IO2 is the MAX17048 INT line, not a VBAT ADC.
 * IO15/IO16 are on the vertical STEMMA QT (LDO2) only. Strapping on the header: IO0 (BOOT) and IO3
 * (AMP_EN). AMP_EN is GPIO3 (HAT pin 22). LDO2 (GPIO39) is ON whenever the Feather is awake
 * (3V3_2 powers the HAT 3V3, IMU, SD card and Node, and enables the 5 V boost through its SHDN pin).
 * 3V3_1 (LDO1) feeds nothing external.
 * Node EN is not wired; the Node is powered only from 3V3_2. A reset is a 3V3_2 power-cycle. The Node is flashed off-board over its own USB (no Feather bridge, no PCB UART0 header).
 * Node IO0 (boot) is GPIO7 (open-drain, released / high-Z at boot so the Node starts its app).
 * GPIO15 is unused. GPIO41 RF switch is driven HIGH for the u.FL antenna when
 * APRIL_USE_EXTERNAL_ANTENNA is 1. Flash 16 MB QSPI, PSRAM 8 MB QSPI — same as PlatformIO board
 * um_feathers3 (no um_feathers3d board exists yet).
 */
#ifndef boards_aprils_speaker_h
#define boards_aprils_speaker_h

#define SHOW_LOGOS_DEFAULT 1

#define L10N_LANGUAGE EN
#define CLOCK_TTS_LANGUAGE "en"

/******************************************/
/* FeatherS3 LDO2 (3V3_2): IO39 HIGH enables it. It powers the HAT 3V3 (pins 1 + 17), the MPU6050, the
 * microSD card, the Node, the onboard RGB LED, and the Pololu S7V8F5 boost SHDN pin (direct, with a
 * 4.7 k pulldown to GND), so LDO2 off also cuts 5 V. April: ON for the whole awake period (audio
 * included), including when BT is idle. Driven LOW and pad-held in doSleep / doSleepW, so nothing on
 * 3V3_2 draws in deep sleep. AMP_EN waits AMP_EN_AFTER_BOOST_MS after LDO2 rises.
 * UART TX and Node IO0 are high-Z while LDO2 is off so they cannot back-power the Node. */
#define LDO2_ENABLE   39
/* Infineon BGS12WN6 RF switch (onboard, not a header pin): LOW = chip antenna, HIGH = u.FL.
 * Driven HIGH as early as the static constructor, before WiFi init. Set to 0 to use the chip ant. */
#define RF_SWITCH     41
#ifndef APRIL_USE_EXTERNAL_ANTENNA
  #define APRIL_USE_EXTERNAL_ANTENNA 1
#endif
/******************************************/
/* Battery: FeatherS3[D] has a MAX17048 fuel gauge on I2C1 (SDA 8 / SCL 9, same bus as the MPU),
 * ALRT/INT on GPIO2 (not a VBAT ADC divider — that was the original FeatherS3 only). 5 V presence
 * is still GPIO34. Do not define BATTERY_ADC_PIN, or the MAX17048 path is skipped. */
#define BATTERY_ENABLED 1
#define BATTERY_INT     2
#define BATTERY_VOLT_EMPTY 3.30f
#define BATTERY_VOLT_FULL  4.20f
#define CHARGE_SENSE_PIN 34
/* Battery icon + % are in the 240x240 footer (MAX17048). Do not define HIDE_BAT — the widget
 * path is #ifndef HIDE_BAT, so HIDE_BAT 0 would still hide it. Bolt overlays the icon when USB/charging. */
#define FOOTER_BATTERY_COLORIZE 1
#define HIDE_DATE 1             /* clock framebuffer is digits only; DateWidget draws the date under it */

/******************************************/

#define NEOSTATUS_ENABLE 1
#define LED_BUILTIN_S3    255
#define USE_BUILTIN_LED false
/******************************************/

/*****************************************/
// Pirate Audio: ST7789 240x240
#define DSP_MODEL DSP_ST7789_240
#define ROTATE_90 true
/* Adafruit rotation 0-3. Enclosure needs +90 deg CW from Pimoroni default (rot 1).
 * 240x240 sits on 240x320 GRAM: rotation 0/1 use a 80-pixel row offset, 2/3 use 0
 * (Adafruit defaults). Do not force TFT_ROW_OFFSET=0 on both starts or a flip chops
 * 80 pixels. */
#define TFT_ROTATION 2
/* TFT_ROTATION is the BASE rotation: web "flip screen" adds 2, MPU auto-rotate adds quarter turns. */
/* MPU6050 auto-rotate, all four directions (square panel reuses the 240x240 layout).
 * SDA GPIO8, SCL GPIO9 (FeatherS3[D] I2C1 / horizontal STEMMA QT; the MPU VCC is on 3V3_2). The MAX17048 fuel gauge
 * is on this same bus, so the MPU uses Wire (ORIENT_WIRE), not a second controller on the same
 * pins. Buttons A/X/Y/B are remapped so the role follows the screen corner. Axis/direction
 * calibration needs a bench check. */
#define ORIENT_ENABLE        1
#define ORIENT_SDA           8
#define ORIENT_SCL           9
#define ORIENT_WIRE          Wire
#define ORIENT_ALL_FOUR      1
#define ORIENT_REMAP_BUTTONS 1
/* Measured at the upright rest pose ([ORIENT] raw log): X=+0.09 Y=+0.00 Z=+0.95 g.
 * The IMU sits flat (1 g on sensor Z, screen vertical). V stays Z so Fluid settles to the screen
 * bottom and atan2(H, V) is stable (V is the ~1 g axis, not the near-zero one). Cain: X and Y
 * needed to be swapped vs the first map (H=X, N=Y) — H is sensor Y, N is sensor X. At rest that
 * is H≈0, V≈+0.95, N≈+0.09, so the flat gate (|N|>0.8 g or plane < 0.5 g) does not trip and the
 * tilt angle is ~0° (quarter 0). ORIENT_INVERT_X flips only the mapped H sign (Fluid left/right
 * and the auto-rotate tilt angle). V and N are unchanged, so the water still settles to the
 * bottom. At rest H≈0, so the angle stays ~0° / quarter 0. Cain confirmed left/right was inverted;
 * set this back to 0 if the side-to-side sign is wrong after the swap. */
#define ORIENT_H_AXIS        1   /* sensor Y */
#define ORIENT_V_AXIS        2   /* sensor Z */
#define ORIENT_N_AXIS        0   /* sensor X */
#define ORIENT_AXIS_SWAP     0
#define ORIENT_INVERT_X      1
#define ORIENT_INVERT_Y      0
#define ORIENT_RAW_LOG       1   /* serial: raw accel + angle when it moves (or every 5 s) */
#define ORIENT_QUARTER_DIR   1
/* Resting pose is IMU quarter 0 (and is used even before/without a detected MPU).
 * Cain: that pose is the default orientation but the screen needed a 180° flip.
 * Offset the applied quarter so display.flip() and button remap both follow, without
 * changing TFT_ROTATION (which would not remap the buttons). Other tilts stay +90°. */
#define ORIENT_QUARTER_OFFSET 2
/* Screensaver (Fluid) gravity also follows the web "flip screen" half turn (DspCore::flip adds it). */
#define ORIENT_GRAVITY_FOLLOWS_FLIP 1
/* Fluid: ~60% of the original water (1240 → 760 particles). Width stays 0.88; height 0.41
 * yields 40x19 = 760 on the 34x34 grid (the closest packing to 744; 0.40 would be 720).
 * Fallback 30x30 is 35x16 = 560. */
#define FLUID_INITIAL_FILL_HEIGHT 0.41f
#define FLUID_MAX_PARTICLES 800u
#define FLUID_FALLBACK_MAX_PARTICLES 640u
/*****************************************/
/* Display + SD on the FeatherS3's default SPI (SCK 36 / MOSI 35 / MISO 37, variant defaults), the
 * same shared-bus path as the ProS3 (SPI.begin() in sdpark_boot, no DSP_HSPI / SPI2). */
#define APRIL_SS_SPI_HZ 40000000UL  /* TFT clock only while Game of Life / Fluid is on screen (halves the full-frame push); remove to stay at 20 MHz */
#define TFT_SPI_FREQ 20000000UL  /* shared with SD; 20 MHz is the conservative shared-bus rate (ProS3 bench-proven) */
/* TFT_COL_OFFSET / TFT_ROW_OFFSET are intentionally not defined: 240x240 uses 80/0. */

/*****************************************/
/* FeatherS3 pin map */
#define TFT_CS  38              /* non-RTC pin: RTC pins are kept for buttons */
#define TFT_DC  33              /* non-RTC */
#define TFT_RST -1              /* Pirate Audio has no panel reset */
#define BRIGHTNESS_PIN 10       /* backlight PWM */
#define I2S_BCLK 17
#define I2S_LRC  18
#define I2S_DOUT 14             /* no MCLK needed (MAX98357A) */

/* Pirate Audio buttons (active low; internal pull-ups, no external ones assumed). All on RTC GPIOs so any can wake from deep sleep. */
#define BTN_LEFT    5           /* HAT A */
#define BTN_RIGHT   6           /* HAT B */
#define BTN_CENTER  12          /* HAT X - select (Pi pin 36) */
#define BTN_MODE    11          /* HAT Y - mode   (Pi pin 18; old HATs: pin 38) */
/* yoRadio default: LEFT=vol-, RIGHT=vol+ - invert so A=up, B=down (volume screen only) */
#define BTN_VOLUME_INVERT_LR 1
/* Station / playlist / SD list scroll: A (top-left of the displayed screen) = up = previous item,
 * B (bottom-left) = down = next item. This was inverted (A moved the cursor down); it is now plain
 * yoRadio LEFT=previous / RIGHT=next. A/B are button *roles* (orient_remapButton), so this holds in
 * all four screen orientations. Volume keeps BTN_VOLUME_INVERT_LR above. */
#define BTN_STATIONS_INVERT_LR 0

/* NeoStatus on the FeatherS3's onboard RGB LED (GPIO40, powered from LDO2) */
#define BUILTIN_NEOPIXEL_PIN 40
#define BUILTIN_NEOPIXEL_BOOT_BRIGHTNESS 32

/* microSD breakout: CS 1, SCK/MOSI/MISO shared with the TFT (36/35/37) */
#define SDC_CS       1
#define SD_SHARE_TFT_SPI 1
#define SD_FORCE_REINDEX 0   /* set 1 once to force a full card rescan */

/* BT companion (NodeMCU-32S 38-pin running BT-A2DP-Source-HiGrow env nodemcu32s_bt_companion):
 * A2DP receive (phone -> speaker, I2S bus handover like the ProS3) and send (speaker -> BT amp).
 * UART is UART1 (GPIO matrix) on the UART0 pads: TX GPIO43 -> Node RX GPIO16, RX GPIO44 <- Node TX
 * GPIO17. The console stays USB CDC. The S3 ROM still prints its reset banner on GPIO43, so the
 * Node will see a brief burst of 115200 baud junk on every Feather reset (same as the ProS3/HiGrow
 * link); EN/IO0 are not on 43/44, so that burst cannot glitch them. Node EN is not connected. Node IO0
 * is GPIO7 on the long header (open-drain): a 5 ms low pulse wakes the Node from deep sleep, otherwise it
 * is released / high-Z so the Node's IO0 pull-up boots the app. There is no Feather flash bridge
 * (/set?nodeflash=1 is not handled) and no PCB UART0 header; flash the Node off-board over its own USB.
 * GPIO15 is unused. The Node is powered from 3V3_2 (LDO2). */
#define BT_COMPANION_ENABLE 1
#define BT_COMPANION_UART_PORT 1
#define BT_COMPANION_UART_BAUD 115200
#define BT_COMPANION_UART_TX   43   /* -> Node RX2 GPIO16 */
#define BT_COMPANION_UART_RX   44   /* <- Node TX2 GPIO17 */
#define BT_COMPANION_WAKE_PIN  255  /* no dedicated wake wire; Node wake is the GPIO7 -> Node IO0 pulse (APRIL_NODE_WAKE_PULSE_MS) */
#define BT_COMPANION_NODE_EN_PIN   255 /* EN is not connected; reset = LDO2 (3V3_2) power-cycle */
#define BT_COMPANION_NODE_BOOT_PIN 7   /* -> Node IO0 (boot), open-drain: low = download, released/high-Z at boot */
#define BT_COMPANION_WAKE_PULSE_MS 600   /* unused on April (HiGrow/ProS3 only); see APRIL_NODE_WAKE_PULSE_MS */
/* Node deep-sleep wake: the Node sleeps on EXT0 GPIO0 (active LOW, RTC pull-up + board 10k). To wake
 * it the Feather pulls GPIO7 (open-drain, Node IO0) LOW for APRIL_NODE_WAKE_PULSE_MS then releases it
 * to high-Z. Keep it SHORT (2..10 ms): if IO0 is still low when the Node's wake reset samples the boot
 * strap it enters download mode. Never use the 600 ms pulse, never cycle LDO2 to wake. Tune on the bench. */
#ifndef APRIL_NODE_WAKE_PULSE_MS
  #define APRIL_NODE_WAKE_PULSE_MS 5
#endif
#ifndef APRIL_NODE_PING_MS
  #define APRIL_NODE_PING_MS 300          /* "already awake?" PING timeout before pulsing */
#endif
#ifndef APRIL_NODE_WAKE_WAIT_MS
  #define APRIL_NODE_WAKE_WAIT_MS 1800    /* after a pulse: wait this long for READY/PONG, then retry once */
#endif
#ifndef APRIL_NODE_SLEEP_SETTLE_MS
  #define APRIL_NODE_SLEEP_SETTLE_MS 1500 /* after sending SLEEP, let the Node finish shutting down before re-waking */
#endif
#define BT_RX_VOL_GAIN_PCT 100
#define BT_COMPANION_SINK_NAME "HiFi-IIS"
#define BT_COMPANION_RX_LOCAL_NAME "April's Speaker"
/*****************************************/

/*****************************************/
// Pirate Audio buttons (active low)
#define ENC_BTNL 255
#define ENC_BTNR 255
#define ENC_BTNB 255
#define ENC_INTERNALPULLUP true

#define BTN_INTERNALPULLUP true   /* internal (RTC) pull-ups, kept powered in sleep; external pull-ups on 3V3_2 are unconfirmed */
/* Do not redefine BTN_LEFT/RIGHT/MODE/CENTER here — pins are in the map above. */
//#define BTN_LEFT    255
//#define BTN_RIGHT   255
//#define BTN_MODE    255
#define BTN_UP      255
#define BTN_DOWN    255

#define MODE_BUTTON_LED_PIN 255
#define MODE_BUTTON_LED_ACTIVE_HIGH 1
/********************************************/

/********************************************/
#define BIAMP_ENABLE 0          /* software DSP bi-amp — off (hardware bi-amp via L/R amp) */
/* 5 V boost (Pololu S7V8F5 / reg09b): not GPIO-driven (BOOST_EN_PIN 255). Its SHDN pin is wired
 * to LDO2 3V3_2 (direct, with a 4.7 k pulldown to GND), so sleep (LDO2 off) also cuts 5 V (works,
 * confirmed 7 Dec 2026). AMP_EN waits AMP_EN_AFTER_BOOST_MS after LDO2 is up, then the usual
 * AMP_EN_AFTER_I2S_MS, so 5 V is up before the amp is enabled.
 * Override with -DBOOST_EN_PIN=<gpio> only if a separate enable pin is wired later. */
#ifndef BOOST_EN_PIN
  #define BOOST_EN_PIN 255
#endif
#ifndef BOOST_EN_ON
  #define BOOST_EN_ON  HIGH
#endif
/* Pirate Audio 3W amp / DAC enable: HAT pin 22 (BCM25) on Feather GPIO3 (header, JTAG-source strap
 * only if that eFuse is set; UM default is not). Pimoroni: "must be driven high to enable the DAC."
 * Active HIGH (AMP_EN_ON). The MAX98357A SD_MODE pin has an internal pulldown; a 1k pulldown to GND
 * on AMP_EN is fine and keeps the amp off at reset until the early constructor drives GPIO3 LOW.
 * Sequencing: amp on only after I2S clocks are running (setOutputPins(true) after connect, plus
 * AMP_EN_AFTER_I2S_MS); amp off before I2S is stopped; also off before deep sleep.
 * GPIO13 is NOT a header pin (onboard LED only). Not 8/9 (MPU), 43/44 (UART), or 0/19/20/45/46. */
#ifndef AMP_EN_PIN
  #define AMP_EN_PIN 3
#endif
#ifndef AMP_EN_ON
  #define AMP_EN_ON  HIGH
#endif
#ifndef AMP_EN_AFTER_I2S_MS
  #define AMP_EN_AFTER_I2S_MS  50
#endif
#ifndef AMP_EN_AFTER_BOOST_MS
  #define AMP_EN_AFTER_BOOST_MS  AMP_EN_AFTER_I2S_MS
#endif
/* GPIO44 is UART RX only. Do not reuse the old single MUTE/boost pin. */
#define MUTE_PIN  255
#define MUTE_VAL  LOW
/********************************************/

/*****************************************/
#define IR_PIN 255
/*****************************************/

/*****************************************/
#define SDSPISPEED 10000000
#define SD_ALBUM_ART_ENABLE 0
/*****************************************/

/********************************************/
#define SD_AUTORESUME_ON_MODE_SWITCH 1
#define TRACKPOS_IN_VU_SLOT 1   /* 240x240: SD/podcast track time sits where the VU meter goes */
#ifndef SHOW_LOGOS_DEFAULT
  #define SHOW_LOGOS_DEFAULT 0
#endif
#define CLOCK_TTS_ENABLED false
#define I2S_INTERNAL false

/* Deep sleep (YB-8): hold A (the top-left button of the displayed screen, any orientation) for
 * about 2 s on the player screen. All four buttons are RTC GPIOs (5/12/6/11), so any of them wakes
 * it (ext1 any-low, internal RTC pull-ups kept powered). Wake is a full reboot. */
#define WAKE_PIN1 BTN_LEFT      /* A */
#define WAKE_PIN2 BTN_CENTER    /* X */
#define WAKE_PIN3 BTN_RIGHT     /* B */
#define WAKE_PIN4 BTN_MODE      /* Y */
#define APRIL_A_HOLD_SLEEP 1    /* hold physical HAT A (or role-A) on the player screen => deep sleep */
#define APRIL_SLEEP_HOLD_MS 2000 /* total hold time (button long-press fires at BTN_PRESS_TICKS, 500 ms) */
#define MODE_BUTTON_LONG_PRESS_SLEEP 0   /* Y = mode cycle; no accidental deep sleep on bench */
#define AUTO_DEEPSLEEP_IDLE_MINUTES 0
#define AUTO_DEEPSLEEP_BATT_PCT 5

/* Timezone with automatic DST (POSIX TZ). Overrides the fixed tzHour/tzMin offset.
 * Same Melbourne rule as the ProS3 radio. Without this, April used UTC+10 year-round
 * and ran an hour behind during AEDT. Stored tzHour/tzMin stay 10:00 (standard offset). */
#define TIMEZONE_POSIX "AEST-10AEDT,M10.1.0,M4.1.0/3"

#define FADE_PERIOD 300
#define BH1750_ENABLE 0

/* Auto backlight from the FeatherS3[D] onboard ALS-PT19 (IO4 = ADC1_CH3). Reuses the backlight plugin:
 * the web/HA brightness slider stays the maximum, the sensor only dims below it. Tunables (all optional,
 * defaults in src/plugins/backlight/backlight.cpp): ALS_ANALOG_MV_DARK / _MV_BRIGHT (log-scale span, mV),
 * ALS_ANALOG_MIN_PCT (floor, never fully dark), ALS_ANALOG_MAX_PCT, ALS_ANALOG_HYST_PCT,
 * ALS_ANALOG_EMA_X100, ALS_ANALOG_SAMPLE_MS, ALS_ANALOG_RAMP_UP/DOWN, ALS_ANALOG_DIAG_LOG.
 * Runtime: the existing HA "als_enable" switch turns it off for the session (it is forced on at every boot). */
#define ALS_ANALOG_ENABLE 1
#define ALS_ANALOG_PIN 4

#ifndef MQTT_QUIET_LOGS
  #define MQTT_QUIET_LOGS 1
#endif
/* MQTT: broker/credentials come from the shared, gitignored mqttoptions.h; April's speaker uses its own
 * root topic so it never shares state/command topics with the radio.
 *
 * HA discovery device name is the exact display string. unique_ids and identifiers stay on the
 * EEPROM mDNS name (yoradio-<chipid>) so existing HA entities are not duplicated and the new
 * name takes effect on the next boot without wiping other settings. The MQTT client id cannot
 * contain an apostrophe or spaces; it is a topic-safe slug. The shared mqttoptions.h client id
 * (the radio) is not applied here. */
#define BOARD_MQTT_ROOT_TOPIC "yoradio/april/"
#define HA_DEVICE_NAME "yoRadio - April's Speaker"
#define BOARD_MQTT_CLIENT_ID "yoradio-aprils-speaker"

/* ***************************************** */
/* DIAGNOSTICS */
//#define DSP_DIAG_LOG 1
//#define AUDIO_DIAG_LOG 1
//#define BT2_DIAG_LOG 1
/* ***************************************** */

#endif
