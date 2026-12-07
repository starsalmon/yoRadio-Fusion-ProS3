"""April's Speaker: single source of truth for the hardware docs (rev 5, 7 Dec 2026).

Everything in docs/aprils-speaker-wiring.pdf, docs/hardware/aprils-speaker-netlist.csv and the net
list table in docs/APRILS_SPEAKER_HARDWARE.md is generated from this file by
tools/docs/make_aprils_wiring_pdf.py. Pins come from boards/aprils_speaker.h (yoRadio) and
include/options.h (Node, COMPANION_BOARD_NODEMCU32S block), not from memory. Edit here, regenerate.
"""

REV = "rev 5"
DATE = "7 Dec 2026"
FW_REF = "yoRadio-Fusion-ProS3 main 7035b40 (boards/aprils_speaker.h, env aprils-speaker)"
NODE_REF = "BT-A2DP-Source-HiGrow cursor/april-node-sleep-wake cad291e (include/options.h, env nodemcu32s_bt_companion)"

# ---- reference designators -------------------------------------------------------------------
PARTS = [
    ("U1", "Unexpected Maker FeatherS3[D]", "ESP32-S3, 16 MB QSPI flash, 8 MB QSPI PSRAM, USB-C, LiPo JST, MAX17048 fuel gauge, 2 LDOs (LDO1 = 3V3_1, LDO2 = 3V3_2, EN = IO39)"),
    ("U2", "Node: NodeMCU-32S (ESP32-S, 38-pin)", "Classic-BT A2DP companion, firmware BT-A2DP-Source-HiGrow env nodemcu32s_bt_companion. 3V3 pin fed from 3V3_2 (confirmed; more efficient than boost then AMS1117, fewer parts). EN is not connected. USB not accessible in the enclosure: remove the Node to flash it."),
    ("U3", "Pololu S7V8F5 (#2123, 'reg09b')", "5 V step-up/step-down, Vin 2.7-11.8 V, about 1 A. Pins SHDN, VIN, GND, VOUT. SHDN: off < 0.4 V, on > 1.2 V, internal 100 k pull-up to VIN"),
    ("A1", "Pimoroni Pirate Audio 3W Amp HAT", "40-pin Pi header: ST7789 240x240 SPI LCD, 2x MAX98357A I2S DAC/amp, buttons A/B/X/Y, amp enable on pin 22"),
    ("M1", "MPU6050 breakout (GY-521 style)", "Accelerometer for auto-rotate and Fluid gravity. I2C 0x68 (0x69 also probed), AD0 and INT unconnected. Has its own I2C pull-ups on VCC (3V3_2); no extra pull-ups on any rail."),
    ("M2", "microSD SPI breakout (Core Electronics CE09444)", "3.3 V only, no regulator or level shifter. Pins VCC, CS, MOSI, CLK, MISO, GND"),
    ("R1", "4.7 k resistor", "SHDN pulldown: Pololu SHDN to GND, so SHDN is low whenever 3V3_2 is off"),
    ("BT1", "1S LiPo", "On the FeatherS3[D] JST. Charger and MAX17048 are on the Feather"),
]

