## April's Speaker: hardware reference for schematic and PCB (rev 5, 7 Dec 2026)

Current hardware and firmware, written so the schematic can be drawn and the PCB laid out from it.
Pins come from [`boards/aprils_speaker.h`](../boards/aprils_speaker.h) (yoRadio, `main` 7035b40) and the
Node's `include/options.h` (`COMPANION_BOARD_NODEMCU32S` block, branch `cursor/april-node-sleep-wake`
cad291e), not from memory. The same data drives the PDF [aprils-speaker-wiring.pdf](aprils-speaker-wiring.pdf)
and the CSV [hardware/aprils-speaker-netlist.csv](hardware/aprils-speaker-netlist.csv). Background, firmware
behaviour and controls are in [APRILS_SPEAKER.md](APRILS_SPEAKER.md); the Node protocol is in
[BT_COMPANION.md](BT_COMPANION.md).

What changed since rev 3 (30 Oct): the whole 3.3 V side except the Feather itself now runs from **3V3_2**
(Feather LDO2), which is off in deep sleep. The IMU, the SD card and the HAT 3V3 moved from 3V3_1 to 3V3_2;
3V3_1 feeds nothing external. The 5 V boost is a Pololu S7V8F5 whose SHDN is wired to 3V3_2, so sleep also
cuts 5 V (works, confirmed by Cain on 7 Dec). The Node link moved to Feather IO43/IO44; Node wake is a
5 ms GPIO7 pulse on Node IO0 (verified 7 Dec). The rev 3 items that no longer apply: UART on IO15/IO16, Node
EN/IO0 on IO9/IO8, wake on IO7 to Node IO33 (active high), IMU on IO3/IO43, Node 5 V from the boost, AMP_EN on IO44.

