## April's Speaker (`aprils-speaker`)

Board config: [`boards/aprils_speaker.h`](../boards/aprils_speaker.h) (selected by
`-DYORADIO_BOARD_APRILS_SPEAKER=1`). Env: `aprils-speaker` in [`platformio.ini`](../platformio.ini).
Moved here from the `aprils-speaker` repo (frozen; last commit there e470f33, which targeted the
Waveshare ESP32-S3-Zero). The speaker uses an **Unexpected Maker FeatherS3[D]**. The pin map below is
what the firmware drives and is running in the speaker (7 Dec 2026); the PCB is not laid out yet. For the
schematic and PCB work use [APRILS_SPEAKER_HARDWARE.md](APRILS_SPEAKER_HARDWARE.md) (power tree, net list,
PCB notes, confirmed and still-open items) and the wiring PDF [aprils-speaker-wiring.pdf](aprils-speaker-wiring.pdf) (rev 6).

### Hardware

| Part | Detail |
|------|--------|
| MCU | Unexpected Maker **FeatherS3[D]** (not the original FeatherS3): ESP32-S3, 16 MB QSPI flash, 8 MB QSPI PSRAM, native USB. PlatformIO board `um_feathers3` (no `um_feathers3d` board exists yet; flash/PSRAM match). Antenna switch is onboard GPIO41 (HIGH = u.FL; `APRIL_USE_EXTERNAL_ANTENNA 1` drives it HIGH before WiFi init). |
| HAT | Pimoroni Pirate Audio 3W Amp: ST7789 240x240, 2x MAX98357A I2S DAC+amp (no MCLK; amp enable BCM25 pin 22, `AMP_EN` GPIO3 active high), buttons A/B/X/Y. HAT 3V3 (pins 1 + 17) from **3V3_2**, 5 V (pins 2/4) from the boost |
| microSD | Core Electronics CE09444 on the display's SPI bus (SD park design, as on the ProS3). VCC from **3V3_2**. Own CS pin, no pull-up on the module: add 10 k to 3V3_2 on the PCB. |
| IMU | MPU6050 breakout on I2C (SDA 8 / SCL 9, shared with the MAX17048), VCC from **3V3_2**. No I2C pull-ups on any rail; the breakout has its own on VCC |
| BT companion | Node ESP32 (NodeMCU-32S), **3V3 pin from 3V3_2** (confirmed; more efficient than boost then the Node's AMS1117, fewer parts — still check the NCP167 against the total 3V3_2 load). UART 43/44, wake pulse on GPIO7 -> Node IO0. EN is not connected. USB is not accessible in the enclosure: the Node is removed to flash it. Sleep/wake verified in the speaker on 7 Dec 2026 |
| 5 V | Pololu **S7V8F5** (#2123, "reg09b") 5 V step-up/step-down (Vin 2.7-11.8 V, about 1 A) from FeatherS3 BAT, feeds HAT pins 2/4 only. Its SHDN pin is wired to 3V3_2 (+ 4.7 k pulldown to GND), so deep sleep cuts 5 V; works (Cain, 7 Dec). Replaced the S13V10F5 (#4083) in the older docs |
| Battery | LiPo on the FeatherS3[D] JST; MAX17048 on I2C1 (8/9), INT on IO2, **powered from the 5 V rail** (Cain, 7 Dec; off in sleep). VBUS sense IO34 (`src/battery/battery.cpp`). Check the breakout schematic for I2C pull-ups to 5 V. |

FeatherS3 references (Unexpected Maker):
- Product page: <https://esp32s3.com/feathers3d.html>
- Pinout card + schematic: <https://github.com/UnexpectedMaker/esp32s3> (`series_d/pinout_cards/feathers3d_pinout.jpg`, `schematics/`)
- Arduino variant: [`variants/um_feathers3/pins_arduino.h`](https://github.com/espressif/arduino-esp32/blob/master/variants/um_feathers3/pins_arduino.h)
- UM helper library (VBAT/VBUS/LDO2): <https://github.com/UnexpectedMaker/esp32s3-arduino-helper> (`src/UMS3.h`)

Onboard only (UM 2025 FeatherS3[D] pinout card — **not** on the long headers): IO2 is the MAX17048
INT line (not a VBAT ADC), IO34 VBUS sense, IO4 ambient light sensor, IO13 blue LED, IO39 LDO2
enable, IO40 RGB LED data, IO41 antenna switch (LOW = onboard chip, HIGH = u.FL;
`APRIL_USE_EXTERNAL_ANTENNA 1` drives GPIO41 HIGH as early as the static constructor, before WiFi
init; set to 0 for the chip antenna),
IO19/20 USB D-/D+. Header pad 13 is LDO2 3V3 out, not GPIO13. Strapping pins on the header: IO0
(BOOT, pulled high) and IO3 (`AMP_EN`). IO15/IO16 are on the vertical STEMMA QT (LDO2) only.
The [D] header GPIO set is the same as the original FeatherS3.

Flash layout: [`partitions/partition_16MB_ota_spiffs_bigspiffs.csv`](../partitions/partition_16MB_ota_spiffs_bigspiffs.csv),
the same as the ProS3 (app0 at 0x10000, 5 MB per OTA slot). The current image uses 2,997,695 of
5,242,880 bytes (57 %). PSRAM: `board_build.psram = qspi`, `BOARD_HAS_PSRAM`.

### Pins

| Function | Pi HAT pin (BCM) | FeatherS3 GPIO | Define | Why |
|----------|------------------|----------------|--------|-----|
| TFT + SD SCLK | 23 (11) | **36** (SCK) | default `SPI` | Feather HW SPI default (FSPI IOMUX); PSRAM is quad so 35-37 are free |
| TFT + SD MOSI | 19 (10) | **35** (MOSI) | default `SPI` | as above |
| SD MISO | breakout | **37** (MISO) | default `SPI` | as above; the HAT doesn't use MISO |
| TFT CS | 26 (7, CE1) | **38** | `TFT_CS` | non-RTC pin, keeps RTC pins for buttons |
| TFT D/C | 21 (9) | **33** | `TFT_DC` | non-RTC pin |
| TFT reset | | none | `TFT_RST -1` | the HAT has no reset line |
| Backlight PWM | 33 (13) | **10** | `BRIGHTNESS_PIN` | any LEDC pin |
| SD CS | breakout | **1** | `SDC_CS` | not strapping; pulled HIGH at boot (SD park) |
| I2S BCK | 12 (18) | **17** | `I2S_BCLK` | plain GPIO, next to LRCK on the header |
| I2S LRCK | 35 (19) | **18** | `I2S_LRC` | |
| I2S DIN | 40 (21) | **14** | `I2S_DOUT` | |
| Button A | 29 (5) | **5** | `BTN_LEFT` | RTC GPIO |
| Button B | 31 (6) | **6** | `BTN_RIGHT` | RTC GPIO |
| Button X | 36 (16) | **12** | `BTN_CENTER` | RTC GPIO |
| Button Y | 18 (24); older HATs 38 (20) | **11** | `BTN_MODE` | RTC GPIO; deep-sleep wake (`WAKE_PIN4`) |
| NeoPixel (onboard) | | 40 | `BUILTIN_NEOPIXEL_PIN` | fixed; needs LDO2 on |
| Battery | | 2 (MAX17048 INT), 34 (VBUS) | `BATTERY_INT`, `CHARGE_SENSE_PIN` | IO2 is not a header pin and is not an ADC |
| BT UART1 TX -> Node RX2 (16) | | **43** | `BT_COMPANION_UART_TX` | UART0 TX pad, GPIO-matrixed as UART1. Console stays USB CDC. Idles high while 3V3_2 is on; high-Z just before sleep. The ROM prints its reset banner here, so the Node sees a brief junk burst on every Feather reset (same as the ProS3/HiGrow link). |
| BT UART1 RX <- Node TX2 (17) | | **44** | `BT_COMPANION_UART_RX` | UART0 RX pad; UART RX only, no longer a boost/amp pin |
| BT wake -> Node 33 | | unused (**255**) | `BT_COMPANION_WAKE_PIN` | No dedicated wake wire. The Node wakes from its own deep sleep on **IO0** (see the Node IO0 row: GPIO7 short pulse) |
| 3V3_2 (LDO2) enable | | **39** (on-board) | `LDO2_ENABLE` | ON for the whole Feather awake period (audio included, even when BT is idle). Off in deep sleep (GPIO39 held low). Powers the HAT 3V3, IMU, SD card, Node 3V3, the boost SHDN pin and the on-board NeoPixel. 3V3_1 (LDO1) feeds nothing external |
| Node EN (reset) | | unused (**255**, was 16) | `BT_COMPANION_NODE_EN_PIN` | EN is not connected. GPIO16 (vertical STEMMA) is free |
| Node IO0 (boot) | | **7** | `BT_COMPANION_NODE_BOOT_PIN` | open-drain. *Node wake* — low for `APRIL_NODE_WAKE_PULSE_MS` (**5 ms**, tune 2–10) then released, wakes the Node from deep sleep (EXT0, active low). Released / high-Z at boot so the Node's IO0 pull-up starts the app. On the long header (was GPIO15; Cain: cannot use 15). Not used for flashing (no Feather bridge, no PCB UART0 header) |
| 5 V boost enable | | unused (**255**) | `BOOST_EN_PIN` | Not GPIO-driven: the Pololu S7V8F5 SHDN pin is wired straight to 3V3_2 (with a 4.7 k pulldown to GND), so it follows LDO2. Override with `-DBOOST_EN_PIN=<gpio>` only if a separate enable is wired |
| Amp / DAC enable, HAT pin 22 (BCM25) | 22 (25) | **3** | `AMP_EN_PIN` (`AMP_EN_ON HIGH`) | Pimoroni: BCM25 "must be driven high to enable the DAC." Amp on after I2S clocks are running (`AMP_EN_AFTER_I2S_MS` 50), off before I2S stop and before deep sleep. Early constructor drives GPIO3 LOW. A 1k pulldown to GND is fine (MAX98357A already has an internal pulldown). IO3 is a header strapping pin (JTAG-source only if that eFuse is set; UM default is not). **GPIO13 is not on the header** (onboard LED only). `-DAMP_EN_ON=LOW` if inverted |
| Antenna RF switch | | **41** (onboard) | `RF_SWITCH` / `APRIL_USE_EXTERNAL_ANTENNA 1` | Infineon BGS12WN6: HIGH = u.FL, LOW = chip antenna. Driven HIGH as early as the static constructor, before WiFi init. Set `APRIL_USE_EXTERNAL_ANTENNA` to 0 for the onboard chip antenna |
| MPU6050 SDA (auto-rotate) | | **8** | `ORIENT_SDA` | I2C1 / horizontal STEMMA QT. Shared with the MAX17048 (`ORIENT_WIRE Wire`) |
| MPU6050 SCL (auto-rotate) | | **9** | `ORIENT_SCL` | I2C1 SCL. MPU VCC from 3V3_2 (off in sleep), GND, AD0 and INT unconnected |

### FeatherS3[D] header audit (UM 2025 pinout card)

Main-header GPIOs, all of them: **0, 1, 3, 5, 6, 7, 8, 9, 10, 11, 12, 14, 17, 18, 33, 35, 36, 37, 38, 43, 44**.

| Header GPIO | Assignment | OK? |
|-------------|------------|-----|
| 0 | unused (BOOT strap, pulled high) | on header, not used — still unsafe for active-HIGH outputs with a pulldown |
| 1 | `SDC_CS` | yes |
| 3 | `AMP_EN` (HAT pin 22) | yes, a JTAG-source strap (UM default eFuse is not set); 1k pulldown is fine |
| 5, 6, 11, 12 | Pirate Audio buttons A/B/Y/X | yes |
| 7 | Node IO0 (`BT_COMPANION_NODE_BOOT_PIN`) | yes — open-drain, released / high-Z at boot |
| 8, 9 | MPU SDA/SCL and MAX17048 (I2C1 / horizontal STEMMA) | yes, one bus (`Wire`); MPU on 3V3_2, MAX17048 powered from the 5 V rail (Cain, 7 Dec). If the gauge breakout has pull-ups to 5 V VIN, check the schematic (S3 rating) |
| 10 | backlight PWM | yes |
| 14, 17, 18 | I2S DOUT/BCLK/LRC | yes |
| 33, 38 | TFT D/C, TFT CS | yes |
| 35, 36, 37 | SPI MOSI/SCK/MISO | yes |
| 43, 44 | UART TX/RX | yes |

Not on the long headers (do not treat as header GPIOs):

| GPIO | Where it actually is | Our use |
|------|----------------------|---------|
| 2 | MAX17048 INT (onboard, not a header GPIO) | `BATTERY_INT` (input pull-up). Was wrongly used as a VBAT ADC (original FeatherS3 divider) |
| 34 | onboard VBUS sense | `CHARGE_SENSE_PIN` — correct |
| 41 | onboard RF switch (not on header) | `RF_SWITCH`; `APRIL_USE_EXTERNAL_ANTENNA 1` drives it HIGH (u.FL) before WiFi init |
| 4 | onboard ALS | unused — correct (not a header pin; on the main 3V3 rail, not LDO2) |
| 13 | onboard blue LED | **was wrongly used as AMP_EN; removed** (AMP_EN is GPIO3) |
| 15 | vertical STEMMA QT (LDO2), P7+ only | unused (was a candidate for Node IO0; cannot use GPIO15) |
| 16 | vertical STEMMA QT (LDO2), P7+ only | free (Node EN is not connected) |
| 39, 40 | onboard LDO2 enable / RGB data | firmware LDO2 + NeoPixel; LDO2 also powers the Node on 3V3_2 — correct |
| 19, 20, 45, 46 | USB / straps, not on header | unused — correct |

GPIO15 is unused (vertical STEMMA only). GPIO44 is UART RX only (`MUTE_PIN` is 255). The 5 V boost is not GPIO-driven.

- TFT and SD share the default SPI bus at 20 MHz / 10 MHz (`SD_SHARE_TFT_SPI 1`, no `DSP_HSPI`), the
  same code path as the ProS3; `yoradio_user.cpp` enables LDO2 and drives `SDC_CS`/`TFT_CS` HIGH early.
- ST7789 240×240 sits on 240×320 GRAM. Base rotation is `TFT_ROTATION 2`; web flip adds 2 and MPU
  auto-rotate adds quarter turns, then `Adafruit_ST7789::setRotation` applies rowstart=80 (rot 0/1)
  or 0 (rot 2/3). The old `TFT_ROW_OFFSET=0` applied to both starts chopped the image on flip.
- Buttons are active low. The firmware enables the internal pull-ups and assumes **no** external ones (`config.cpp`: "Buttons have no external pull-ups"); the RTC pull-ups stay powered in deep sleep so A/B/X/Y can wake it. 3V3_2 is off in sleep, so a pull-up on it would not help. Check the HAT schematic before copying any pull-up into the PCB.
- The companion UART is UART1 on pins 43/44 (the old 15/16 UART and 8/9 EN/IO0 wiring is gone). The wiring PDF
  was redrawn for this on 7 Dec 2026 (rev 6).

### Power

Full power tree, net list and PCB notes: [APRILS_SPEAKER_HARDWARE.md](APRILS_SPEAKER_HARDWARE.md).

| Rail | Source | Awake | Deep sleep | Loads |
|------|--------|-------|------------|-------|
| VBAT | LiPo / USB path on the Feather | on | on | Feather; Pololu VIN |
| 3V3_1 | Feather LDO1 | on | on | the Feather only; **nothing external** (Cain, 7 Dec) |
| 3V3_2 | Feather LDO2 (GPIO39 enable) | on | **off**, GPIO39 held low | HAT 3V3 (pins 1 + 17), IMU, SD card, Node 3V3, Pololu SHDN + 4.7 k pulldown, on-board NeoPixel |
| 5 V | Pololu S7V8F5, VIN = BAT, SHDN = 3V3_2 | on | **off** | HAT pins 2 / 4 (MAX98357A amps) |

| Pi HAT pin | Signal | Source |
|------------|--------|--------|
| 1, 17 | 3V3 (pin 17 feeds the display logic) | 3V3_2 |
| 2 / 4 | 5V (amp rail) | Pololu S7V8F5 VOUT |
| 6, 9, 14, 20, 25, 30, 34, 39 | GND | GND |
| 22 | amp / DAC enable (BCM25), 3.3 V logic | `AMP_EN` GPIO3 |

- **3V3_2 is the switched rail.** IMU, SD, the HAT 3V3 and the Node all run from it, so none of them draw anything in
  deep sleep. It is ON whenever the Feather is awake (audio included, even when BT is idle) and driven LOW and
  pad-held off in `doSleep` / `doSleepW`. Do not keep the HAT 3V3 on LDO1 for the buttons' sake: they rely on the
  Feather's internal/RTC pull-ups, not on HAT pull-ups.
- **5 V boost = Pololu S7V8F5** (#2123, "reg09b"; Vin 2.7-11.8 V, about 1 A, less when stepping up from a low
  battery). SHDN is active high with an internal 100 k pull-up to VIN; off below 0.4 V, on above 1.2 V. It is wired
  directly to 3V3_2 with a 4.7 k pulldown to GND, so SHDN is about 0.19 V at 4.2 V when LDO2 is off and 3.3 V when on.
  Shutdown works (Cain, 7 Dec). There is no boost GPIO (`BOOST_EN_PIN` 255). Start-up order: `ldo2_initOn()`, 3V3_2
  rises, boost starts; `AMP_EN` waits `AMP_EN_AFTER_BOOST_MS` (50 ms) after LDO2 rose and `AMP_EN_AFTER_I2S_MS`
  (50 ms) after I2S started. Check on a scope that 5 V is up within 50 ms; raise the constant if not.
- HAT pin 22 (BCM25) is the 3.3 V amp/DAC enable, not a 5 V rail. It is driven from `AMP_EN` GPIO3 (active HIGH).
  Do not put 5 V on pin 22. Do not use GPIO13 (onboard LED, not broken out). AMP_EN is latched low through sleep.
- **LDO2 (GPIO39)** is an onsemi **NCP167BMX330TBG** 3.3 V, 700 mA LDO (FeatherS3[D] schematic
  `schematic-feathers3d-p1.pdf`; UM advertises 2x 700 mA). Estimated loads: Node about 80-150 mA idle and 250-400 mA
  on Wi-Fi/BT TX peaks, HAT logic and backlight, SD up to about 100 mA, IMU, NeoPixel, 0.7 mA through the SHDN
  pulldown. Simultaneous peaks can approach the rating: use a bulk capacitor at the Node and check the datasheet for
  dropout and heat at Vin 5 V (USB) before adding loads.
- The onboard NeoPixel is powered from LDO2 (dark in sleep); NeoStatus is left as-is. The vertical STEMMA QT
  (IO15/IO16 + LDO2 3V3) is unused now that the Node link is on IO43/IO44.
- UART TX (GPIO43) idles **high** while LDO2 is on, so the Node's RX never floats (a floating RX was resetting the
  Node's idle timer: 7035b40). Just before sleep, UART TX and Node IO0 (GPIO7) go high-Z
  (`btcompanion_parkForAprilSleep`) so they cannot back-power the Node while 3V3_2 drops. I2S and UART already have
  100 ohm series resistors, so the shared I2S to the amp (GPIO 17/18/14, also wired to the Node) is left running
  during radio play.
- Node reset / download-mode entry: there is no EN wire (and no EN net). A Node reset is a 3V3_2 power-cycle, with
  GPIO7 (Node IO0) held low for download mode. GPIO7 is released / high-Z at every normal boot so the Node starts its
  app. The Node is pulled out of the enclosure and flashed over its own USB. There is no PCB UART0 header (no space
  for extra pins) and no EN net: see "Flashing the Node".
- Series resistors (~100 R) on the SD lines, as on the ProS3 PCB, are recommended.
- Backlight on but blank panel usually means HAT pin 17 is not tied to 3V3_2.

### Battery

The FeatherS3[D] has no VBAT ADC divider. Battery state comes from the MAX17048 fuel gauge
on I2C1 (SDA 8 / SCL 9, shared with the MPU; addresses 0x36 and 0x68). Cain (7 Dec): the gauge is
**powered from the 5 V rail**, which is off in sleep, so its I2C side is unpowered then. The IC
normally runs from the cell it measures, so 5 V is likely a breakout's VIN / I2C-side supply; if that
breakout has I2C pull-ups to VIN, SDA/SCL would be at 5 V (above the ESP32-S3 rating) — check the
schematic. Firmware: `battery_prepare_for_deepsleep()` talks to the gauge while 5 V is still up; there
is no access during sleep; wake is a full reboot and `battery_init()` runs after LDO2/boost settle.
`BATTERY_INT` is GPIO2 (ALRT, input pull-up, not an ADC). `CHARGE_SENSE_PIN 34` (VBUS) still reports USB
present. Do not define `BATTERY_ADC_PIN` or the MAX17048 path is skipped. The footer shows a 22x12 battery icon and a DejaVu
percent (colorized by charge level) between the volume text and the Wi-Fi icon; a bolt overlays the
left of the icon while USB is present or the gauge reports charging. MQTT still publishes the same
reading. Updates about every 30 s (faster for a few samples after boot, and immediately on a USB
sense change). At 5 % on battery (no USB) it deep-sleeps; any of the four buttons wakes it.
Idle auto sleep stays off.

### Player layout (240x240)

Station logo: fixed 64x64 slot at the left (x 8, y 90; 80x80 logos are scaled down, any vuLayout; the
weather icon still takes the slot when weather is on). Clock: `dsfont35` (digit height 35), right-aligned
with a 10 px margin, baseline y 134 (digits y 99-134). The date is a static, right-aligned DejaVuSans8
line in a fixed 160 px window at x 76, y 136 (does not scroll). Starting playback used to `moveTo` the
date with x=-6 because `getdateMove()` treated a "don't move" clock config as a 10 px left shift;
it now stays put, same as the clock, so the row is not smeared while audio is playing. VU meters
start at y 170 (20 px boombox bars). Timezone is the same POSIX Melbourne DST rule as the ProS3
radio (`TIMEZONE_POSIX`, `AEST-10AEDT,M10.1.0,M4.1.0/3`); stored `tzHour`/`tzMin` stay 10:00.

Footer (y 201-226, volbar top 220): LAN icon + IP, Bluetooth status at x 116, charging bolt + battery
icon + percent (x 138 / 149 / 173, 2 px gaps, bolt space reserved), Wi-Fi at x 208. No speaker icon or
volume percent in the row — volume is the bar underneath. Constants are `APRIL_LOGO_*` /
`APRIL_CLOCK_BASE` / `APRIL_DATE_*` / `VOLBAR_TOP` / `BT_ICON_LEFT` / `BAT_*` in
`displayST7789_240conf_custom.h`; `DSP_MODEL==DSP_ST7789_240` is only used by this board.

### Controls

| Button | Press | Double-press | Long press |
|--------|-------|--------------|------------|
| A | Volume up (station / SD list: cursor up) | Previous station | **Hold ~2 s on the player screen: deep sleep** (no volume repeat on that hold). On other screens: fast volume up / list scroll |
| B | Volume down (station / SD list: cursor down) | Next station | Fast volume down |
| X | Play / stop (BT receive: mute) | Output speaker <-> BT send (ignored until the companion is wired) | Player <-> playlist |
| Y | Next mode (Web -> SD -> Podcast -> Bluetooth -> Web) | Bluetooth receive on/off (falls back to Web until wired) | nothing (`MODE_BUTTON_LONG_PRESS_SLEEP 0`) |

**Deep sleep / wake.** Hold physical HAT A (GPIO 5) for about 2 s on the player screen
(`APRIL_A_HOLD_SLEEP`, `APRIL_SLEEP_HOLD_MS`). The rest pose is rotated 180°
(`ORIENT_QUARTER_OFFSET 2`), so that button's *role* is MODE; sleep is bound to the physical
button (and still also to role-A, the top-left of the displayed screen). It shows
SLEEPING, waits for every button to be released (so letting go of A does not wake it), turns the
amp off, parks the Node UART/IO0 pins high-Z, then drives LDO2 (GPIO39) low and pad-holds it through deep
sleep. That switches off 3V3_2 (HAT 3V3, IMU, SD, Node) and, through the boost SHDN pin, the 5 V rail and the
backlight. All four buttons wake it: A/B/X/Y are GPIO
5/6/12/11, all RTC GPIOs on the ESP32-S3 (0-21), armed as ext1 any-low (`WAKE_PIN1..4`) with the internal
RTC pull-ups kept powered (`ESP_PD_DOMAIN_RTC_PERIPH` on). Wake is a full reboot (same as a cold boot:
LDO2 comes back on, the Node cold-boots); the press that woke it is ignored so it does not also change volume/mode.

A/B volume direction is swapped by `BTN_VOLUME_INVERT_LR`. The station / SD list direction uses
`BTN_STATIONS_INVERT_LR 0`: A (top-left of the displayed screen) moves the cursor up, B (bottom-left)
moves it down (it used to be inverted). A/B are the rotated button *roles*, so this holds in every
auto-rotate orientation; X stays select, Y stays mode.

### Screen auto-rotate (MPU6050)

All four directions; the square 240x240 layout is reused. `TFT_ROTATION` is the base rotation; the web
"flip screen" setting adds 180 deg and auto-rotate adds quarter turns on top (web flip now works on April).
Buttons follow the screen: A/X/Y/B are remapped by rotation so the button in each screen corner keeps that
corner's role (top-left = A's role, etc.). Rotation happens only on the player screen (deferred during boot,
menus, playlist/SD list, screensaver, sleep), after the new angle holds 1 s, at most every 2 s, and not when
the panel is lying flat. Auto-rotate never writes `flipscreen`.

- Settings (NVS `yrxorient`): `rotmode` 0 off / 1 auto 180 / 2 auto all (default 2), `rotlock` 0/1 (default 0).
- MQTT: `<root>cmd/rotmode` ("Off" / "Auto 180" / "Auto All" or 0/1/2), `<root>cmd/rotlock` (ON/OFF);
  retained state `<root>rotmode`, `<root>rotlock`, `<root>rotation` (degrees).
- Home Assistant: select "Screen Auto-Rotate", switch "Screen Rotation Lock", sensor "Screen Rotation".
- HTTP: `/set?rotmode=N`, `/set?rotlock=0|1`.
- No MPU found -> feature off quietly (logged `[ORIENT]`).
- Axis map (board header, measured at rest X=+0.09 Y=+0.00 Z=+0.95 g; IMU sits flat, 1 g on Z): `ORIENT_H_AXIS 1` (sensor Y), `ORIENT_V_AXIS 2` (sensor Z), `ORIENT_N_AXIS 0` (sensor X). V=Z keeps Fluid on the screen bottom and keeps auto-rotate's `atan2(H, V)` off the near-zero axis, so the rest pose is a stable ~0° (quarter 0) and the flat gate (`|N| > 0.8 g` or plane `< 0.5 g`) does not trip. `ORIENT_INVERT_X 1` flips only the mapped H sign (Fluid left/right, and the auto-rotate tilt angle); V/N and the rest pose are unchanged.
- Bench calibration (board header, no code): `ORIENT_AXIS_SWAP`, `ORIENT_INVERT_X`, `ORIENT_INVERT_Y` fix
  the mount; `ORIENT_QUARTER_DIR` (+1/-1) flips the 90 deg direction if the screen turns the wrong way.
- `ORIENT_QUARTER_OFFSET 2`: the speaker's normal resting pose is IMU quarter 0, but that view needed a
  180° flip vs the old `TFT_ROTATION 2` upright. The offset is applied to display rotation and button
  remap (including when the MPU is not yet found). Other tilts still step by 90°. MPU is on SDA 8 / SCL 9.

### Screensavers (Game of Life / Fluid on the 240x240 ST7789)

`SS_ANIMATED_ENABLED` (`src/screensavers/ss_caps.h`) is on for PSRAM boards with an ILI9341 or ST7789_240
panel. Both savers render into a PSRAM RGB565 frame and push 16-row strips through the generic
`dsp.setAddrWindow` + `writePixels` path, so the ST7789 per-rotation GRAM offsets (80/0) apply in all four
rotations. Game of Life uses a panel-sized grid (240x240 on April, 320x240 on the ProS3) with the desk-toy render modes — 1:1, 2x zoom and 4x zoom — picked at random on start and auto-reseed; dirty-strip pushes keep the SPI bus short. Fluid uses a square 3x3 world, 34x34 grid
(~6.7 px cells, 760 particles, ~60% of the original 1240 fill; height 0.41, width 0.88) with the same world scale as the ProS3 (80 px/unit); it runs on core 0 priority 1
and draws on the display task (one frame buffer, no nested `startWrite`). Gravity comes from the MPU (SDA 8 /
SCL 9) in the displayed frame, including the web flip; without an MPU it points down the screen. The
quarter-turn (1 and 3) gravity mapping is unverified on this board.

### BT companion

| Signal | FeatherS3 | Node ESP32 (`nodemcu32s_bt_companion`) |
|--------|-----------|----------------------------------------|
| UART1 S3 TX -> Node RX2 | 43 | 16 |
| UART1 S3 RX <- Node TX2 | 44 | 17 |
| Wake S3 -> Node (EXT0, active **low**) | 7 (shared with Node IO0, 5 ms open-drain pulse) | IO0 (RTC_GPIO11) |
| Node 3V3 | 3V3_2 (LDO2) | 3V3 (power-cycle = reset) |
| Reset (open-drain EN) | unused (EN not connected) | EN (not wired) |
| Boot select (open-drain) | 7 (also the wake pulse) | IO0 |
| I2S BCK | 17 (shared with DAC) | 26 |
| I2S LRCK | 18 (shared) | 25 |
| I2S data | 14 (shared) | 22 |
| GND | GND | GND |

Node sleep/wake (Node branch `cursor/april-node-sleep-wake`, April NodeMCU-32S build only):

- The Node deep-sleeps after `AUTO_SLEEP_IDLE_MS` (30 s) with BT stopped and no UART traffic, and on the
  `SLEEP` command (reply `OK sleep`). Wake source is EXT0 on GPIO0 (RTC_GPIO11), level LOW, RTC pull-up on
  (plus the board's external ~10 k boot pull-up). If GPIO0 is already low it refuses to sleep.
- After every boot/wake the Node sends `READY wake=<ext0|boot>`; the Feather treats it as a PONG.
- While LDO2 is on the Feather keeps UART1 attached (GPIO43 idle-high) so the Node's RX is not
  floating. A high-Z TX was correct only when LDO2 was off (no back-power). Coupled noise on a
  floating RX was resetting the Node's idle timer so it never slept in the speaker. UART is
  parked high-Z again in `doSleep` immediately before LDO2 goes off. The boot path's
  `btcompanion_forceSleep()` can then actually deliver `SLEEP` (it was a no-op while UART was down).
- Before any BT use (BT TX enable, entering BT RX) the Feather runs `aprilNodeEnsureAwake()`: `PING`
  (`APRIL_NODE_PING_MS`); if no reply, **GPIO7 low for `APRIL_NODE_WAKE_PULSE_MS` (5 ms) then high-Z**
  (interrupts masked for the pulse), wait up to `APRIL_NODE_WAKE_WAIT_MS` for `READY`/`PONG` (PINGing
  after 600 ms), and retry the pulse **once**. It never uses the 600 ms pulse and never cycles LDO2 to wake.
- Leaving BT TX/RX sends `SLEEP`. A TX→RX switch keeps the Node up. After `SLEEP` the Feather waits
  `APRIL_NODE_SLEEP_SETTLE_MS` before re-waking so a dying Node can't answer the PING.
- **Strap risk:** GPIO0 is a boot strap. The wake reset samples it a few ms after the wake; if the pulse is
  still low then, the Node enters download mode (it will not answer; the retry pulse is delayed ~2 s,
  and a reset by the long timeout recovers it). Keep the pulse short; verify on the bench with 2 / 5 / 10 ms.
- The Feather's RX (GPIO44) may float while the Node sleeps (classic ESP32 cannot hold a non-RTC UART TX
  pad in deep sleep); the line is idle-high through the Node pad's last state in practice but is
  unverified. The UART is only read while BT is in use.
- **Verified in the speaker on 7 Dec 2026 (Feather 7035b40, Node cad291e).** Boot: `SLEEP` goes out with no reply
  (Node already asleep). Entering Bluetooth: `PING` unanswered, GPIO7 pulse, `READY wake=ext0`, `PONG`, then
  `HANDOVER` / `MODE RX` replies. Leaving: `MODE TX`, `SLEEP`, `OK sleep`, then silence. Log:
  `firmware-backups/april-feather-7035b40-bt-wake-test-20261207-114935.log` (local, not in git).
- Node flashing is **not** done through the Feather (see "Flashing the Node").

Receive name: "April's Speaker". Only one side drives the shared I2S lines; the Node sets them to
high-impedance inputs first thing in `setup()` and whenever it is not the active source.
Protocol: [BT_COMPANION.md](BT_COMPANION.md). Wiring PDF: [aprils-speaker-wiring.pdf](aprils-speaker-wiring.pdf).

### Flashing the Node

The Node's ESP32 ROM loader (and its boot log) use **UART0 (GPIO1 TX / GPIO3 RX)** only. The Feather link is on
the Node's **UART2 pins GPIO16 / GPIO17**, so nothing the Feather sends on IO43/IO44 can reach the loader.

- **Remove the Node and flash it over its own micro-USB** (CP2102 = UART0). The Node's USB is not accessible in
  the enclosure, and there is no PCB UART0 header (no space for extra pins). Read the MAC first
  (`esptool --chip esp32 read_mac`, Node `94:b9:7e:57:4f:70`), then
  `esptool --chip esp32 --port <port> write-flash 0x10000 .pio/build/nodemcu32s_bt_companion/firmware.bin`
  (app only; back up first). Do not plug the Node's USB in while it is installed (it can back-feed 3V3_2).
- **`/set?nodeflash=1` has been removed** from the April firmware (the command is not handled; the USB-to-UART1
  bridge is compiled out). It could not work anyway: the Feather link is on the Node's UART2, and the ROM loader
  only listens on UART0. There was never a serial `nodeflash 1` command. Details:
  [APRILS_SPEAKER_HARDWARE.md](APRILS_SPEAKER_HARDWARE.md#flashing-the-node).

### Build / upload

```bash
pio run -e aprils-speaker                 # build (fw_guard must print both OK lines)
pio run -e aprils-speaker -t upload       # needs platformio_private.ini, see below
pio run -e aprils-speaker -t uploadfs     # SPIFFS: data/ plus boards/aprils_speaker/data (empty now)
```

`tools/pio/verify_aprils_speaker_upload.py` runs before `upload` **and** `uploadfs`. It reads USB
descriptors only (no port is opened) and refuses unless:
1. `upload_port` is set in `platformio_private.ini` (gitignored; copy `platformio_private.ini.example`)
   and is connected;
2. it is the **only** Espressif (VID 0x303A) device plugged in;
3. it is not a ProS3 (product "ProS3", or a MAC in `custom_refuse_macs`, default the GoL ProS3);
4. it is a FeatherS3: PID 0x80D0/0x80D6 or product "FeatherS3" (UM/TinyUSB firmware), or, on the
   generic USB-Serial/JTAG PID 0x1001 (yoRadio itself, ROM download mode, identical on every S3), its
   serial number (the MAC) equals `custom_upload_mac`. Get the MAC from `pio device list` with only
   the FeatherS3 plugged in.

### Status

Builds and runs on the FeatherS3[D] in the speaker (`aprils-speaker`, main 7035b40): display, SD, IMU auto-rotate,
buttons and deep sleep, the MAX17048 battery readings, the 3V3_2 rail with the boost SHDN (confirmed), and the Node
link with sleep/wake (verified 7 Dec 2026). Not ported (not needed on a PSRAM S3, or would change the ProS3): the
no-PSRAM paths, April's boot reorder, the cached SD index, the clock-TTS gate and `HIDE_VU`. Still open: the PCB
itself (see [APRILS_SPEAKER_HARDWARE.md](APRILS_SPEAKER_HARDWARE.md) "Still to confirm"), including a check of the MAX17048 breakout schematic for 5 V I2C pull-ups.

Wiring map (PDF): [aprils-speaker-wiring.pdf](aprils-speaker-wiring.pdf), rev 6 (7 Dec 2026): block diagram,
power tree, FeatherS3[D] / HAT / Node pinouts, parts, net list and PCB notes. Regenerate it with
`python3 tools/docs/make_aprils_wiring_pdf.py` (data in `tools/docs/aprils_speaker_hw.py`, same data as
[hardware/aprils-speaker-netlist.csv](hardware/aprils-speaker-netlist.csv)).

### MQTT / controls notes

- MQTT uses the shared gitignored `mqttoptions.h` but April's own root topic `yoradio/april/` (`BOARD_MQTT_ROOT_TOPIC`), so it never shares topics with the radio.
- Home Assistant discovery device name is `yoRadio - April's Speaker` (`HA_DEVICE_NAME`). unique_ids and identifiers stay on the EEPROM mDNS name (`yoradio-<chipid>`), so existing entities are not duplicated and the name applies on the next boot without wiping other settings.
- MQTT client id is `yoradio-aprils-speaker` (`BOARD_MQTT_CLIENT_ID`; apostrophe/spaces are not safe in a client id). The radio's client id in `mqttoptions.h` is not applied on this board.
- mDNS / web-UI hostname and OTA name stay the EEPROM value `yoradio-<chipid>` (24-char field; a compile-time default would not override a name already saved). Bluetooth local name is already `April's Speaker`.
- Triple-tap on whichever button currently holds the MODE role (the roles rotate with the panel) cycles the screensaver Off -> Clock -> Game of Life -> Fluid -> Off (same as the ProS3; see Screensavers below). The 2 s MODE deep-sleep hold does not apply: MODE sleep is disabled here (sleep is the A hold above) and all four buttons keep the normal hold time for repeat.