# ---- nets (one row per connection) -----------------------------------------------------------
# cat: spi i2s btn bt power gnd ctrl onboard caution
# sleep: state in deep sleep (hold A 2 s on the player screen)
NETS = [
 # ---- power
 dict(cat="power", net="VBAT", frm="U1 BAT (LiPo)", to="U3 VIN", dom="VBAT 3.0-4.2 V", sleep="live",
      note="Boost input. Pololu has no reverse-polarity protection. Source pad (BAT) carried over from rev 3: confirm."),
 dict(cat="power", net="V5", frm="U3 VOUT", to="A1 pin 2 (5V)", dom="5 V", sleep="OFF (SHDN low)",
      note="Amp rail. Up only while 3V3_2 is on. AMP_EN waits AMP_EN_AFTER_BOOST_MS (50 ms) after LDO2 rises."),
 dict(cat="power", net="V5", frm="U3 VOUT", to="A1 pin 4 (5V)", dom="5 V", sleep="OFF (SHDN low)", note="Second 5 V pin of the HAT."),
 dict(cat="power", net="3V3_2", frm="U1 LDO2 3V3 (header pad 13)", to="U3 SHDN", dom="3V3_2", sleep="OFF",
      note="Direct connection. 3V3_2 high (> 1.2 V) = boost on. Works; verified by Cain 7 Dec."),
 dict(cat="power", net="SHDN_PD", frm="U3 SHDN", to="R1 (4.7 k) to GND", dom="3V3_2", sleep="low",
      note="Keeps SHDN < 0.4 V when LDO2 is off (internal 100 k pull-up to VIN gives about 0.19 V at 4.2 V). Costs 0.7 mA while awake."),
 dict(cat="power", net="3V3_2", frm="U1 LDO2 3V3", to="A1 pin 1 (3V3)", dom="3V3_2", sleep="OFF", note="HAT logic. Both 3V3 pins (1 and 17) on 3V3_2 (confirmed, Cain 7 Dec)."),
 dict(cat="power", net="3V3_2", frm="U1 LDO2 3V3", to="A1 pin 17 (3V3)", dom="3V3_2", sleep="OFF", note="Feeds the ST7789 logic (confirmed on 3V3_2, Cain 7 Dec). Backlight blank = pin 17 not tied."),
 dict(cat="power", net="3V3_2", frm="U1 LDO2 3V3", to="M1 VCC", dom="3V3_2", sleep="OFF", note="IMU. No draw in sleep. The breakout's own I2C pull-ups sit on this VCC (3V3_2)."),
 dict(cat="power", net="3V3_2", frm="U1 LDO2 3V3", to="M2 VCC (pin 1)", dom="3V3_2", sleep="OFF", note="SD card. No draw in sleep."),
 dict(cat="power", net="3V3_2", frm="U1 LDO2 3V3", to="U2 3V3 (pin 1)", dom="3V3_2", sleep="OFF",
      note="Confirmed (Cain, 7 Dec): Node 3V3 pin from 3V3_2, not 5 V. More efficient than boost then the Node's AMS1117, and fewer parts. Still check the NCP167 current rating against the total 3V3_2 load. Power-cycling LDO2 is the only Node reset."),
 dict(cat="power", net="3V3_1", frm="U1 3V3 (LDO1)", to="(no connection)", dom="3V3_1", sleep="live",
      note="Nothing external uses 3V3_1 (Cain, 7 Dec). It only runs the Feather itself."),
 dict(cat="gnd", net="GND", frm="U1 GND", to="A1 pins 6, 9, 14, 20, 25, 30, 34, 39", dom="GND", sleep="-", note="One common ground."),
 dict(cat="gnd", net="GND", frm="U1 GND", to="U2 GND (pins 14, 32, 38), M1 GND, M2 GND (pin 6), U3 GND, R1", dom="GND", sleep="-", note=""),
 # ---- SPI
 dict(cat="spi", net="SPI_SCK", frm="U1 IO36 (SCK)", to="A1 pin 23 (BCM11) + M2 CLK (4)", dom="3V3 logic", sleep="hi-Z",
      note="TFT 20 MHz (40 MHz while a screensaver runs), SD 10 MHz. Shared bus, SD_SHARE_TFT_SPI 1. 100 R series on SD lines recommended."),
 dict(cat="spi", net="SPI_MOSI", frm="U1 IO35 (MOSI)", to="A1 pin 19 (BCM10) + M2 MOSI (3)", dom="3V3 logic", sleep="hi-Z", note="Shared."),
 dict(cat="spi", net="SPI_MISO", frm="M2 MISO (5)", to="U1 IO37 (MISO)", dom="3V3 logic", sleep="hi-Z", note="The HAT does not use MISO."),
 dict(cat="spi", net="TFT_CS", frm="U1 IO38", to="A1 pin 26 (BCM7, CE1)", dom="3V3 logic", sleep="hi-Z", note="TFT_CS. Driven HIGH at boot, no external pull-up in firmware."),
 dict(cat="spi", net="TFT_DC", frm="U1 IO33", to="A1 pin 21 (BCM9)", dom="3V3 logic", sleep="hi-Z", note="TFT_DC. TFT_RST -1: the HAT has no reset line."),
 dict(cat="spi", net="BL_PWM", frm="U1 IO10", to="A1 pin 33 (BCM13)", dom="3V3 logic", sleep="hi-Z", note="BRIGHTNESS_PIN, LEDC PWM. Set to 0 before sleep."),
 dict(cat="spi", net="SD_CS", frm="U1 IO1", to="M2 CS (2)", dom="3V3 logic", sleep="hi-Z", note="SDC_CS. Driven HIGH at boot (SD park). Any pull-up must go to 3V3_2, not an always-on rail."),
 # ---- I2S
 dict(cat="i2s", net="I2S_BCLK", frm="U1 IO17", to="A1 pin 12 (BCM18) + U2 IO26 (pin 10)", dom="3V3 logic", sleep="hi-Z",
      note="Shared with the Node: only one side drives, the other is high-Z. 100 R series already on the board."),
 dict(cat="i2s", net="I2S_LRC", frm="U1 IO18", to="A1 pin 35 (BCM19) + U2 IO25 (pin 9)", dom="3V3 logic", sleep="hi-Z", note="LRCK / WS."),
 dict(cat="i2s", net="I2S_DATA", frm="U1 IO14", to="A1 pin 40 (BCM21) + U2 IO22 (pin 36)", dom="3V3 logic", sleep="hi-Z",
      note="No MCLK (MAX98357A). Node: data in for BT send, data out while it is I2S master (BT receive)."),
 dict(cat="i2s", net="AMP_EN", frm="U1 IO3", to="A1 pin 22 (BCM25)", dom="3V3 logic", sleep="held LOW",
      note="Active high 3.3 V logic, NOT a power pin. Amp on after I2S runs, off before I2S stops and before sleep. IO3 is a JTAG-source strap (eFuse not set). 1 k pulldown OK."),
 # ---- buttons
 dict(cat="btn", net="BTN_A", frm="A1 pin 29 (BCM5)", to="U1 IO5", dom="3V3 logic", sleep="RTC pull-up, wakes",
      note="BTN_LEFT. Active low. Hold ~2 s on the player screen = deep sleep. ext1 any-low wake."),
 dict(cat="btn", net="BTN_B", frm="A1 pin 31 (BCM6)", to="U1 IO6", dom="3V3 logic", sleep="RTC pull-up, wakes", note="BTN_RIGHT."),
 dict(cat="btn", net="BTN_X", frm="A1 pin 36 (BCM16)", to="U1 IO12", dom="3V3 logic", sleep="RTC pull-up, wakes", note="BTN_CENTER."),
 dict(cat="btn", net="BTN_Y", frm="A1 pin 18 (BCM24)", to="U1 IO11", dom="3V3 logic", sleep="RTC pull-up, wakes", note="BTN_MODE. Older HATs use pin 38 (BCM20)."),
 # ---- I2C
 dict(cat="ctrl", net="I2C_SDA", frm="U1 IO8", to="M1 SDA (+ on-board MAX17048)", dom="3V3 logic", sleep="hi-Z", note="Wire, 400 kHz. No I2C pull-ups on any rail (Cain, 7 Dec); the IMU breakout has its own on VCC (3V3_2). Shared with the on-board MAX17048."),
 dict(cat="ctrl", net="I2C_SCL", frm="U1 IO9", to="M1 SCL (+ on-board MAX17048)", dom="3V3 logic", sleep="hi-Z", note="Same bus as the fuel gauge (0x36); IMU 0x68. Pull-ups are only those on the IMU board (to 3V3_2)."),
 # ---- Node link
 dict(cat="bt", net="BT_UART_TX", frm="U1 IO43 (UART1 TX)", to="U2 IO16 (RX, pin 27)", dom="3V3 logic", sleep="hi-Z (parked)",
      note="115200 8N1. Idles HIGH while LDO2 is on (7035b40); parked hi-Z just before LDO2 goes off. The S3 ROM prints a junk burst here at every reset."),
 dict(cat="bt", net="BT_UART_RX", frm="U2 IO17 (TX, pin 28)", to="U1 IO44 (UART1 RX)", dom="3V3 logic", sleep="n/a",
      note="Node replies: PONG, READY wake=<ext0|boot>, OK sleep, STATUS ..."),
 dict(cat="bt", net="NODE_IO0", frm="U1 IO7 (open-drain)", to="U2 IO0 (pin 25, RTC_GPIO11)", dom="3V3 logic", sleep="hi-Z",
      note="Wake: low for 5 ms then release (APRIL_NODE_WAKE_PULSE_MS), Node ext0 active low. Verified 7 Dec (READY wake=ext0). Never hold low across a Node reset: that is download mode. Node needs a ~10 k pull-up to 3V3_2 on IO0."),
 # Node EN (pin 2) has no net: it is not connected to the Feather or to any header.
 # ---- optional flashing header (not required: the Node is pulled out and flashed over its own USB)
 dict(cat="caution", net="NODE_TXD0", frm="U2 IO1 (TX0, pin 35)", to="J2 pin 2 (optional)", dom="3V3_2", sleep="-",
      note="OPTIONAL header, not required (Node USB is not accessible in the enclosure; the Node is removed and flashed over its own USB). ROM loader is UART0 only; the Feather link (UART2 pins 16/17) cannot flash. No EN pin on J2."),
 dict(cat="caution", net="NODE_RXD0", frm="U2 IO3 (RX0, pin 34)", to="J2 pin 3 (optional)", dom="3V3_2", sleep="-", note="OPTIONAL. No EN on J2."),
 dict(cat="caution", net="NODE_IO0", frm="U2 IO0 (pin 25)", to="J2 pin 4 (optional)", dom="3V3_2", sleep="-", note="OPTIONAL. Shares the net with U1 IO7. Programmer pulls it low through an open-drain stage only."),
 dict(cat="caution", net="GND", frm="U2 GND", to="J2 pin 1 (optional)", dom="GND", sleep="-", note="OPTIONAL. J2 carries no 3V3 (Node is already powered from 3V3_2) and no EN."),
 # ---- on-board fixed
 dict(cat="onboard", net="(on-board)", frm="U1 IO2", to="MAX17048 ALRT", dom="-", sleep="-", note="BATTERY_INT, input pull-up. Not a header pin, not an ADC."),
 dict(cat="onboard", net="(on-board)", frm="U1 IO34", to="VBUS sense", dom="-", sleep="-", note="CHARGE_SENSE_PIN, USB present."),
 dict(cat="onboard", net="(on-board)", frm="U1 IO39", to="LDO2 enable (NCP167BMX330TBG)", dom="-", sleep="held LOW", note="Pad-held low through deep sleep (gpio_hold)."),
 dict(cat="onboard", net="(on-board)", frm="U1 IO40", to="RGB NeoPixel data", dom="3V3_2", sleep="dark", note="The NeoPixel is powered from LDO2: dark in sleep."),
 dict(cat="onboard", net="(on-board)", frm="U1 IO41", to="BGS12WN6 RF switch", dom="-", sleep="-", note="HIGH = u.FL, LOW = chip antenna. APRIL_USE_EXTERNAL_ANTENNA 1."),
 dict(cat="onboard", net="(on-board)", frm="U1 IO13 / IO4", to="blue LED / ambient light sensor", dom="-", sleep="-", note="Unused by firmware (BH1750_ENABLE 0)."),
]

