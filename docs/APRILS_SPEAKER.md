## April's Speaker (`aprils-speaker`)

Board config: [`boards/aprils_speaker.h`](../boards/aprils_speaker.h) (selected by
`-DYORADIO_BOARD_APRILS_SPEAKER=1`). Env: `aprils-speaker` in [`platformio.ini`](../platformio.ini).
Moved here from the `aprils-speaker` repo (frozen; last commit there e470f33, which targeted the
Waveshare ESP32-S3-Zero). The speaker now uses an **Unexpected Maker FeatherS3**. The main PCB is
not final, so **every pin below is PROPOSED** until it is wired and bench-tested.

### Hardware

| Part | Detail |
|------|--------|
| MCU | Unexpected Maker **FeatherS3[D]** (not the original FeatherS3): ESP32-S3, 16 MB QSPI flash, 8 MB QSPI PSRAM, native USB. PlatformIO board `um_feathers3` (no `um_feathers3d` board exists yet; flash/PSRAM match). Antenna switch is onboard GPIO41 (leave LOW = onboard ant). |
| HAT | Pimoroni Pirate Audio 3W Amp: ST7789 240x240, 2x MAX98357A I2S DAC+amp (no MCLK; amp enable BCM25 pin 22, `AMP_EN` active high — pin not yet assigned, see below), buttons A/B/X/Y |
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
enable, IO40 RGB LED data, IO41 antenna switch (LOW = onboard, HIGH = u.FL; leave alone),
IO19/20 USB D-/D+. Header pad 13 is LDO2 3V3 out, not GPIO13. Strapping pins on the header: IO0
(BOOT, pulled high) and IO3 (`BOOST_EN`). IO15/IO16 are on the vertical STEMMA QT (LDO2) only.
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
| Button Y | 18 (24); older HATs 38 (20) | **11** | `BTN_MODE` | RTC GPIO; deep-sleep wake (`WAKE_PIN1`) |
| NeoPixel (onboard) | | 40 | `BUILTIN_NEOPIXEL_PIN` | fixed; needs LDO2 on |
| Battery | | 2 (MAX17048 INT), 34 (VBUS) | `BATTERY_INT`, `CHARGE_SENSE_PIN` | IO2 is not a header pin and is not an ADC |
| BT UART1 TX -> Node RX2 (16) | | **43** | `BT_COMPANION_UART_TX` | UART0 TX pad, GPIO-matrixed as UART1. Console stays USB CDC. The ROM prints its reset banner here, so the Node sees a brief junk burst on every Feather reset (same as the ProS3/HiGrow link). |
| BT UART1 RX <- Node TX2 (17) | | **44** | `BT_COMPANION_UART_RX` | UART0 RX pad; UART RX only, no longer a boost/amp pin |
| BT wake -> Node 33 | | **7** | `BT_COMPANION_WAKE_PIN` | free GPIO |
| Node EN (reset) | | **16** | `BT_COMPANION_NODE_EN_PIN` | open-drain, low = reset. **Not on the long headers** — vertical STEMMA QT (LDO2) only, P7+. Logic only; do not power the Node from 3V3_2 |
| Node IO0 (boot) | | **15** | `BT_COMPANION_NODE_BOOT_PIN` | open-drain, low only to enter the ROM loader. Same vertical STEMMA QT, not on the long headers |
| 5 V boost enable | | **3** | `BOOST_EN_PIN` (`BOOST_EN_ON HIGH`) | On the header. Active HIGH = boost on, LOW = shutdown. Driven LOW in the early constructor. Tie to GND with 1k so it stays off at reset. Override with `-DBOOST_EN_PIN=<gpio>` (255 disables). IO3 is a header strapping pin (JTAG-source only if that eFuse is set; UM default is not) |
| Amp / DAC enable, HAT pin 22 (BCM25) | 22 (25) | **none (255)** | `AMP_EN_PIN` (`AMP_EN_ON HIGH`) | Pimoroni: BCM25 "must be driven high to enable the DAC." Sequence still boost on, 80 ms, then amp on; amp off before boost off. **GPIO13 is not on the header** (onboard LED only). Every non-strap header GPIO is already used; the only unused header GPIO is IO0 (BOOT, pulled high — unsafe for active-HIGH AMP_EN, and a pulldown would force download mode). Left unassigned so the amp stays off via the MAX98357A pulldown. Set `-DAMP_EN_PIN=<gpio>` when a header pin is freed. `-DAMP_EN_ON=LOW` if inverted |
| MPU6050 SDA (auto-rotate) | | **8** | `ORIENT_SDA` | I2C1 / horizontal STEMMA QT (LDO1). Shared with the MAX17048 (`ORIENT_WIRE Wire`) |
| MPU6050 SCL (auto-rotate) | | **9** | `ORIENT_SCL` | I2C1 SCL. MPU VCC 3V3 (LDO1), GND, AD0 unconnected |

