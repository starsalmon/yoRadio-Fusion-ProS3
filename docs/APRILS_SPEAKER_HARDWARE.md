## April's Speaker: hardware reference for schematic and PCB (rev 7, 7 Dec 2026)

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
17 are both on 3V3_2. There are no extra I2C pull-ups on any rail; the IMU breakout has its own on its VCC (3V3_2).
Node EN has no connection (no net). The Node's USB is not accessible in the enclosure, so the Node is pulled out
and flashed over its own USB.

Rev 6 (same day): boost VIN is the Feather BAT pad. The SD module is the CE09444 (own CS pin, no
pull-up): add 10 k to 3V3_2 on the PCB. There is no PCB UART0 header (no space for extra pins). The Feather
`/set?nodeflash=1` bridge is removed in firmware.

Rev 7 (same day): the MAX17048 is the FeatherS3's **onboard** fuel gauge, powered from the battery cell
(not a breakout, not from the 5 V rail). Cain's earlier "max is powered by the 5 V rail" referred to the
Pirate Audio HAT's audio DAC/amp (2x MAX98357A on pins 2 + 4). The 5 V / I2C pull-up caution and that
open item are removed.

### Parts

| Ref | Part | Notes |
|-----|------|-------|
| U1 | Unexpected Maker FeatherS3[D] | ESP32-S3, 16 MB QSPI flash, 8 MB PSRAM, LDO1 (3V3_1) and LDO2 (3V3_2, enable IO39, onsemi NCP167BMX330TBG). Onboard MAX17048 fuel gauge is powered from the battery cell (I2C 0x36, ALRT on IO2); not a breakout, not from the 5 V rail. |
| U2 | Node: NodeMCU-32S (ESP32-S, 38-pin) | A2DP companion, env `nodemcu32s_bt_companion`. **3V3 pin from 3V3_2** (confirmed). More efficient than boost then the Node's AMS1117, fewer parts; still check the NCP167 current rating against the total 3V3_2 load. EN is not connected. USB is not accessible in the enclosure: remove the Node to flash it. |
| U3 | Pololu S7V8F5 (#2123, "reg09b") | 5 V step-up/step-down, Vin 2.7-11.8 V, about 1 A. Pins SHDN, VIN, GND, VOUT. SHDN: off < 0.4 V, on > 1.2 V, internal 100 k pull-up to VIN |
| A1 | Pimoroni Pirate Audio 3W Amp HAT | ST7789 240x240, 2x MAX98357A, buttons A/B/X/Y, 40-pin header |
| M1 | MPU6050 breakout (GY-521 style) | I2C 0x68, AD0 and INT not connected. Has its own I2C pull-ups on VCC (3V3_2); no extra pull-ups on any rail. |
| M2 | microSD SPI breakout (Core Electronics CE09444) | Confirmed. 3.3 V only. Own CS pin, no CS pull-up on the module: add R2 10 k to 3V3_2 on the PCB. |
| R1 | 4.7 k | SHDN to GND |
| R2 | 10 k (PCB recommendation) | SD CS pull-up to 3V3_2 (not on the current CE09444) |
| BT1 | 1S LiPo | Feather JST. Charger and onboard MAX17048 fuel gauge on the Feather; the gauge is powered from the cell. |

### Power tree

```
USB-C 5 V ──┐
            ├─ U1 FeatherS3[D] (charger / power path) ── BT1 LiPo 1S (3.0-4.2 V)
BT1 LiPo ───┘      │
                   ├─ LDO1 ─► 3V3_1 : ESP32-S3, flash, PSRAM.  NOTHING external.  Always on.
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
                   └─ BAT ─► U3 VIN ─► U3 VOUT = V5 ─► A1 pins 2 + 4 only (2x MAX98357A DAC/amp).  V5 is off whenever 3V3_2 is off.
```

| Rail | Awake | Deep sleep | Loads |
|------|-------|------------|-------|
| VBAT | on | on | Feather; U3 VIN (SHDN leakage about 10 uA per volt of VIN, about 40 uA at 4.2 V) |
| 3V3_1 | on | on | Feather only |
| 3V3_2 | on | **off**, IO39 held low (`gpio_hold`) | HAT 3V3, IMU, SD, Node, U3 SHDN + R1, NeoPixel |
| V5 | on (SHDN high) | **off** (SHDN low) | HAT 2x MAX98357A DAC/amp (pins 2 + 4) |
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
| 1 | `VBAT` | U1 BAT (LiPo) | U3 VIN | VBAT 3.0-4.2 V | live | Boost input. Confirmed (Cain, 7 Dec): VIN is the Feather BAT pad, not USB 5 V. Pololu has no reverse-polarity protection. |
| 2 | `V5` | U3 VOUT | A1 pin 2 (5V) | 5 V | OFF (SHDN low) | Amp rail for the Pirate Audio HAT's 2x MAX98357A I2S DAC/amp. Up only while 3V3_2 is on. AMP_EN waits AMP_EN_AFTER_BOOST_MS (50 ms) after LDO2 rises. |
| 3 | `V5` | U3 VOUT | A1 pin 4 (5V) | 5 V | OFF (SHDN low) | Second 5 V pin of the HAT (same 2x MAX98357A rail). |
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
| 20 | `SD_CS` | U1 IO1 | M2 CS (2) | 3V3 logic | hi-Z | SDC_CS. Driven HIGH at boot (SD park). CE09444 confirmed: own CS pin, no pull-up on the module. PCB: add R2 10 k to 3V3_2 so CS cannot float if the Feather pad is hi-Z. |
| 21 | `SD_CS_PU` | M2 CS (2) / SD_CS | R2 (10 k) to 3V3_2 | 3V3_2 | OFF with 3V3_2 | PCB recommendation, not in the current build. Do not pull CS up to 3V3_1 or 5 V. |
| 22 | `I2S_BCLK` | U1 IO17 | A1 pin 12 (BCM18) + U2 IO26 (pin 10) | 3V3 logic | hi-Z | Shared with the Node: only one side drives, the other is high-Z. 100 R series already on the board. |
| 23 | `I2S_LRC` | U1 IO18 | A1 pin 35 (BCM19) + U2 IO25 (pin 9) | 3V3 logic | hi-Z | LRCK / WS. |
| 24 | `I2S_DATA` | U1 IO14 | A1 pin 40 (BCM21) + U2 IO22 (pin 36) | 3V3 logic | hi-Z | No MCLK (MAX98357A). Node: data in for BT send, data out while it is I2S master (BT receive). |
| 25 | `AMP_EN` | U1 IO3 | A1 pin 22 (BCM25) | 3V3 logic | held LOW | Active high 3.3 V logic, NOT a power pin. Amp on after I2S runs, off before I2S stops and before sleep. IO3 is a JTAG-source strap (eFuse not set). 1 k pulldown OK. |
| 26 | `BTN_A` | A1 pin 29 (BCM5) | U1 IO5 | 3V3 logic | RTC pull-up, wakes | BTN_LEFT. Active low. Hold ~2 s on the player screen = deep sleep. ext1 any-low wake. |
| 27 | `BTN_B` | A1 pin 31 (BCM6) | U1 IO6 | 3V3 logic | RTC pull-up, wakes | BTN_RIGHT. |
| 28 | `BTN_X` | A1 pin 36 (BCM16) | U1 IO12 | 3V3 logic | RTC pull-up, wakes | BTN_CENTER. |
| 29 | `BTN_Y` | A1 pin 18 (BCM24) | U1 IO11 | 3V3 logic | RTC pull-up, wakes | BTN_MODE. Older HATs use pin 38 (BCM20). |
| 30 | `I2C_SDA` | U1 IO8 | M1 SDA (+ on-board MAX17048) | 3V3 logic | hi-Z | Wire, 400 kHz. IMU pull-ups are on its VCC (3V3_2); no extra pull-ups were added on the board. Shared with the Feather's onboard MAX17048 (0x36), which is powered from the battery cell. |
| 31 | `I2C_SCL` | U1 IO9 | M1 SCL (+ on-board MAX17048) | 3V3 logic | hi-Z | Same bus as the onboard fuel gauge (0x36); IMU 0x68. The gauge stays cell-powered in sleep; firmware puts it into its own sleep over I2C (battery_prepare_for_deepsleep) before LDO2 drops, and must not touch the bus in deep sleep. |
| 32 | `BT_UART_TX` | U1 IO43 (UART1 TX) | U2 IO16 (RX, pin 27) | 3V3 logic | hi-Z (parked) | 115200 8N1. Idles HIGH while LDO2 is on (7035b40); parked hi-Z just before LDO2 goes off. The S3 ROM prints a junk burst here at every reset. |
| 33 | `BT_UART_RX` | U2 IO17 (TX, pin 28) | U1 IO44 (UART1 RX) | 3V3 logic | n/a | Node replies: PONG, READY wake=<ext0/boot>, OK sleep, STATUS ... |
| 34 | `NODE_IO0` | U1 IO7 (open-drain) | U2 IO0 (pin 25, RTC_GPIO11) | 3V3 logic | hi-Z | Wake: low for 5 ms then release (APRIL_NODE_WAKE_PULSE_MS), Node ext0 active low. Verified 7 Dec (READY wake=ext0). Never hold low across a Node reset: that is download mode. Node needs a ~10 k pull-up to 3V3_2 on IO0. |
| 35 | `(on-board)` | U1 IO2 | MAX17048 ALRT | - | - | BATTERY_INT, input pull-up. Not a header pin, not an ADC. The gauge is the Feather's onboard MAX17048, powered from the LiPo cell (always on with the battery). |
| 36 | `(on-board)` | U1 IO34 | VBUS sense | - | - | CHARGE_SENSE_PIN, USB present. |
| 37 | `(on-board)` | U1 IO39 | LDO2 enable (NCP167BMX330TBG) | - | held LOW | Pad-held low through deep sleep (gpio_hold). |
| 38 | `(on-board)` | U1 IO40 | RGB NeoPixel data | 3V3_2 | dark | The NeoPixel is powered from LDO2: dark in sleep. |
| 39 | `(on-board)` | U1 IO41 | BGS12WN6 RF switch | - | - | HIGH = u.FL, LOW = chip antenna. APRIL_USE_EXTERNAL_ANTENNA 1. |
| 40 | `(on-board)` | U1 IO13 | blue LED | - | - | Unused by firmware. |
| 41 | `ALS` | U1 IO4 (ADC1_CH3) | ALS-PT19 ambient light sensor (U2) | VDD_SPI (per UM schematic; not 3V3_2) | - | ALS_ANALOG_PIN 4: auto TFT backlight (ALS_ANALOG_ENABLE 1). Phototransistor read across a 100 k load (R17), raw mV not lux; read with 11 dB attenuation. Needs no enable pin. The sensor looks out of the Feather top: keep the enclosure window/light pipe in front of it. Source: UM FeatherS3[D] schematic P4 (sheet 1, BUTTONS & SENSORS). |
<!-- NETLIST:END -->

### Ambient light sensor (auto backlight)

The FeatherS3[D] has an on-board **ALS-PT19** phototransistor (U2) on **IO4 = ADC1_CH3** (Unexpected Maker FeatherS3[D]
schematic P4, sheet 1 "BUTTONS & SENSORS": collector to the `VDD_SPI` net, emitter to IO4 with a 100 k resistor R17 to GND; ESPHome's device page
and the UM helper libraries also list GPIO4 as the light sensor). It has no enable pin. The schematic shows its supply as `VDD_SPI`, not `3V3_2`, so it does not depend on LDO2
(UM's own wording for the Feather S3 Neo says "LDO2 powers RGB and light sensor", so treat the rail as unconfirmed until measured).
Firmware: `ALS_ANALOG_ENABLE 1`, `ALS_ANALOG_PIN 4` in `boards/aprils_speaker.h`. The backlight plugin reads it (8x oversampled
`analogReadMilliVolts`, EMA, log-scale map, hysteresis, slow ramp) and limits `BRIGHTNESS_PIN` (IO10, LEDC PWM via `analogWrite`);
the web/HA brightness slider is the maximum and the floor is `ALS_ANALOG_MIN_PCT` (10 %). The reading is raw mV across the 100 k load, not lux.
Tune with the `[ALS]` serial line or the `als_raw_mv` MQTT topic. **Enclosure:** the sensor is a small window on the Feather's top face; the
PCB/enclosure must leave it with a view of room light (a light pipe or hole), otherwise it will always read dark.

### Flashing the Node

- **The Node is removed from the enclosure and flashed over its own micro-USB** (CP2102 on UART0):
  `esptool --chip esp32 ... write-flash 0x10000 firmware.bin`. Check the MAC first (Node `94:b9:7e:57:4f:70`).
  Do not plug the Node's USB in while it is installed (it can back-feed 3V3_2). There is **no PCB UART0 header**
  (no space for extra pins) and no EN net.
- **Not possible through the Feather**, and the path is gone in firmware. The Feather link is on Node IO16/IO17
  (UART2); the ESP32 ROM loader only listens on UART0 (IO1/IO3). `/set?nodeflash=1` is no longer handled on April
  (the old USB-to-UART1 bridge is compiled out). There was never a serial `nodeflash 1` command.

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
8. **I2C** (IO8/IO9, shared with the Feather's onboard MAX17048 at 0x36). The IMU breakout has its own pull-ups
   on VCC (3V3_2); no extra pull-ups were added on any rail. The MAX17048 is the FeatherS3's onboard fuel gauge,
   powered from the battery cell (not a breakout, not from the 5 V rail), so it stays up with the battery.
   Firmware: `battery_prepare_for_deepsleep()` puts the gauge into its own sleep over I2C before LDO2 / 5 V drop,
   then the CPU sleeps (no further bus access); wake is a full reboot and `battery_init()` runs after
   `ldo2_initOn()` / `ldo2_waitBoostSettle()`.
9. **SD / SPI**: CE09444 confirmed (own CS pin, no pull-up on the module). Add **R2 10 k to 3V3_2** on the PCB, plus
   100 ohm series on CLK/MOSI/MISO/CS. TFT and SD share SCK/MOSI/MISO.
10. **Buttons**: active low, firmware enables internal pull-ups and keeps the RTC pull-ups powered in sleep. Do not
    add pull-ups to 3V3_2 (it is off in sleep) and check the HAT for any of its own first.
11. **LED caveat (3V3_2)**: any LED on 3V3_2 (Feather NeoPixel, Node power LED, breakout LEDs) is lit all the time the
    Feather is awake, including while the Node is deep-asleep, and dark in sleep, so it cannot show charge or sleep state.
12. **Straps and pins**: IO3 (AMP_EN) is a JTAG-source strap (eFuse not set, 1 k pulldown OK); IO0 (BOOT) unused.
    Header pad 13 is LDO2 3V3, not GPIO13. IO15/IO16 (vertical STEMMA QT) are free: the Node link no longer uses them.
13. **RF**: Feather u.FL antenna is selected by IO41 = HIGH; keep the Node's antenna end clear.

### Confirmed (Cain, 7 Dec 2026)

1. **Boost VIN** is the Feather BAT pad, not USB 5 V. The module in these docs is the Pololu S7V8F5 (#2123, "reg09b").
2. **Node supply:** 3V3_2 into the Node **3V3** pin (not 5 V). More efficient than boost then the Node's AMS1117, and
   fewer parts. Still check the NCP167 current rating against the total 3V3_2 load (open item 2 below).
3. **HAT 3V3:** pins 1 and 17 are both on 3V3_2.
4. **I2C:** no extra pull-ups were added on any rail. The IMU breakout has its own on its VCC, which is 3V3_2.
5. **Node flashing:** USB is not accessible in the enclosure. The Node is removed and flashed over its own USB. Do
   not plug USB in while the Node is installed. There is no PCB UART0 header (no space for extra pins) and no EN net.
   `/set?nodeflash=1` has been removed from the April firmware.
6. **MAX17048** is the FeatherS3's **onboard** fuel gauge, powered from the LiPo cell (not a breakout, not from
   the 5 V rail). The 5 V boost rail feeds only the Pirate Audio HAT's 2x MAX98357A I2S DAC/amp (pins 2 + 4).
7. **SD module** is the Core Electronics CE09444: it has its own CS pin and no CS pull-up. Add a 10 k pull-up to
   3V3_2 on the PCB (R2).

### Still to confirm

1. Button pull-ups: firmware assumes none external (`config.cpp`: "Buttons have no external pull-ups"). 3V3_2 is off in
   sleep and A still wakes it, which points at the internal/RTC pull-ups, but check the HAT schematic.
2. LDO2 load and heat (note 4): check the NCP167 (700 mA) against the total 3V3_2 load, including the Node.
3. The "3V3_2 LED caveat" (note 11): I read it as LEDs on 3V3_2 being lit while awake and dark in sleep. Correct me if
   you meant something else.
4. Boost start-up: is V5 up within 50 ms of 3V3_2 rising? If not raise `AMP_EN_AFTER_BOOST_MS`.
5. Feather header physical order on the PDF page 3 is carried from rev 3 (UM KiCad symbol): re-check against the footprint.

### Regenerating the PDF and net list

Edit [`tools/docs/aprils_speaker_hw.py`](../tools/docs/aprils_speaker_hw.py), then:

```bash
pip install reportlab
python3 tools/docs/make_aprils_wiring_pdf.py   # rewrites docs/aprils-speaker-wiring.pdf, docs/hardware/aprils-speaker-netlist.csv and the table above
```
