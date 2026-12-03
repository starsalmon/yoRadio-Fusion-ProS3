/* April's Speaker: Unexpected Maker FeatherS3 (ESP32-S3, 16 MB QSPI flash, 8 MB QSPI PSRAM)
 * + Pimoroni Pirate Audio 3W Amp HAT (ST7789 240x240, 2x MAX98357A I2S DAC+3 W amp, 4 buttons)
 * + microSD breakout on the display's SPI bus + Node ESP32 BT companion.
 *
 *   pio run -e aprils-speaker                 build
 *   pio run -e aprils-speaker -t upload       (refused unless upload_port is the FeatherS3 and it is the
 *                                              only Espressif USB device, see platformio_private.ini.example)
 * Pins: PROPOSED (main PCB not final). Table + reasons: docs/APRILS_SPEAKER.md.
 * FeatherS3 fixed functions (UM pinout card / arduino-esp32 variant um_feathers3): LDO2 EN + RGB power 39,
 * RGB data 40, VBAT sense 2 (442k/160k), VBUS sense 34, ambient light 4, blue LED 13, I2C 8/9 (+15/16),
 * SPI SCK 36 / MOSI 35 / MISO 37, UART0 43/44, straps 0/3, USB 19/20 (not broken out).
 */
#ifndef boards_aprils_speaker_h
#define boards_aprils_speaker_h

#define SHOW_LOGOS_DEFAULT 1

#define L10N_LANGUAGE EN
#define CLOCK_TTS_LANGUAGE "en"

/******************************************/
/* FeatherS3 LDO2 (3V3_2): IO39 HIGH enables it; it also powers the onboard RGB LED and shuts down in
 * deep sleep. yoradio_user.cpp enables it at boot (ARDUINO_FEATHERS3) and then holds SD/TFT CS high. */
#define LDO2_ENABLE   39
/******************************************/
/* Battery: onboard VBAT sense on GPIO2 (divider 442k / 160k -> x3.7625), 5 V presence on GPIO34 */
#define BATTERY_ENABLED 1
#define BATTERY_ADC_PIN 2
#define BATTERY_ADC_SCALE 3.7625f
#define BATTERY_VOLT_EMPTY 3.30f
#define BATTERY_VOLT_FULL  4.20f
#define CHARGE_SENSE_PIN 34
#define HIDE_BAT 1              /* no battery footer layout for the 240x240 panel yet (MQTT still reports it) */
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
 * Full-bleed 240x240, zero glass offset. */
#define TFT_ROTATION 2
/* TFT_ROTATION is the BASE rotation: web "flip screen" adds 2, MPU auto-rotate adds quarter turns. */
/* MPU6050 auto-rotate, all four directions (square panel reuses the 240x240 layout), own bus Wire1.
 * SDA IO3, SCL IO43, VCC 3V3, GND. IO43 = U0TXD: the console is USB CDC, but the ROM bootloader
 * still prints its reset banner on it, so SCL toggles for a moment at reset (harmless, the MPU
 * ignores it; the pin is handed to I2C when Wire1 starts). IO3 = JTAG-source strap, only read
 * if the eFuse selects it; the module pull-ups are harmless. Buttons A/X/Y/B are remapped so the
 * role follows the screen corner. Axis/direction calibration needs a bench check. */
#define ORIENT_ENABLE        1
#define ORIENT_SDA           3
#define ORIENT_SCL           43
#define ORIENT_ALL_FOUR      1
#define ORIENT_REMAP_BUTTONS 1
#define ORIENT_AXIS_SWAP     0
#define ORIENT_INVERT_X      0
#define ORIENT_INVERT_Y      0
#define ORIENT_QUARTER_DIR   1
/*****************************************/
/* Display + SD on the FeatherS3's default SPI (SCK 36 / MOSI 35 / MISO 37, variant defaults), the
 * same shared-bus path as the ProS3 (SPI.begin() in sdpark_boot, no DSP_HSPI / SPI2). */
#define TFT_SPI_FREQ 20000000UL  /* shared with SD; 20 MHz is the conservative shared-bus rate (ProS3 bench-proven) */
#define TFT_COL_OFFSET 0
#define TFT_ROW_OFFSET 0

/*****************************************/
/* FeatherS3 pin map (PROPOSED) */
#define TFT_CS  38              /* non-RTC pin: RTC pins are kept for buttons */
#define TFT_DC  33              /* non-RTC */
#define TFT_RST -1              /* Pirate Audio has no panel reset */
#define BRIGHTNESS_PIN 10       /* backlight PWM */
#define I2S_BCLK 17
#define I2S_LRC  18
#define I2S_DOUT 14             /* no MCLK needed (MAX98357A) */