### FeatherS3[D] header audit (UM 2025 pinout card)

Main-header GPIOs, all of them: **0, 1, 3, 5, 6, 7, 8, 9, 10, 11, 12, 14, 17, 18, 33, 35, 36, 37, 38, 43, 44**.

| Header GPIO | Assignment | OK? |
|-------------|------------|-----|
| 0 | unused (BOOT strap, pulled high) | on header, not used — unsafe for active-HIGH AMP_EN |
| 1 | `SDC_CS` | yes |
| 3 | `BOOST_EN` | yes, but a strap (see above) |
| 5, 6, 11, 12 | Pirate Audio buttons A/B/Y/X | yes |
| 7 | BT wake | yes |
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
| 41 | onboard RF switch (not on header) | unused, stays LOW = onboard antenna |
| 4 | onboard ALS | unused — correct (not a header pin) |
| 13 | onboard blue LED | **was wrongly used as AMP_EN; removed** |
| 15, 16 | vertical STEMMA QT (LDO2), P7+ only | Node IO0 / Node EN — broken out, but not on the long headers |
| 39, 40 | onboard LDO2 enable / RGB data | firmware LDO2 + NeoPixel — correct |
| 19, 20, 45, 46 | USB / straps, not on header | unused — correct |

There is **no free non-strapping GPIO on the main headers** for `AMP_EN`. GPIO44 is UART RX only (`MUTE_PIN` is 255).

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
- The SD breakout can go on **LDO2** (3V3_2), like the ProS3, which keeps the card's inrush off the
  MCU rail.
- Pololu S13V10F5: 1 A max (S13V15F5/S13V20F5 are pin-compatible upgrades); no enable pin of its own.
  GPIO3 `BOOST_EN` (active HIGH, 1k pulldown to GND) should switch the 5 V with a MOSFET or similar
  so the converter is off at reset, while stopped, and through deep sleep.
- HAT pin 22 (BCM25) is the 3.3 V amp/DAC enable, not a 5 V rail. Drive it from `AMP_EN` (active
  HIGH) once a header pin is assigned (`-DAMP_EN_PIN=<gpio>`). Do not put 5 V on pin 22. Do not
  use GPIO13 (onboard LED, not broken out).
- Series resistors (~100 R) on the SD lines, as on the ProS3 PCB, are recommended.
- Backlight on but blank panel usually means pin 17 is not tied to 3V3.

### Battery

The FeatherS3[D] has no VBAT ADC divider. Battery state comes from the onboard MAX17048 fuel gauge
on I2C1 (SDA 8 / SCL 9, shared with the MPU; addresses 0x36 and 0x68). `BATTERY_INT` is GPIO2 (ALRT,
input pull-up, not an ADC). `CHARGE_SENSE_PIN 34` (VBUS) still reports USB present. Do not define
`BATTERY_ADC_PIN` or the MAX17048 path is skipped. Published over MQTT; the on-screen footer is
hidden (`HIDE_BAT 1`, no 240x240 layout yet). At 5 % on battery (no USB) it deep-sleeps; Y wakes it.
Idle auto sleep stays off.