Rev 5 (same day, after Cain's confirm answers): Node 3V3 from 3V3_2 is confirmed (not 5 V; more efficient than
boost then the Node's AMS1117, fewer parts — still check the NCP167 against the total 3V3_2 load). HAT pins 1 and
17 are both on 3V3_2. There are no I2C pull-ups on any rail; the IMU breakout has its own on its VCC (3V3_2).
Node EN has no connection (no net). The Node's USB is not accessible in the enclosure, so the Node is pulled out
and flashed over its own USB; a PCB UART0 header is optional and does not include EN.

### Parts

| Ref | Part | Notes |
|-----|------|-------|
| U1 | Unexpected Maker FeatherS3[D] | ESP32-S3, 16 MB QSPI flash, 8 MB PSRAM, MAX17048 fuel gauge, LDO1 (3V3_1) and LDO2 (3V3_2, enable IO39, onsemi NCP167BMX330TBG) |
| U2 | Node: NodeMCU-32S (ESP32-S, 38-pin) | A2DP companion, env `nodemcu32s_bt_companion`. **3V3 pin from 3V3_2** (confirmed). More efficient than boost then the Node's AMS1117, fewer parts; still check the NCP167 current rating against the total 3V3_2 load. EN is not connected. USB is not accessible in the enclosure: remove the Node to flash it. |
| U3 | Pololu S7V8F5 (#2123, "reg09b") | 5 V step-up/step-down, Vin 2.7-11.8 V, about 1 A. Pins SHDN, VIN, GND, VOUT. SHDN: off < 0.4 V, on > 1.2 V, internal 100 k pull-up to VIN |
| A1 | Pimoroni Pirate Audio 3W Amp HAT | ST7789 240x240, 2x MAX98357A, buttons A/B/X/Y, 40-pin header |
| M1 | MPU6050 breakout (GY-521 style) | I2C 0x68, AD0 and INT not connected. Has its own I2C pull-ups on VCC (3V3_2); no extra pull-ups on any rail. |
| M2 | microSD SPI breakout (Core Electronics CE09444) | 3.3 V only, no regulator/level shifter |
| R1 | 4.7 k | SHDN to GND |
| BT1 | 1S LiPo | Feather JST |
| J2 | Node flash header (optional, not required) | GND, TXD0 (IO1), RXD0 (IO3), IO0. No EN. The Node is pulled out and flashed over its own USB, so this header is not required. |

### Power tree

```
USB-C 5 V ──┐
            ├─ U1 FeatherS3[D] (charger / power path) ── BT1 LiPo 1S (3.0-4.2 V)
BT1 LiPo ───┘      │
                   ├─ LDO1 ─► 3V3_1 : ESP32-S3, flash, PSRAM, MAX17048.  NOTHING external.  Always on.
                   │
                   ├─ LDO2 (IO39, NCP167BMX330TBG, 700 mA) ─► 3V3_2 : ON awake, OFF + IO39 held LOW in deep sleep
                   │        ├─ A1 HAT 3V3 (pins 1 + 17)
                   │        ├─ M1 IMU VCC
                   │        ├─ M2 SD VCC
                   │        ├─ U2 Node 3V3
                   │        ├─ on-board NeoPixel (IO40)
                   │        └─ U3 SHDN ──┬─ (direct)
                   │                     └─ R1 4.7 k ─► GND
                   │
                   └─ BAT ─► U3 VIN ─► U3 VOUT = V5 ─► A1 pins 2 + 4 (amp rail).  V5 is off whenever 3V3_2 is off.
```

| Rail | Awake | Deep sleep | Loads |
|------|-------|------------|-------|
| VBAT | on | on | Feather; U3 VIN (SHDN leakage about 10 uA per volt of VIN, about 40 uA at 4.2 V) |
| 3V3_1 | on | on | Feather only |
| 3V3_2 | on | **off**, IO39 held low (`gpio_hold`) | HAT 3V3, IMU, SD, Node, U3 SHDN + R1, NeoPixel |
| V5 | on (SHDN high) | **off** (SHDN low) | HAT amps |
| AMP_EN (IO3) | high while playing | held low | HAT pin 22 |

- **SHDN**: 3V3_2 at 3.3 V is above the 1.2 V "on" threshold. With 3V3_2 off, R1 and the internal 100 k pull-up
  give Vin x 4.7/104.7 = 0.19 V at 4.2 V, below the 0.4 V "off" threshold (it stays below up to Vin of about 8.9 V).
  R1 costs 0.7 mA while awake. Do not add a pull-up on SHDN and do not drive it from a GPIO.
- **Start-up** (`yoradio_on_setup`, `ldo2_waitBoostSettle`, `player.cpp`): IO39 high, 3V3_2 up, SHDN high, V5 up,
  then `AMP_EN_AFTER_BOOST_MS` (50 ms) and `AMP_EN_AFTER_I2S_MS` (50 ms) before AMP_EN goes high with I2S running.
- **Shut-down** (`Config::doSleep` / `doSleepW`): amp off (AMP_EN latched low), display asleep, UART TX and IO7
  parked high-Z (`btcompanion_parkForAprilSleep`), then IO39 low and held, then `esp_deep_sleep_start`.
- **Wake**: any of A/B/X/Y (IO5/6/12/11, ext1 any-low, internal RTC pull-ups kept on). Wake is a full reboot:
  3V3_2 comes back, the Node cold-boots and sends `READY wake=boot`.

### Node sleep / wake (verified 7 Dec 2026)

- Node link: UART 115200 8N1, Feather IO43 TX to Node IO16 RX, Node IO17 TX to Feather IO44 RX.
- Feather IO7 (open-drain) to Node IO0 (RTC_GPIO11): low for 5 ms (`APRIL_NODE_WAKE_PULSE_MS`) then high-Z wakes the
  Node from deep sleep (ext0, active low). Never hold IO0 low across a Node reset: that is download mode.
- Before BT use the Feather sends `PING`; with no `PONG` it pulses IO7, waits for `READY wake=ext0` (retries once).
  Leaving BT sends `DISCONNECT`, `SLEEP`; the Node answers `OK sleep` and deep-sleeps. It also sleeps by itself
  after 30 s with no BT and no UART command (`AUTO_SLEEP_IDLE_MS`).
- While 3V3_2 is on, the Feather's UART TX idles **high** (7035b40) so the Node's RX never floats; before Feather
  sleep, TX and IO7 go high-Z, then 3V3_2 drops.

### Net list

One row per connection. "In sleep" is the state during Feather deep sleep. Category colours match the PDF.

<!-- NETLIST:BEGIN (generated by tools/docs/make_aprils_wiring_pdf.py; edit tools/docs/aprils_speaker_hw.py) -->
| # | Net | From | To | Domain | In sleep | Notes |
|---|-----|------|----|--------|----------|-------|
| 1 | `VBAT` | U1 BAT (LiPo) | U3 VIN | VBAT 3.0-4.2 V | live | Boost input. Pololu has no reverse-polarity protection. Source pad (BAT) carried over from rev 3: confirm. |
| 2 | `V5` | U3 VOUT | A1 pin 2 (5V) | 5 V | OFF (SHDN low) | Amp rail. Up only while 3V3_2 is on. AMP_EN waits AMP_EN_AFTER_BOOST_MS (50 ms) after LDO2 rises. |
| 3 | `V5` | U3 VOUT | A1 pin 4 (5V) | 5 V | OFF (SHDN low) | Second 5 V pin of the HAT. |
| 4 | `3V3_2` | U1 LDO2 3V3 (header pad 13) | U3 SHDN | 3V3_2 | OFF | Direct connection. 3V3_2 high (> 1.2 V) = boost on. Works; verified by Cain 7 Dec. |
| 5 | `SHDN_PD` | U3 SHDN | R1 (4.7 k) to GND | 3V3_2 | low | Keeps SHDN < 0.4 V when LDO2 is off (internal 100 k pull-up to VIN gives about 0.19 V at 4.2 V). Costs 0.7 mA while awake. |
| 6 | `3V3_2` | U1 LDO2 3V3 | A1 pin 1 (3V3) | 3V3_2 | OFF | HAT logic. Both 3V3 pins (1 and 17) on 3V3_2 (confirmed, Cain 7 Dec). |
| 7 | `3V3_2` | U1 LDO2 3V3 | A1 pin 17 (3V3) | 3V3_2 | OFF | Feeds the ST7789 logic (confirmed on 3V3_2, Cain 7 Dec). Backlight blank = pin 17 not tied. |
| 8 | `3V3_2` | U1 LDO2 3V3 | M1 VCC | 3V3_2 | OFF | IMU. No draw in sleep. The breakout's own I2C pull-ups sit on this VCC (3V3_2). |
| 9 | `3V3_2` | U1 LDO2 3V3 | M2 VCC (pin 1) | 3V3_2 | OFF | SD card. No draw in sleep. |
| 10 | `3V3_2` | U1 LDO2 3V3 | U2 3V3 (pin 1) | 3V3_2 | OFF | Confirmed (Cain, 7 Dec): Node 3V3 pin from 3V3_2, not 5 V. More efficient than boost then the Node's AMS1117, and fewer parts. Still check the NCP167 current rating against the total 3V3_2 load. Power-cycling LDO2 is the only Node reset. |
| 11 | `3V3_1` | U1 3V3 (LDO1) | (no connection) | 3V3_1 | live | Nothing external uses 3V3_1 (Cain, 7 Dec). It only runs the Feather itself. |
| 12 | `GND` | U1 GND | A1 pins 6, 9, 14, 20, 25, 30, 34, 39 | GND | - | One common ground. |
| 13 | `GND` | U1 GND | U2 GND (pins 14, 32, 38), M1 GND, M2 GND (pin 6), U3 GND, R1 | GND | - |  |
| 14 | `SPI_SCK` | U1 IO36 (SCK) | A1 pin 23 (BCM11) + M2 CLK (4) | 3V3 logic | hi-Z | TFT 20 MHz (40 MHz while a screensaver runs), SD 10 MHz. Shared bus, SD_SHARE_TFT_SPI 1. 100 R series on SD lines recommended. |
| 15 | `SPI_MOSI` | U1 IO35 (MOSI) | A1 pin 19 (BCM10) + M2 MOSI (3) | 3V3 logic | hi-Z | Shared. |
| 16 | `SPI_MISO` | M2 MISO (5) | U1 IO37 (MISO) | 3V3 logic | hi-Z | The HAT does not use MISO. |
| 17 | `TFT_CS` | U1 IO38 | A1 pin 26 (BCM7, CE1) | 3V3 logic | hi-Z | TFT_CS. Driven HIGH at boot, no external pull-up in firmware. |
| 18 | `TFT_DC` | U1 IO33 | A1 pin 21 (BCM9) | 3V3 logic | hi-Z | TFT_DC. TFT_RST -1: the HAT has no reset line. |
| 19 | `BL_PWM` | U1 IO10 | A1 pin 33 (BCM13) | 3V3 logic | hi-Z | BRIGHTNESS_PIN, LEDC PWM. Set to 0 before sleep. |
| 20 | `SD_CS` | U1 IO1 | M2 CS (2) | 3V3 logic | hi-Z | SDC_CS. Driven HIGH at boot (SD park). Any pull-up must go to 3V3_2, not an always-on rail. |
| 21 | `I2S_BCLK` | U1 IO17 | A1 pin 12 (BCM18) + U2 IO26 (pin 10) | 3V3 logic | hi-Z | Shared with the Node: only one side drives, the other is high-Z. 100 R series already on the board. |
| 22 | `I2S_LRC` | U1 IO18 | A1 pin 35 (BCM19) + U2 IO25 (pin 9) | 3V3 logic | hi-Z | LRCK / WS. |
| 23 | `I2S_DATA` | U1 IO14 | A1 pin 40 (BCM21) + U2 IO22 (pin 36) | 3V3 logic | hi-Z | No MCLK (MAX98357A). Node: data in for BT send, data out while it is I2S master (BT receive). |
| 24 | `AMP_EN` | U1 IO3 | A1 pin 22 (BCM25) | 3V3 logic | held LOW | Active high 3.3 V logic, NOT a power pin. Amp on after I2S runs, off before I2S stops and before sleep. IO3 is a JTAG-source strap (eFuse not set). 1 k pulldown OK. |
| 25 | `BTN_A` | A1 pin 29 (BCM5) | U1 IO5 | 3V3 logic | RTC pull-up, wakes | BTN_LEFT. Active low. Hold ~2 s on the player screen = deep sleep. ext1 any-low wake. |
| 26 | `BTN_B` | A1 pin 31 (BCM6) | U1 IO6 | 3V3 logic | RTC pull-up, wakes | BTN_RIGHT. |
| 27 | `BTN_X` | A1 pin 36 (BCM16) | U1 IO12 | 3V3 logic | RTC pull-up, wakes | BTN_CENTER. |
| 28 | `BTN_Y` | A1 pin 18 (BCM24) | U1 IO11 | 3V3 logic | RTC pull-up, wakes | BTN_MODE. Older HATs use pin 38 (BCM20). |
| 29 | `I2C_SDA` | U1 IO8 | M1 SDA (+ on-board MAX17048) | 3V3 logic | hi-Z | Wire, 400 kHz. No I2C pull-ups on any rail (Cain, 7 Dec); the IMU breakout has its own on VCC (3V3_2). Shared with the on-board MAX17048. |
| 30 | `I2C_SCL` | U1 IO9 | M1 SCL (+ on-board MAX17048) | 3V3 logic | hi-Z | Same bus as the fuel gauge (0x36); IMU 0x68. Pull-ups are only those on the IMU board (to 3V3_2). |
| 31 | `BT_UART_TX` | U1 IO43 (UART1 TX) | U2 IO16 (RX, pin 27) | 3V3 logic | hi-Z (parked) | 115200 8N1. Idles HIGH while LDO2 is on (7035b40); parked hi-Z just before LDO2 goes off. The S3 ROM prints a junk burst here at every reset. |
| 32 | `BT_UART_RX` | U2 IO17 (TX, pin 28) | U1 IO44 (UART1 RX) | 3V3 logic | n/a | Node replies: PONG, READY wake=<ext0/boot>, OK sleep, STATUS ... |
| 33 | `NODE_IO0` | U1 IO7 (open-drain) | U2 IO0 (pin 25, RTC_GPIO11) | 3V3 logic | hi-Z | Wake: low for 5 ms then release (APRIL_NODE_WAKE_PULSE_MS), Node ext0 active low. Verified 7 Dec (READY wake=ext0). Never hold low across a Node reset: that is download mode. Node needs a ~10 k pull-up to 3V3_2 on IO0. |
| 34 | `NODE_TXD0` | U2 IO1 (TX0, pin 35) | J2 pin 2 (optional) | 3V3_2 | - | OPTIONAL header, not required (Node USB is not accessible in the enclosure; the Node is removed and flashed over its own USB). ROM loader is UART0 only; the Feather link (UART2 pins 16/17) cannot flash. No EN pin on J2. |
| 35 | `NODE_RXD0` | U2 IO3 (RX0, pin 34) | J2 pin 3 (optional) | 3V3_2 | - | OPTIONAL. No EN on J2. |
| 36 | `NODE_IO0` | U2 IO0 (pin 25) | J2 pin 4 (optional) | 3V3_2 | - | OPTIONAL. Shares the net with U1 IO7. Programmer pulls it low through an open-drain stage only. |
| 37 | `GND` | U2 GND | J2 pin 1 (optional) | GND | - | OPTIONAL. J2 carries no 3V3 (Node is already powered from 3V3_2) and no EN. |
| 38 | `(on-board)` | U1 IO2 | MAX17048 ALRT | - | - | BATTERY_INT, input pull-up. Not a header pin, not an ADC. |
| 39 | `(on-board)` | U1 IO34 | VBUS sense | - | - | CHARGE_SENSE_PIN, USB present. |
| 40 | `(on-board)` | U1 IO39 | LDO2 enable (NCP167BMX330TBG) | - | held LOW | Pad-held low through deep sleep (gpio_hold). |
| 41 | `(on-board)` | U1 IO40 | RGB NeoPixel data | 3V3_2 | dark | The NeoPixel is powered from LDO2: dark in sleep. |
| 42 | `(on-board)` | U1 IO41 | BGS12WN6 RF switch | - | - | HIGH = u.FL, LOW = chip antenna. APRIL_USE_EXTERNAL_ANTENNA 1. |
| 43 | `(on-board)` | U1 IO13 / IO4 | blue LED / ambient light sensor | - | - | Unused by firmware (BH1750_ENABLE 0). |
<!-- NETLIST:END -->

### Flashing the Node

- **Today (and in the finished speaker):** the Node's USB is not accessible in the enclosure, so the Node is
  **removed and flashed over its own micro-USB** (CP2102 on UART0):
  `esptool --chip esp32 ... write-flash 0x10000 firmware.bin`. Check the MAC first (Node `94:b9:7e:57:4f:70`).
  Do not plug the Node's USB in while it is installed (it can back-feed 3V3_2).
- **Not possible through the Feather.** The Feather link is on Node IO16/IO17 (UART2). The ESP32 ROM loader only
  listens on UART0 (IO1/IO3), so `/set?nodeflash=1` (a USB-to-UART1 bridge on Feather IO43/IO44) cannot reach it
  ("No serial data received", seen when tried). The old instruction to type `nodeflash 1` on the USB console is also
  wrong: the console does not accept it; only the web/HTTP `nodeflash=1` key exists.
- **A PCB flash header is optional, not required.** If you want one, J2 = GND, TXD0 (IO1), RXD0 (IO3), IO0.
  There is **no EN** on it (Node EN has no net at all) and no 3V3 (the Node is already powered from 3V3_2, so the
  Feather must be awake if you ever use J2). The IO0 net is shared with Feather IO7 (open-drain).

### PCB notes

1. **Rails**: put every off-Feather part (HAT 3V3 pins 1 and 17, IMU, SD, Node 3V3, SHDN) on 3V3_2, with any pull-up
   or protection for those parts on 3V3_2 as well. A pull-up to 3V3_1 or VBAT on a 3V3_2 device leaks in sleep.
2. **U3 SHDN**: direct to 3V3_2 plus R1 4.7 k to GND beside the pin. U3 has no reverse-polarity protection and
   steps *up* from a 1S LiPo (output current under 1 A at low battery, see the Pololu graph).
3. **Bulk capacitance**: at least 100 uF on 3V3_2 near the Node (BT TX peaks of 250-400 mA); bulk on V5 at the HAT
   5 V pins for amp peaks.
4. **LDO2 budget**: Node on 3V3_2 is more efficient than boost then the Node's AMS1117, and uses fewer parts, but
   3V3_2 now carries the Node (80-150 mA idle, up to 400 mA), HAT logic and backlight, SD (up to about 100 mA), IMU,
   NeoPixel and the SHDN pulldown. These are estimates. Check the NCP167 datasheet (700 mA, dropout, heat at Vin 5 V
   from USB) against the total 3V3_2 load before adding more.
5. **Node strap and wake**: IO0 needs a ~10 k pull-up to 3V3_2 (the NodeMCU board has it, a bare module does not).
   The NodeMCU already has EN RC; do not route EN (there is no EN net). Keep the IO0 net lightly loaded (no RC beyond
   about 1 nF): the Feather's 5 ms low pulse must end before the Node's wake reset samples the strap or it enters
   download mode. A 100-330 ohm series resistor between IO7 and IO0 is fine. Keep Node IO2/5/12/15 free of signals
   (boot straps).
6. **Node USB**: not accessible in the enclosure. The Node is removed and flashed over its own USB. Do not plug the
   Node's USB in while it is installed (it can back-feed 3V3_2).
7. **UART and I2S**: 100 ohm series on each line (already on the current build). TX idles high while awake. No pull-ups
   to 3V3_1 on the link lines.
8. **I2C** (IO8/IO9, shared with the on-board MAX17048): no I2C pull-ups on any rail. The IMU breakout has its own
   pull-ups on its VCC, which is 3V3_2.
9. **SD / SPI**: 100 ohm series on CLK/MOSI/MISO/CS, CS pull-up 10 k to 3V3_2. TFT and SD share SCK/MOSI/MISO.
10. **Buttons**: active low, firmware enables internal pull-ups and keeps the RTC pull-ups powered in sleep. Do not
    add pull-ups to 3V3_2 (it is off in sleep) and check the HAT for any of its own first.
11. **LED caveat (3V3_2)**: any LED on 3V3_2 (Feather NeoPixel, Node power LED, breakout LEDs) is lit all the time the
    Feather is awake, including while the Node is deep-asleep, and dark in sleep, so it cannot show charge or sleep state.
12. **Straps and pins**: IO3 (AMP_EN) is a JTAG-source strap (eFuse not set, 1 k pulldown OK); IO0 (BOOT) unused.
    Header pad 13 is LDO2 3V3, not GPIO13. IO15/IO16 (vertical STEMMA QT) are free: the Node link no longer uses them.
13. **RF**: Feather u.FL antenna is selected by IO41 = HIGH; keep the Node's antenna end clear.

### Confirmed (Cain, 7 Dec 2026)

1. **Node supply:** 3V3_2 into the Node **3V3** pin (not 5 V). More efficient than boost then the Node's AMS1117, and
   fewer parts. Still check the NCP167 current rating against the total 3V3_2 load (open item 4 below).
2. **HAT 3V3:** pins 1 and 17 are both on 3V3_2.
3. **I2C:** no pull-ups on any rail. The IMU breakout has its own on its VCC, which is 3V3_2.
4. **Node USB:** not accessible in the enclosure. The Node is removed and flashed over its own USB. Do not plug USB in
   while the Node is installed.
5. **Node EN:** no connection (no net). A PCB flash header is optional, not required, and does not include EN.

### Still to confirm

1. Boost part: this doc says Pololu S7V8F5 (#2123, "reg09b"); older docs said S13V10F5 (#4083). Confirm, and that VIN
   comes from the Feather BAT pad.
2. Button pull-ups: firmware assumes none external (`config.cpp`: "Buttons have no external pull-ups"). 3V3_2 is off in
   sleep and A still wakes it, which points at the internal/RTC pull-ups, but check the HAT schematic.
3. MAX17048: it is on the Feather and must stay powered in sleep (it is not on 3V3_2). Confirm.
4. LDO2 load and heat (note 4): check the NCP167 (700 mA) against the total 3V3_2 load, including the Node.
5. The "3V3_2 LED caveat" (note 11): I read it as LEDs on 3V3_2 being lit while awake and dark in sleep. Correct me if
   you meant something else.
6. Boost start-up: is V5 up within 50 ms of 3V3_2 rising? If not raise `AMP_EN_AFTER_BOOST_MS`.
7. Feather header physical order on the PDF page 3 is carried from rev 3 (UM KiCad symbol): re-check against the footprint.
8. SD module still the CE09444, and does its socket have its own CS pull-up?
9. Firmware: `/set?nodeflash=1` still reboots the Feather into a bridge that cannot work with this wiring and keeps
   the radio offline for up to 5 min. Disable or remove it? (Docs say it does not work; no firmware change made.)

### Regenerating the PDF and net list

Edit [`tools/docs/aprils_speaker_hw.py`](../tools/docs/aprils_speaker_hw.py), then:

```bash
pip install reportlab
python3 tools/docs/make_aprils_wiring_pdf.py   # rewrites docs/aprils-speaker-wiring.pdf, docs/hardware/aprils-speaker-netlist.csv and the table above
```
