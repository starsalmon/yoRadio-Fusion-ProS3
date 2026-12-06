## April's Speaker (`aprils-speaker`)

Board config: [`boards/aprils_speaker.h`](../boards/aprils_speaker.h) (selected by
`-DYORADIO_BOARD_APRILS_SPEAKER=1`). Env: `aprils-speaker` in [`platformio.ini`](../platformio.ini).
Moved here from the `aprils-speaker` repo (frozen; last commit there e470f33, which targeted the
Waveshare ESP32-S3-Zero). The speaker now uses an **Unexpected Maker FeatherS3**. The main PCB is
not final, so **every pin below is PROPOSED** until it is wired and bench-tested.

### Hardware

| Part | Detail |
|------|--------|
| MCU | Unexpected Maker **FeatherS3[D]** (not the original FeatherS3): ESP32-S3, 16 MB QSPI flash, 8 MB QSPI PSRAM, native USB. PlatformIO board `um_feathers3` (no `um_feathers3d` board exists yet; flash/PSRAM match). Antenna switch is onboard GPIO41 (HIGH = u.FL; `APRIL_USE_EXTERNAL_ANTENNA 1` drives it HIGH before WiFi init). |
| HAT | Pimoroni Pirate Audio 3W Amp: ST7789 240x240, 2x MAX98357A I2S DAC+amp (no MCLK; amp enable BCM25 pin 22, `AMP_EN` GPIO3 active high), buttons A/B/X/Y |
| microSD | Separate 3.3 V breakout on the display's SPI bus (SD park design, as on the ProS3) |
| BT companion | Node ESP32 (NodeMCU-32S), pins assigned below (not yet bench-tested) |
| 5 V | Pololu S13V10F5 (#4083) 5 V 1 A buck-boost from FeatherS3 BAT, feeds HAT pins 2/4 (and, proposed, the Node 5V) |
| Battery | LiPo on the FeatherS3[D] JST; MAX17048 on I2C1 (8/9), INT on IO2; VBUS sense IO34 (`src/battery/battery.cpp`) |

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

### Pins (PROPOSED)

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
| BT UART1 TX -> Node RX2 (16) | | **43** | `BT_COMPANION_UART_TX` | UART0 TX pad, GPIO-matrixed as UART1. Console stays USB CDC. The ROM prints its reset banner here, so the Node sees a brief junk burst on every Feather reset (same as the ProS3/HiGrow link). |
| BT UART1 RX <- Node TX2 (17) | | **44** | `BT_COMPANION_UART_RX` | UART0 RX pad; UART RX only, no longer a boost/amp pin |
| BT wake -> Node 33 | | unused (**255**) | `BT_COMPANION_WAKE_PIN` | No dedicated wake wire. The Node wakes from its own deep sleep on **IO0** (see the Node IO0 row: GPIO7 short pulse) |
| Node 3V3 | | **3V3_2** (LDO2, GPIO39) | `LDO2_ENABLE` | Node is powered only from LDO2. ON for the whole Feather awake period (audio included, even when BT is idle). Off in deep sleep (GPIO39 held low) and during a nodeflash power-cycle (that cycle is the Node reset). Planned: boost SHDN also tied to 3V3_2 with a 4.7 k pulldown |
| Node EN (reset) | | unused (**255**, was 16) | `BT_COMPANION_NODE_EN_PIN` | EN is not connected. GPIO16 (vertical STEMMA) is free |
| Node IO0 (boot) | | **7** | `BT_COMPANION_NODE_BOOT_PIN` | open-drain. **Two uses:** (1) *Node wake* — low for `APRIL_NODE_WAKE_PULSE_MS` (**5 ms**, tune 2–10) then released, wakes the Node from deep sleep (EXT0, active low); (2) *nodeflash* — held low across an LDO2 cycle to enter the ROM loader. Released / high-Z at boot so the Node's IO0 pull-up starts the app. On the long header (was GPIO15; Cain: cannot use 15) |
| 5 V boost enable | | unused (**255**) | `BOOST_EN_PIN` | The panel needs 5 V, so the boost stays on and is not GPIO-driven. Override with `-DBOOST_EN_PIN=<gpio>` only if a shutdown pin is wired later |
| Amp / DAC enable, HAT pin 22 (BCM25) | 22 (25) | **3** | `AMP_EN_PIN` (`AMP_EN_ON HIGH`) | Pimoroni: BCM25 "must be driven high to enable the DAC." Amp on after I2S clocks are running (`AMP_EN_AFTER_I2S_MS` 50), off before I2S stop and before deep sleep. Early constructor drives GPIO3 LOW. A 1k pulldown to GND is fine (MAX98357A already has an internal pulldown). IO3 is a header strapping pin (JTAG-source only if that eFuse is set; UM default is not). **GPIO13 is not on the header** (onboard LED only). `-DAMP_EN_ON=LOW` if inverted |
| Antenna RF switch | | **41** (onboard) | `RF_SWITCH` / `APRIL_USE_EXTERNAL_ANTENNA 1` | Infineon BGS12WN6: HIGH = u.FL, LOW = chip antenna. Driven HIGH as early as the static constructor, before WiFi init. Set `APRIL_USE_EXTERNAL_ANTENNA` to 0 for the onboard chip antenna |
| MPU6050 SDA (auto-rotate) | | **8** | `ORIENT_SDA` | I2C1 / horizontal STEMMA QT (LDO1). Shared with the MAX17048 (`ORIENT_WIRE Wire`) |
| MPU6050 SCL (auto-rotate) | | **9** | `ORIENT_SCL` | I2C1 SCL. MPU VCC 3V3 (LDO1), GND, AD0 unconnected |

### FeatherS3[D] header audit (UM 2025 pinout card)

Main-header GPIOs, all of them: **0, 1, 3, 5, 6, 7, 8, 9, 10, 11, 12, 14, 17, 18, 33, 35, 36, 37, 38, 43, 44**.

| Header GPIO | Assignment | OK? |
|-------------|------------|-----|
| 0 | unused (BOOT strap, pulled high) | on header, not used — still unsafe for active-HIGH outputs with a pulldown |
| 1 | `SDC_CS` | yes |
| 3 | `AMP_EN` (HAT pin 22) | yes, a JTAG-source strap (UM default eFuse is not set); 1k pulldown is fine |
| 5, 6, 11, 12 | Pirate Audio buttons A/B/Y/X | yes |
| 7 | Node IO0 (`BT_COMPANION_NODE_BOOT_PIN`) | yes — open-drain, released / high-Z at boot |
| 8, 9 | MPU SDA/SCL and MAX17048 (I2C1 / horizontal STEMMA, LDO1) | yes, one bus (`Wire`) |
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
- Buttons are active low. The HAT has pull-ups **and** the firmware enables the internal pull-ups.
- The companion UART is UART1 on pins 43/44. Rewire from the old 15/16 UART and 8/9 EN/IO0/MPU pins;
  the wiring PDF predates this remap and is stale.

### Power

| Pi HAT pin | Signal | FeatherS3 |
|------------|--------|-----------|
| **17** | 3V3, **feeds the display logic** | 3V3 (LDO1) |
| 1 | 3V3 | 3V3 (LDO1) |
| 2 / 4 | 5V (amp rail) | Pololu S13V10F5 VOUT (VIN = FeatherS3 BAT) |
| 6, 9, 14, 20, 25, 30, 34, 39 | GND | GND |

- Feed the HAT's 3V3 from **LDO1** (always on). LDO2 turns off in deep sleep, so HAT pull-ups on LDO2
  would float the buttons and could cause false wakes.
- Do **not** put the SD breakout on LDO2 now that the Node is powered from 3V3_2. Feed the SD from
  LDO1, or accept that nodeflash (an LDO2 cycle) would also drop the card.
- Pololu S13V10F5: 1 A max (S13V15F5/S13V20F5 are pin-compatible upgrades); no enable pin of its own.
  The panel needs 5 V, so the boost stays on and `BOOST_EN_PIN` is 255 (not driven).
- HAT pin 22 (BCM25) is the 3.3 V amp/DAC enable, not a 5 V rail. It is driven from `AMP_EN` GPIO3
  (active HIGH). Do not put 5 V on pin 22. Do not use GPIO13 (onboard LED, not broken out).
- **LDO2 (GPIO39)** is an onsemi **NCP167BMX330TBG** 3.3 V, 700 mA LDO (FeatherS3[D] schematic
  `schematic-feathers3d-p1.pdf`; UM advertises 2× 700 mA). It powers the onboard RGB NeoPixel
  (GPIO40), the vertical STEMMA QT 3V3, and the Node. ALS (IO4) is on the main (LDO1) rail. The
  HAT 3V3 / display stay on LDO1. **LDO2 is ON whenever the Feather is awake** (audio included),
  even when BT is idle, so the Node stays running. It is driven LOW and pad-held in deep sleep,
  and is power-cycled only for `nodeflash`. After Cain wires the Pololu S7V8F5 (reg09b) SHDN pin
  to 3V3_2 with a 4.7 k pulldown to GND, sleep will also cut 5 V (panel backlight). Until that
  rewire, the existing boost still runs on its own. AMP_EN still waits `AMP_EN_AFTER_BOOST_MS`
  after LDO2 rises, then `AMP_EN_AFTER_I2S_MS`, so the startup order is ready for the rewire.
  The onboard NeoPixel is powered with LDO2 (dark in sleep); NeoStatus is left as-is.
  UART TX (GPIO43, would idle high) and Node IO0 (GPIO7) are detached / high-Z while the Node is
  unpowered. I2S and UART already have 100 Ω series resistors, so shared I2S to the amp
  (GPIO 17/18/14, also wired to the Node) is left running during radio play.
- Node draw is typically ~80–150 mA idle and ~250–400 mA on Wi‑Fi/BT TX peaks, sometimes short
  spikes higher. 700 mA should have margin for the Node plus a few mA for the NeoPixel, but
  simultaneous Wi‑Fi+BT TX can approach the rating; a bulk capacitor on the Node 3V3 is wise, and
  other hungry loads should not share LDO2.
- Node reset / download-mode entry: hold GPIO7 (Node IO0) low, cycle LDO2, then release IO0
  (high-Z). There is no EN wire. GPIO7 is released / high-Z at every normal boot so the Node
  starts its app.
- Series resistors (~100 R) on the SD lines, as on the ProS3 PCB, are recommended.
- I2S and UART already have **100 Ω series resistors** on the board (Cain), so those lines are
  not parked in firmware beyond UART TX high-Z while the Node is unpowered.
- Backlight on but blank panel usually means pin 17 is not tied to 3V3.

### Battery

The FeatherS3[D] has no VBAT ADC divider. Battery state comes from the onboard MAX17048 fuel gauge
on I2C1 (SDA 8 / SCL 9, shared with the MPU; addresses 0x36 and 0x68). `BATTERY_INT` is GPIO2 (ALRT,
input pull-up, not an ADC). `CHARGE_SENSE_PIN 34` (VBUS) still reports USB present. Do not define
`BATTERY_ADC_PIN` or the MAX17048 path is skipped. The footer shows a 22x12 battery icon and a DejaVu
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
amp off, then drives LDO2 (GPIO39) low and pad-holds it through deep sleep (Node off; 5 V / backlight
will also drop once boost SHDN is wired to 3V3_2). All four buttons wake it: A/B/X/Y are GPIO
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
- nodeflash is unchanged (GPIO7 held low + LDO2 cycle).

Receive name: "April's Speaker". Only one side drives the shared I2S lines; the Node sets them to
high-impedance inputs first thing in `setup()` and whenever it is not the active source.
Protocol: [BT_COMPANION.md](BT_COMPANION.md). Wiring PDF: [aprils-speaker-wiring.pdf](aprils-speaker-wiring.pdf).

### Flashing the Node through the FeatherS3

The S3 can act as a USB <-> UART bridge to the Node's ROM loader (`src/core/node_flash.cpp`):

```bash
curl "http://<speaker-ip>/set?nodeflash=1"      # or type: nodeflash 1  on the USB console
# S3 reboots into the bridge (no WiFi/audio), holds Node IO0 low and power-cycles LDO2
esptool --chip esp32 --port /dev/cu.usbmodemXXXX --before no-reset --after no-reset -b 460800 \
  write-flash 0x10000 .pio/build/nodemcu32s_bt_companion/firmware.bin
```

- `--before no-reset` is required: esptool's DTR/RTS reset would reset the FeatherS3, not the Node.
  (esptool 4.x spelling: `--before no_reset --after no_reset write_flash`.)
- Baud changes are followed automatically (the bridge watches esptool's CHANGE_BAUDRATE command).
- 30 s after the last traffic (5 min if nothing connects) the S3 resets the Node into its app and
  restarts normally. If the S3 is reset mid-session it releases the Node into its app on the next boot.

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

Builds from this repo; never flashed from it, and never run on a FeatherS3. Bench-test: the pin map,
the shared-bus display lock (instead of April's old `startWrite` mutex), battery readings. Not ported
(not needed on a PSRAM S3, or would change the ProS3): the no-PSRAM paths, April's boot reorder, the
cached SD index, the clock-TTS gate and `HIDE_VU`.

Wiring map (PDF): [aprils-speaker-wiring.pdf](aprils-speaker-wiring.pdf) — **stale** for UART (now 43/44),
MPU (now 8/9), Node power (3V3_2 / LDO2; EN not connected; IO0 on GPIO7, not 15), `AMP_EN` (GPIO3), `BOOST_EN` (not driven),
wake unused, and u.FL on GPIO41. Trust the table above until the PDF is redrawn.

### MQTT / controls notes

- MQTT uses the shared gitignored `mqttoptions.h` but April's own root topic `yoradio/april/` (`BOARD_MQTT_ROOT_TOPIC`), so it never shares topics with the radio.
- Home Assistant discovery device name is `yoRadio - April's Speaker` (`HA_DEVICE_NAME`). unique_ids and identifiers stay on the EEPROM mDNS name (`yoradio-<chipid>`), so existing entities are not duplicated and the name applies on the next boot without wiping other settings.
- MQTT client id is `yoradio-aprils-speaker` (`BOARD_MQTT_CLIENT_ID`; apostrophe/spaces are not safe in a client id). The radio's client id in `mqttoptions.h` is not applied on this board.
- mDNS / web-UI hostname and OTA name stay the EEPROM value `yoradio-<chipid>` (24-char field; a compile-time default would not override a name already saved). Bluetooth local name is already `April's Speaker`.
- Triple-tap on whichever button currently holds the MODE role (the roles rotate with the panel) cycles the screensaver Off -> Clock -> Game of Life -> Fluid -> Off (same as the ProS3; see Screensavers below). The 2 s MODE deep-sleep hold does not apply: MODE sleep is disabled here (sleep is the A hold above) and all four buttons keep the normal hold time for repeat.