### Controls

| Button | Press | Double-press | Long press |
|--------|-------|--------------|------------|
| A | Volume up (playlist: move, matched to screen) | Previous station | Fast volume up |
| B | Volume down (playlist: move) | Next station | Fast volume down |
| X | Play / stop (BT receive: mute) | Output speaker <-> BT send (ignored until the companion is wired) | Player <-> playlist |
| Y | Next mode (Web -> SD -> Podcast -> Bluetooth -> Web) | Bluetooth receive on/off (falls back to Web until wired) | nothing (`MODE_BUTTON_LONG_PRESS_SLEEP 0`) |

A/B volume direction is swapped by `BTN_VOLUME_INVERT_LR`, the playlist direction by
`BTN_STATIONS_INVERT_LR`.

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
- Bench calibration (board header, no code): `ORIENT_AXIS_SWAP`, `ORIENT_INVERT_X`, `ORIENT_INVERT_Y` fix
  the mount; `ORIENT_QUARTER_DIR` (+1/-1) flips the 90 deg direction if the screen turns the wrong way.
- `ORIENT_QUARTER_OFFSET 2`: the speaker's normal resting pose is IMU quarter 0, but that view needed a
  180° flip vs the old `TFT_ROTATION 2` upright. The offset is applied to display rotation and button
  remap (including when the MPU is not yet found). Other tilts still step by 90°. MPU is on SDA 8 / SCL 9.

### BT companion

| Signal | FeatherS3 | Node ESP32 (`nodemcu32s_bt_companion`) |
|--------|-----------|----------------------------------------|
| UART1 S3 TX -> Node RX2 | 43 | 16 |
| UART1 S3 RX <- Node TX2 | 44 | 17 |
| Wake S3 -> Node (EXT0, active high) | 7 | 33 |
| Reset (open-drain) | 16 | EN |
| Boot select (open-drain) | 15 | IO0 |
| I2S BCK | 17 (shared with DAC) | 26 |
| I2S LRCK | 18 (shared) | 25 |
| I2S data | 14 (shared) | 22 |
| GND | GND | GND |

Node GPIO numbers are unchanged (TX 17, RX 16, WAKE 33). Only the Feather end of the UART and the
EN/IO0 wires moved. The Node firmware comments were updated on a sibling branch; no Node pin change
is required.

Receive name: "April's Speaker". Only one side drives the shared I2S lines; the Node sets them to
high-impedance inputs first thing in `setup()` and whenever it is not the active source.
Protocol: [BT_COMPANION.md](BT_COMPANION.md). Wiring PDF: [aprils-speaker-wiring.pdf](aprils-speaker-wiring.pdf).

### Flashing the Node through the FeatherS3

The S3 can act as a USB <-> UART bridge to the Node's ROM loader (`src/core/node_flash.cpp`):

```bash
curl "http://<speaker-ip>/set?nodeflash=1"      # or type: nodeflash 1  on the USB console
# S3 reboots into the bridge (no WiFi/audio), holds Node IO0 low and pulses EN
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
MPU (now 8/9), Node EN/IO0 (now 16/15), `BOOST_EN` (GPIO3) and `AMP_EN` (unassigned; GPIO13 was wrong). Trust the table above
until the PDF is redrawn.

### MQTT / controls notes

- MQTT uses the shared gitignored `mqttoptions.h` but April's own root topic `yoradio/april/` (`BOARD_MQTT_ROOT_TOPIC`), so it never shares topics with the radio.
- Triple-tap on whichever button currently holds the MODE role (the roles rotate with the panel) cycles the screensaver Off <-> Clock (the animated savers are ILI9341-only). The 2 s MODE deep-sleep hold does not apply: MODE sleep is disabled here and all four buttons keep the normal hold time for repeat.