# ---- items for Cain to confirm ---------------------------------------------------------------
CONFIRMED = [
 "Node supply: 3V3_2 into the Node 3V3 pin (not 5 V). More efficient than boost then the Node's AMS1117, and fewer parts. Still check the NCP167 current rating against the total 3V3_2 load.",
 "HAT 3V3 pins 1 and 17 are both on 3V3_2.",
 "I2C: no pull-ups on any rail. The IMU breakout has its own on its VCC, which is 3V3_2.",
 "Node USB is not accessible in the enclosure; the Node is removed and flashed over its own USB. Do not plug USB in while the Node is installed.",
 "Node EN has no connection (no net). A PCB flash header is optional, not required, and does not include EN.",
]
CONFIRM = [
 "Boost part: docs now say Pololu S7V8F5 (#2123, 'reg09b'); the old docs said S13V10F5 (#4083). Confirm S7V8F5, and that VIN is the Feather BAT pad (not USB 5 V).",
 "Button pull-ups: firmware assumes none external (config.cpp: 'Buttons have no external pull-ups', BTN_INTERNALPULLUP, RTC pull-ups kept on in sleep). 3V3_2 is off in sleep and A still wakes it, which points at the internal pull-ups, but check the HAT schematic before copying any pull-up into the PCB.",
 "MAX17048: it is on the Feather and must stay powered in sleep (it is not on 3V3_2). Confirm.",
 "LDO2 load and heat: 3V3_2 now carries the Node (80-150 mA idle, 250-400 mA BT peaks), the HAT logic and backlight, SD (up to about 100 mA), IMU, NeoPixel and the 0.7 mA SHDN pulldown. These are estimates; check the NCP167 datasheet (700 mA, dropout and thermal at Vin 5 V from USB) before relying on it.",
 "'3V3_2 LED caveat': I read it as: any LED on 3V3_2 (Feather NeoPixel, Node power LED, breakout LEDs) is lit all the time the Feather is awake, including while the Node is deep-asleep, and is dark in sleep so it cannot show charge/sleep state. Tell me if you meant something else.",
 "Boost start-up: AMP_EN waits 50 ms after LDO2 rises. Check on a scope that V5 is up by then; if not, raise AMP_EN_AFTER_BOOST_MS.",
 "Feather header physical order (pin positions on the page 3 drawing) is carried from rev 3 (checked against the UM KiCad symbol on 30 Oct). Re-check against the FeatherS3[D] footprint before layout.",
 "SD module: still the Core Electronics CE09444 (VCC, CS, MOSI, CLK, MISO, GND)? Does its socket have its own CS pull-up?",
 "Firmware: /set?nodeflash=1 still reboots the Feather into a Node bridge that cannot work with this wiring (UART2 vs the ROM loader's UART0) and takes the radio offline for up to 5 min. Do you want it disabled or removed? (Docs now say it does not work; no firmware change made.)",
]