/* Pirate Audio buttons (active low; HAT pull-ups). All on RTC GPIOs so any can wake from deep sleep. */
#define BTN_LEFT    5           /* HAT A */
#define BTN_RIGHT   6           /* HAT B */
#define BTN_CENTER  12          /* HAT X - select (Pi pin 36) */
#define BTN_MODE    11          /* HAT Y - mode   (Pi pin 18; old HATs: pin 38) */
/* yoRadio default: LEFT=vol-, RIGHT=vol+ - invert so A=up, B=down (volume screen only) */
#define BTN_VOLUME_INVERT_LR 1
/* Invert playlist scroll so A/B match on-screen in station list */
#define BTN_STATIONS_INVERT_LR 1

/* NeoStatus on the FeatherS3's onboard RGB LED (GPIO40, powered from LDO2) */
#define BUILTIN_NEOPIXEL_PIN 40
#define BUILTIN_NEOPIXEL_BOOT_BRIGHTNESS 32

/* microSD breakout: CS 1, SCK/MOSI/MISO shared with the TFT (36/35/37) */
#define SDC_CS       1
#define SD_SHARE_TFT_SPI 1
#define SD_FORCE_REINDEX 0   /* set 1 once to force a full card rescan */

/* BT companion (NodeMCU-32S 38-pin running BT-A2DP-Source-HiGrow env nodemcu32s_bt_companion):
 * A2DP receive (phone -> speaker, I2S bus handover like the ProS3) and send (speaker -> BT amp).
 * Pins chosen 2026-10-24. UART1 on GPIO15/16 (the vertical STEMMA QT pads), NOT the UART0 pads 43/44:
 * the S3 ROM prints its boot log on 43, which would spray the Node's RX (and glitch EN/IO0).
 * Node EN / IO0 are open-drain (driven low or released) so the S3 can reset the Node and flash it
 * through the FeatherS3 USB port (src/core/node_flash.cpp, /set?nodeflash=1). */
#define BT_COMPANION_ENABLE 1
#define BT_COMPANION_UART_PORT 1
#define BT_COMPANION_UART_BAUD 115200
#define BT_COMPANION_UART_TX   15   /* -> Node RX2 GPIO16 */
#define BT_COMPANION_UART_RX   16   /* <- Node TX2 GPIO17 */
#define BT_COMPANION_WAKE_PIN  7    /* -> Node WAKE GPIO33 (EXT0, active high) */
#define BT_COMPANION_NODE_EN_PIN   9   /* -> Node EN (reset), open-drain, active low */
#define BT_COMPANION_NODE_BOOT_PIN 8   /* -> Node IO0 (boot), open-drain, low = download mode */
#define BT_COMPANION_WAKE_PULSE_MS 600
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

#define BTN_INTERNALPULLUP true   /* + HAT pull-ups; helps if a button line is still floating */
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
/* AMP_EN = the 5 V / amp enable: FeatherS3 GPIO44 (HIGH = on). It goes to HAT pin 22 (BCM25, Pimoroni:
 * amp enable, 3.3 V logic) and/or the gate of the MOSFET that switches the Pololu 5 V boost converter.
 * Same logic as the ProS3 boost enable (MUTE_PIN): LOW at reset, while stopped, on BT handover and
 * before deep sleep (held low through sleep); HIGH once playback has started and while the BT
 * companion is feeding I2S. GPIO44 is an input at reset (no ROM log on it, unlike 43), so with a
 * gate pull-down on the MOSFET the 5 V stays off until the firmware enables it.
 * Override the pin with -DAMP_EN_PIN=<gpio>, or 255 to disable. Not a strapping (0,3,45,46) or USB (19,20) pin. */
#ifndef AMP_EN_PIN
  #define AMP_EN_PIN 44
#endif
#define MUTE_PIN  AMP_EN_PIN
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

#define WAKE_PIN1 BTN_MODE      /* Y wakes from deep sleep (low-battery sleep only; idle sleep is off) */
#define WAKE_PIN2 255
#define WAKE_PIN3 255
#define MODE_BUTTON_LONG_PRESS_SLEEP 0   /* Y = mode cycle; no accidental deep sleep on bench */
#define AUTO_DEEPSLEEP_IDLE_MINUTES 0
#define AUTO_DEEPSLEEP_BATT_PCT 5

#define FADE_PERIOD 300
#define BH1750_ENABLE 0

#ifndef MQTT_QUIET_LOGS
  #define MQTT_QUIET_LOGS 1
#endif
/* MQTT: broker/credentials come from the shared, gitignored mqttoptions.h; April's speaker uses its own
 * root topic so it never shares state/command topics with the radio. */
#define BOARD_MQTT_ROOT_TOPIC "yoradio/april/"

/* ***************************************** */
/* DIAGNOSTICS */
//#define DSP_DIAG_LOG 1
//#define AUDIO_DIAG_LOG 1
//#define BT2_DIAG_LOG 1
/* ***************************************** */

#endif
