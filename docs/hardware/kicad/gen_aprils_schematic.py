#!/usr/bin/env python3
"""Generate April's speaker schematic as a KiCad 8 (.kicad_sch) file for import into EasyEDA Pro.

Source of truth for connectivity: docs/hardware/aprils-speaker-netlist.csv (generated from
tools/docs/aprils_speaker_hw.py, rev 7).  The NETS table below is a hand transcription of that CSV;
docs/hardware/kicad/validate_aprils_schematic.py re-parses the CSV independently and compares it against the
netlist that kicad-cli exports from the generated schematic.

Usage: python3 gen_aprils_schematic.py OUTDIR
Writes OUTDIR/aprils_speaker.kicad_sch and OUTDIR/aprils_speaker.kicad_pro (deterministic UUIDs).
"""
import json, math, sys, uuid, os

NS = uuid.UUID("5a1d0c1e-0a4b-4c55-9f0e-a9a1c0de0001")
def U(*parts):
    return str(uuid.uuid5(NS, "/".join(str(p) for p in parts)))

ROOT_UUID = U("root")
PROJECT = "aprils_speaker"
LIB = "aprils_speaker"
G = 1.27

# ---------------------------------------------------------------------------------------------
# Symbol definitions.  pin = (number, name, electrical_type, key)  key = name used by the NETS table
# ---------------------------------------------------------------------------------------------
def P(num, name, et="bidirectional", key=None):
    return dict(num=str(num), name=name, et=et, key=key or name)

# FeatherS3[D] header, USB end at the top. Numbering is ours (left header 1-16, right header 17-28),
# order and names from the Unexpected Maker FeatherS3[D] pinout card (um-series-d/pinout_cards).
FEATHER_L = [
    P(1, "RST", "passive"), P(2, "3V3_LDO1", "power_out", "3V3_LDO1"), P(3, "IO0"), P(4, "GND", "power_in"),
    P(5, "IO17/A0", key="IO17"), P(6, "IO18/A1", key="IO18"), P(7, "IO14/A2", key="IO14"), P(8, "IO12/A3", key="IO12"),
    P(9, "IO6/A4", key="IO6"), P(10, "IO5/A5", key="IO5"), P(11, "IO36/SCK", key="IO36"), P(12, "IO35/MO", key="IO35"),
    P(13, "IO37/MI", key="IO37"), P(14, "IO44/RX", key="IO44"), P(15, "IO43/TX", key="IO43"),
    P(16, "3V3_LDO2", "power_out", "3V3_LDO2"),
]
FEATHER_R = [
    P(17, "BAT", "power_out"), P(18, "EN", "passive"), P(19, "5V", "passive"), P(20, "IO11/D13", key="IO11"),
    P(21, "IO10/D12", key="IO10"), P(22, "IO7/D11", key="IO7"), P(23, "IO3/D10", key="IO3"), P(24, "IO1/D9", key="IO1"),
    P(25, "IO38/D6", key="IO38"), P(26, "IO33/D5", key="IO33"), P(27, "IO9/SCL", key="IO9"), P(28, "IO8/SDA", key="IO8"),
]

# NodeMCU-32S (Ai-Thinker), 38 pins, antenna end at the top. Left header 1-19, right header 20-38.
def node_pin(num, name, et="bidirectional"):
    return P(num, name, et, str(num) if name == "GND" else name.split("/")[0])
NODE_L = [
    node_pin(1, "3V3", "power_in"), node_pin(2, "EN", "passive"), node_pin(3, "IO36"), node_pin(4, "IO39"),
    node_pin(5, "IO34"), node_pin(6, "IO35"), node_pin(7, "IO32"), node_pin(8, "IO33"), node_pin(9, "IO25"),
    node_pin(10, "IO26"), node_pin(11, "IO27"), node_pin(12, "IO14"), node_pin(13, "IO12"), node_pin(14, "GND", "power_in"),
    node_pin(15, "IO13"), node_pin(16, "IO9/SD2"), node_pin(17, "IO10/SD3"), node_pin(18, "IO11/CMD"), node_pin(19, "5V", "passive"),
]
NODE_R = [
    node_pin(20, "IO6/CLK"), node_pin(21, "IO7/SD0"), node_pin(22, "IO8/SD1"), node_pin(23, "IO15"), node_pin(24, "IO2"),
    node_pin(25, "IO0"), node_pin(26, "IO4"), node_pin(27, "IO16/RX2"), node_pin(28, "IO17/TX2"), node_pin(29, "IO5"),
    node_pin(30, "IO18"), node_pin(31, "IO19"), node_pin(32, "GND", "power_in"), node_pin(33, "IO21"),
    node_pin(34, "IO3/RX0"), node_pin(35, "IO1/TX0"), node_pin(36, "IO22"), node_pin(37, "IO23"), node_pin(38, "GND", "power_in"),
]

# Raspberry Pi 40-pin header as used by the Pirate Audio HAT (odd pins left, even pins right, like the connector).
PI = {1:"3V3",2:"5V",3:"GPIO2/SDA",4:"5V",5:"GPIO3/SCL",6:"GND",7:"GPIO4",8:"GPIO14/TXD",9:"GND",10:"GPIO15/RXD",
      11:"GPIO17",12:"GPIO18",13:"GPIO27",14:"GND",15:"GPIO22",16:"GPIO23",17:"3V3",18:"GPIO24",19:"GPIO10/MOSI",
      20:"GND",21:"GPIO9/MISO",22:"GPIO25",23:"GPIO11/SCLK",24:"GPIO8/CE0",25:"GND",26:"GPIO7/CE1",27:"ID_SD",
      28:"ID_SC",29:"GPIO5",30:"GND",31:"GPIO6",32:"GPIO12",33:"GPIO13",34:"GND",35:"GPIO19",36:"GPIO16",
      37:"GPIO26",38:"GPIO20",39:"GND",40:"GPIO21"}
# Pirate Audio function names (from the repo hardware doc); all other header pins are not used by this design.
HAT_FUNC = {12:"I2S_BCLK",35:"I2S_LRCK",40:"I2S_DIN",22:"AMP_EN",29:"BTN_A",31:"BTN_B",36:"BTN_X",18:"BTN_Y",
            19:"LCD_MOSI",23:"LCD_SCLK",26:"LCD_CS",21:"LCD_DC",33:"LCD_BL"}
def hat_pin(n):
    name = PI[n]
    if n in HAT_FUNC:
        name = name.split("/")[0] + "/" + HAT_FUNC[n]
    if name == "GND": et = "power_in"
    elif name in ("3V3", "5V"): et = "power_in"
    else: et = "passive"
    return P(n, name, et, str(n))
HAT_L = [hat_pin(n) for n in range(1, 41, 2)]
HAT_R = [hat_pin(n) for n in range(2, 41, 2)]

POLOLU_L = [P(2, "VIN", "power_in"), P(3, "GND", "power_in")]
POLOLU_R = [P(4, "VOUT", "power_out"), P(1, "SHDN", "input")]
IMU_L = [P(1, "VCC", "power_in"), P(2, "GND", "power_in"), P(3, "SCL", "passive"), P(4, "SDA", "passive"),
         P(5, "XDA", "passive"), P(6, "XCL", "passive"), P(7, "AD0", "passive"), P(8, "INT", "passive")]
SD_L = [P(1, "VCC", "power_in"), P(2, "CS", "passive"), P(3, "MOSI", "passive"), P(4, "CLK", "passive"),
        P(5, "MISO", "passive"), P(6, "GND", "power_in")]

SYMBOLS = {
    # name: (ref prefix, value, left, right, description, footprint hint, datasheet)
    "FeatherS3D": ("U", "FeatherS3[D]", FEATHER_L, FEATHER_R,
                   "Unexpected Maker FeatherS3[D] ESP32-S3 Feather (28 header pins; pin numbers are ours: left header 1-16, right header 17-28, USB end at top)",
                   "2x female 2.54 mm headers, 1x16 + 1x12 (Feather form factor)", "https://feathers3.io"),
    "NodeMCU32S": ("U", "NodeMCU-32S", NODE_L, NODE_R,
                   "Ai-Thinker NodeMCU-32S, 38 pins: left header 1-19, right header 20-38 (antenna end at top)",
                   "2x 1x19 2.54 mm headers, 25.4 mm row spacing (NodeMCU-32S DIP38)", "https://iotcrazy.com/download/NodeMCU-32S%20Core%20Development%20Board.pdf"),
    "PirateAudioHAT": ("A", "Pirate Audio 3W Amp HAT", HAT_L, HAT_R,
                       "Pimoroni Pirate Audio 3W Amp HAT, Raspberry Pi 40-pin header (odd pins left, even pins right)",
                       "2x20 2.54 mm female header (Raspberry Pi GPIO)", "https://pinout.xyz"),
    "S7V8F5": ("U", "Pololu S7V8F5", POLOLU_L, POLOLU_R,
               "Pololu 5V step-up/step-down regulator S7V8F5 (#2123). Pin order SHDN, VIN, GND, VOUT as in the repo docs; numbering is ours.",
               "1x4 2.54 mm header", "https://www.pololu.com/product/2123"),
    "MPU6050_GY521": ("M", "MPU6050 (GY-521)", IMU_L, [],
                      "MPU6050 breakout (GY-521 style): VCC GND SCL SDA XDA XCL AD0 INT. Own I2C pull-ups on VCC.",
                      "1x8 2.54 mm header", "https://invensense.tdk.com/products/motion-tracking/6-axis/mpu-6050/"),
    "microSD_CE09444": ("M", "microSD SPI (CE09444)", SD_L, [],
                        "Core Electronics CE09444 microSD SPI breakout: VCC CS MOSI CLK MISO GND (order per repo docs). 3.3 V only, no CS pull-up on module.",
                        "1x6 2.54 mm header", "https://core-electronics.com.au"),
}

def esc(s):
    return s.replace("\\", "\\\\").replace('"', '\\"')

def font(size=1.27, hide=False, justify=None):
    s = "(effects (font (size %s %s))" % (size, size)
    if justify: s += " (justify %s)" % justify
    if hide: s += " hide"
    return s + ")"

def fmt(v):
    v = round(v + 0.0, 4)
    if v == int(v): return str(int(v))
    return ("%.4f" % v).rstrip("0").rstrip(".")

def geometry(name):
    ref, value, L, R, *_ = SYMBOLS[name]
    rows = max(len(L), len(R))
    ml = max([len(p["name"]) for p in L] or [0]); mr = max([len(p["name"]) for p in R] or [0])
    if R:
        W = (ml + mr) * 1.05 + 6
    else:
        W = ml * 1.05 + 4
    W = math.ceil(W / 2.54) * 2.54
    H = (rows + 1) * 2.54
    return rows, W, H

def pin_y(i, rows):          # symbol coords (y up)
    return ((rows - 1) / 2.0 - i) * 2.54

def lib_symbol(name):
    pref, value, L, R, desc, fp, ds = SYMBOLS[name]
    rows, W, H = geometry(name)
    s = ['(symbol "%s:%s" (pin_names (offset 1.016)) (exclude_from_sim no) (in_bom yes) (on_board yes)' % (LIB, name)]
    s.append('  (property "Reference" "%s" (at 0 %s 0) %s)' % (pref, fmt(H / 2 + 2.54), font()))
    s.append('  (property "Value" "%s" (at 0 %s 0) %s)' % (esc(value), fmt(-H / 2 - 2.54), font()))
    s.append('  (property "Footprint" "" (at 0 0 0) %s)' % font(hide=True))
    s.append('  (property "Datasheet" "%s" (at 0 0 0) %s)' % (esc(ds), font(hide=True)))
    s.append('  (property "Description" "%s" (at 0 0 0) %s)' % (esc(desc), font(hide=True)))
    s.append('  (property "Footprint_hint" "%s" (at 0 0 0) %s)' % (esc(fp), font(hide=True)))
    s.append('  (symbol "%s_0_1" (rectangle (start %s %s) (end %s %s) (stroke (width 0.254) (type default)) (fill (type background))))' % (
        name, fmt(-W / 2), fmt(H / 2), fmt(W / 2), fmt(-H / 2)))
    s.append('  (symbol "%s_1_1"' % name)
    for i, p in enumerate(L):
        s.append('    (pin %s line (at %s %s 0) (length 2.54) (name "%s" %s) (number "%s" %s))' % (
            p["et"], fmt(-W / 2 - 2.54), fmt(pin_y(i, rows)), esc(p["name"]), font(), p["num"], font()))
    for i, p in enumerate(R):
        s.append('    (pin %s line (at %s %s 180) (length 2.54) (name "%s" %s) (number "%s" %s))' % (
            p["et"], fmt(W / 2 + 2.54), fmt(pin_y(i, rows)), esc(p["name"]), font(), p["num"], font()))
    s.append('  )')
    s.append(')')
    return "\n".join(s)

LIB_R = '''(symbol "Device:R" (pin_numbers hide) (pin_names (offset 0)) (exclude_from_sim no) (in_bom yes) (on_board yes)
  (property "Reference" "R" (at 2.032 0 90) (effects (font (size 1.27 1.27))))
  (property "Value" "R" (at -2.032 0 90) (effects (font (size 1.27 1.27))))
  (property "Footprint" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
  (property "Datasheet" "~" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
  (property "Description" "Resistor" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
  (symbol "R_0_1" (rectangle (start -1.016 -2.54) (end 1.016 2.54) (stroke (width 0.254) (type default)) (fill (type none))))
  (symbol "R_1_1"
    (pin passive line (at 0 3.81 270) (length 1.27) (name "~" (effects (font (size 1.27 1.27)))) (number "1" (effects (font (size 1.27 1.27)))))
    (pin passive line (at 0 -3.81 90) (length 1.27) (name "~" (effects (font (size 1.27 1.27)))) (number "2" (effects (font (size 1.27 1.27)))))
  )
)'''
LIB_GND = '''(symbol "power:GND" (power) (pin_numbers hide) (pin_names (offset 0) hide) (exclude_from_sim no) (in_bom no) (on_board no)
  (property "Reference" "#PWR" (at 0 -6.35 0) (effects (font (size 1.27 1.27)) hide))
  (property "Value" "GND" (at 0 -3.81 0) (effects (font (size 1.27 1.27))))
  (property "Footprint" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
  (property "Datasheet" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
  (property "Description" "Power symbol creates a global label with name GND" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
  (symbol "GND_0_1" (polyline (pts (xy 0 0) (xy 0 -1.27) (xy 1.27 -1.27) (xy 0 -2.54) (xy -1.27 -1.27) (xy 0 -1.27)) (stroke (width 0) (type default)) (fill (type none))))
  (symbol "GND_1_1" (pin power_in line (at 0 0 270) (length 0) hide (name "GND" (effects (font (size 1.27 1.27)))) (number "1" (effects (font (size 1.27 1.27))))))
)'''
LIB_FLAG = '''(symbol "power:PWR_FLAG" (power) (pin_numbers hide) (pin_names (offset 0) hide) (exclude_from_sim no) (in_bom no) (on_board no)
  (property "Reference" "#FLG" (at 0 1.905 0) (effects (font (size 1.27 1.27)) hide))
  (property "Value" "PWR_FLAG" (at 0 3.81 0) (effects (font (size 1.27 1.27))))
  (property "Footprint" "" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
  (property "Datasheet" "~" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
  (property "Description" "Special symbol for telling ERC where power comes from" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
  (symbol "PWR_FLAG_0_0" (pin power_out line (at 0 0 90) (length 0) (name "pwr" (effects (font (size 1.27 1.27)))) (number "1" (effects (font (size 1.27 1.27))))))
  (symbol "PWR_FLAG_0_1" (polyline (pts (xy 0 0) (xy 0 1.27) (xy -1.016 1.905) (xy 0 2.54) (xy 1.016 1.905) (xy 0 1.27)) (stroke (width 0) (type default)) (fill (type none))))
)'''

# ---------------------------------------------------------------------------------------------
# Nets (transcribed from docs/hardware/aprils-speaker-netlist.csv).  (ref, pin key) pairs.
# U1 = Feather, U2 = Node, U3 = Pololu, A1 = HAT (keys are header pin numbers), M1 = IMU, M2 = SD, R1/R2.
# ---------------------------------------------------------------------------------------------
NETS = {
    "VBAT":       [("U1", "BAT"), ("U3", "VIN")],
    "V5":         [("U3", "VOUT"), ("A1", "2"), ("A1", "4")],
    "3V3_2":      [("U1", "3V3_LDO2"), ("U3", "SHDN"), ("A1", "1"), ("A1", "17"), ("M1", "VCC"), ("M2", "VCC"), ("U2", "3V3"), ("R1", "1"), ("R2", "2")],
    "SPI_SCK":    [("U1", "IO36"), ("A1", "23"), ("M2", "CLK")],
    "SPI_MOSI":   [("U1", "IO35"), ("A1", "19"), ("M2", "MOSI")],
    "SPI_MISO":   [("M2", "MISO"), ("U1", "IO37")],
    "TFT_CS":     [("U1", "IO38"), ("A1", "26")],
    "TFT_DC":     [("U1", "IO33"), ("A1", "21")],
    "BL_PWM":     [("U1", "IO10"), ("A1", "33")],
    "SD_CS":      [("U1", "IO1"), ("M2", "CS"), ("R2", "1")],
    "I2S_BCLK":   [("U1", "IO17"), ("A1", "12"), ("U2", "IO26")],
    "I2S_LRC":    [("U1", "IO18"), ("A1", "35"), ("U2", "IO25")],
    "I2S_DATA":   [("U1", "IO14"), ("A1", "40"), ("U2", "IO22")],
    "AMP_EN":     [("U1", "IO3"), ("A1", "22")],
    "BTN_A":      [("A1", "29"), ("U1", "IO5")],
    "BTN_B":      [("A1", "31"), ("U1", "IO6")],
    "BTN_X":      [("A1", "36"), ("U1", "IO12")],
    "BTN_Y":      [("A1", "18"), ("U1", "IO11")],
    "I2C_SDA":    [("U1", "IO8"), ("M1", "SDA")],
    "I2C_SCL":    [("U1", "IO9"), ("M1", "SCL")],
    "BT_UART_TX": [("U1", "IO43"), ("U2", "IO16")],
    "BT_UART_RX": [("U2", "IO17"), ("U1", "IO44")],
    "NODE_IO0":   [("U1", "IO7"), ("U2", "IO0")],
}
GND_PINS = [("U1", "GND")] + [("A1", str(n)) for n in (6, 9, 14, 20, 25, 30, 34, 39)] + \
           [("U2", "14"), ("U2", "32"), ("U2", "38"), ("M1", "GND"), ("M2", "GND"), ("U3", "GND"), ("R1", "2")]
# Pins the docs explicitly say are not connected.
DOC_NC = [("U1", "3V3_LDO1"), ("U2", "EN")]

# ---------------------------------------------------------------------------------------------
# Placement (mm, schematic coords, y down), A3 sheet 420 x 297.
# ---------------------------------------------------------------------------------------------
PLACE = {"U1": ("FeatherS3D", 175.26, 88.9), "U2": ("NodeMCU32S", 175.26, 190.5), "A1": ("PirateAudioHAT", 335.28, 111.76),
         "U3": ("S7V8F5", 63.5, 50.8), "M1": ("MPU6050_GY521", 55.88, 114.3), "M2": ("microSD_CE09444", 55.88, 177.8)}
VALUES = {"U1": "FeatherS3[D]", "U2": "NodeMCU-32S", "A1": "Pirate Audio 3W Amp HAT", "U3": "Pololu S7V8F5",
          "M1": "MPU6050 (GY-521)", "M2": "microSD SPI (CE09444)"}

out = []
def add(s): out.append(s)

def pin_lookup(ref):
    name = PLACE[ref][0]
    _, _, L, R, *_ = SYMBOLS[name]
    rows, W, H = geometry(name)
    d = {}
    for side, lst in (("L", L), ("R", R)):
        for i, p in enumerate(lst):
            x = (-W / 2 - 2.54) if side == "L" else (W / 2 + 2.54)
            d[p["key"]] = dict(p, side=side, x=x, y=pin_y(i, rows))
    return d

def sch_xy(ref_pos, px, py):
    return (ref_pos[0] + px, ref_pos[1] - py)

def wire(a, b):
    add('(wire (pts (xy %s %s) (xy %s %s)) (stroke (width 0) (type default)) (uuid "%s"))' % (fmt(a[0]), fmt(a[1]), fmt(b[0]), fmt(b[1]), U("wire", a, b)))

def label(text, pos, angle, tag):
    just = "right bottom" if angle == 180 else ("left bottom" if angle == 0 else "left bottom")
    add('(label "%s" (at %s %s %s) (fields_autoplaced yes) %s (uuid "%s"))' % (esc(text), fmt(pos[0]), fmt(pos[1]), angle, font(justify=just), U("label", tag)))

pwr_counter = [0]
def gnd_symbol(pos, tag, angle=0, show=True):
    pwr_counter[0] += 1
    n = pwr_counter[0]
    add('(symbol (lib_id "power:GND") (at %s %s %s) (unit 1) (exclude_from_sim no) (in_bom no) (on_board no) (dnp no) (uuid "%s")\n'
        '  (property "Reference" "#PWR%02d" (at %s %s 0) %s)\n'
        '  (property "Value" "GND" (at %s %s 0) %s)\n'
        '  (property "Footprint" "" (at %s %s 0) %s)\n'
        '  (property "Datasheet" "" (at %s %s 0) %s)\n'
        '  (pin "1" (uuid "%s"))\n'
        '  (instances (project "%s" (path "/%s" (reference "#PWR%02d") (unit 1)))))' % (
            fmt(pos[0]), fmt(pos[1]), angle, U("gnd", tag), n, fmt(pos[0]), fmt(pos[1] + 6.35), font(hide=True),
            fmt(pos[0]), fmt(pos[1] + 3.81), font(hide=not show), fmt(pos[0]), fmt(pos[1]), font(hide=True),
            fmt(pos[0]), fmt(pos[1]), font(hide=True), U("gndpin", tag), PROJECT, ROOT_UUID, n))

def flag_symbol(pos, n):
    add('(symbol (lib_id "power:PWR_FLAG") (at %s %s 0) (unit 1) (exclude_from_sim no) (in_bom no) (on_board no) (dnp no) (uuid "%s")\n'
        '  (property "Reference" "#FLG%02d" (at %s %s 0) %s)\n'
        '  (property "Value" "PWR_FLAG" (at %s %s 0) %s)\n'
        '  (property "Footprint" "" (at %s %s 0) %s)\n'
        '  (property "Datasheet" "~" (at %s %s 0) %s)\n'
        '  (pin "1" (uuid "%s"))\n'
        '  (instances (project "%s" (path "/%s" (reference "#FLG%02d") (unit 1)))))' % (
            fmt(pos[0]), fmt(pos[1]), U("flag", n), n, fmt(pos[0]), fmt(pos[1] + 1.905), font(hide=True),
            fmt(pos[0]), fmt(pos[1] - 3.81), font(), fmt(pos[0]), fmt(pos[1]), font(hide=True),
            fmt(pos[0]), fmt(pos[1]), font(hide=True), U("flagpin", n), PROJECT, ROOT_UUID, n))

def nc(pos, tag):
    add('(no_connect (at %s %s) (uuid "%s"))' % (fmt(pos[0]), fmt(pos[1]), U("nc", tag)))

def text(s, pos, size=1.27, bold=False):
    add('(text "%s" (exclude_from_sim no) (at %s %s 0) (effects (font (size %s %s)%s) (justify left top)) (uuid "%s"))' % (
        esc(s).replace("\n", "\\n"), fmt(pos[0]), fmt(pos[1]), size, size, " bold" if bold else "", U("text", pos, s[:20])))

net_of = {}   # (ref,key) -> net
for n, pins in NETS.items():
    for rp in pins: net_of[rp] = n
gnd_set = set(GND_PINS)
nc_set = set(DOC_NC)

def place_module(ref):
    name, x, y = PLACE[ref]
    pref, value, L, R, desc, fp, ds = SYMBOLS[name]
    rows, W, H = geometry(name)
    pos = (x, y)
    lookup = pin_lookup(ref)
    props = [("Reference", ref, (x, y - H / 2 - 2.54), False), ("Value", VALUES[ref], (x, y + H / 2 + 2.54), False),
             ("Footprint", "", (x, y), True), ("Datasheet", ds, (x, y), True), ("Description", desc, (x, y), True),
             ("Footprint_hint", fp, (x, y), True)]
    lines = ['(symbol (lib_id "%s:%s") (at %s %s 0) (unit 1) (exclude_from_sim no) (in_bom yes) (on_board yes) (dnp no) (uuid "%s")' % (LIB, name, fmt(x), fmt(y), U("sym", ref))]
    for k, v, (px, py), hid in props:
        lines.append('  (property "%s" "%s" (at %s %s 0) %s)' % (k, esc(v), fmt(px), fmt(py), font(hide=hid)))
    for key, p in lookup.items():
        lines.append('  (pin "%s" (uuid "%s"))' % (p["num"], U("pin", ref, p["num"])))
    lines.append('  (instances (project "%s" (path "/%s" (reference "%s") (unit 1)))))' % (PROJECT, ROOT_UUID, ref))
    add("\n".join(lines))
    for key, p in lookup.items():
        end = sch_xy(pos, p["x"], p["y"])
        sign = -1 if p["side"] == "L" else 1
        rp = (ref, key)
        tag = "%s.%s" % (ref, p["num"])
        if rp in gnd_set:
            stub = (end[0] + sign * 2.54, end[1])
            wire(end, stub)
            gnd_symbol(stub, tag, 270 if p["side"] == "L" else 90, show=False)
            # GND symbol hangs below the stub end: add a vertical wire to a lowered point so the symbol pin sits on the wire end
        elif rp in net_of:
            stub = (end[0] + sign * 5.08, end[1])
            wire(end, stub)
            label(net_of[rp], stub, 180 if p["side"] == "L" else 0, tag)
        else:
            nc(end, tag)

place_cache = {}
for ref in PLACE: place_module(ref)

# ---- discrete parts: R1 (SHDN pulldown) next to U3, R2 (SD CS pull-up) next to M2 ----
def place_resistor(ref, value, x, y, desc, top_net, bot_net):
    lines = ['(symbol (lib_id "Device:R") (at %s %s 0) (unit 1) (exclude_from_sim no) (in_bom yes) (on_board yes) (dnp no) (uuid "%s")' % (fmt(x), fmt(y), U("sym", ref))]
    for k, v, (px, py), hid in [("Reference", ref, (x + 3.81, y - 1.27), False), ("Value", value, (x + 3.81, y + 1.27), False),
                                ("Footprint", "", (x, y), True), ("Datasheet", "~", (x, y), True), ("Description", desc, (x, y), True),
                                ("Footprint_hint", "0805 or through-hole 1/4 W resistor", (x, y), True)]:
        lines.append('  (property "%s" "%s" (at %s %s 0) %s)' % (k, esc(v), fmt(px), fmt(py), font(hide=hid)))
    lines.append('  (pin "1" (uuid "%s"))' % U("pin", ref, 1)); lines.append('  (pin "2" (uuid "%s"))' % U("pin", ref, 2))
    lines.append('  (instances (project "%s" (path "/%s" (reference "%s") (unit 1)))))' % (PROJECT, ROOT_UUID, ref))
    add("\n".join(lines))
    # pin 1 at top (y-3.81), pin 2 at bottom (y+3.81)
    top = (x, y - 3.81); bot = (x, y + 3.81)
    t2 = (x, y - 3.81 - 5.08)
    wire(top, t2); label(top_net, t2, 90, ref + ".1")
    if bot_net == "GND":
        b2 = (x, y + 3.81 + 5.08); wire(bot, b2); gnd_symbol(b2, ref + ".2")
        # PWR_FLAG so ERC knows GND is driven: second wire off the GND node to the right
        f = (x + 10.16, b2[1]); wire(b2, f); flag_symbol(f, 1)
        add('(junction (at %s %s) (diameter 0) (color 0 0 0 0) (uuid "%s"))' % (fmt(b2[0]), fmt(b2[1]), U("junction", ref)))
    else:
        b2 = (x, y + 3.81 + 5.08); wire(bot, b2); label(bot_net, b2, 270, ref + ".2")

place_resistor("R1", "4.7k", 101.6, 58.42, "U3 SHDN pulldown: keeps SHDN < 0.4 V when 3V3_2 is off. SHDN is tied directly to 3V3_2 (CSV rows 4/5), so this resistor is also a 3V3_2-to-GND load (0.7 mA awake).", "3V3_2", "GND")
place_resistor("R2", "10k", 101.6, 177.8, "SD CS pull-up to 3V3_2 (PCB recommendation, not in the current build; CE09444 has a CS pin but no pull-up).", "SD_CS", "3V3_2")

# ---- notes ----
text("April's Speaker - schematic for EasyEDA Pro import (generated from docs/hardware/aprils-speaker-netlist.csv, hardware doc rev 7, 7 Dec 2026)\n"
     "Connectivity is by net labels named exactly as in the netlist CSV. Pins with no label carry a no-connect flag (unused).\n"
     "Footprints are NOT assigned: pick them in EasyEDA (see the Footprint_hint property on each part).", (20.32, 12.7), 1.5)
text("RAILS\n"
     "3V3_2 = Feather LDO2 (IO39 enable, on while awake, off + held in deep sleep). It feeds: HAT 3V3 pins 1+17, IMU VCC, SD VCC, Node 3V3 pin, Pololu SHDN.\n"
     "V5 = Pololu S7V8F5 VOUT, feeds ONLY the HAT 5V pins 2+4 (2x MAX98357A amp). VIN comes from the Feather BAT pad (VBAT).\n"
     "3V3_1 (LDO1) feeds nothing external. Common GND.\n"
     "SHDN_PD in the CSV is the same electrical node as 3V3_2 (SHDN is tied directly to 3V3_2; R1 4.7k goes from it to GND).",
     (20.32, 240.0), 1.27)
text("NOTES\n"
     "IMU: breakout has its own I2C pull-ups on VCC (3V3_2); NO other I2C pull-ups. Bus is shared with the Feather's on-board MAX17048 (0x36).\n"
     "SD: CE09444 has its own CS pin (IO1) and no CS pull-up -> R2 10k to 3V3_2 (PCB recommendation). Add 100R series on SD/TFT lines if wanted.\n"
     "Node: EN has NO connection. No UART0/flash header (remove the Node to flash). Node IO0 needs ~10k pull-up to 3V3_2 (NodeMCU board has one).\n"
     "Keep the IO7-IO0 net lightly loaded: Feather IO7 is an open-drain, active-low 5 ms wake pulse.\n"
     "Feather IO2/34/39/40/41/13/4 are on-board only (MAX17048 ALRT, VBUS sense, LDO2 EN, NeoPixel, RF switch, LED, ALS) and not on the header.\n"
     "Old HATs use pin 38 (BCM20) for button Y; the current build uses pin 18 (BCM24).",
     (20.32, 262.0), 1.27)

# ---------------------------------------------------------------------------------------------
header = ('(kicad_sch (version 20231120) (generator "eeschema") (generator_version "8.0")\n'
          '  (uuid "%s")\n  (paper "A3")\n'
          '  (title_block (title "April\'s Speaker") (date "2026-12-09") (rev "7")\n'
          '    (company "Cain Davidson")\n'
          '    (comment 1 "FeatherS3[D] + Pirate Audio HAT + NodeMCU-32S + Pololu S7V8F5")\n'
          '    (comment 2 "Generated from docs/hardware/aprils-speaker-netlist.csv - footprints not assigned"))\n' % ROOT_UUID)
libs = [lib_symbol(n) for n in SYMBOLS] + [LIB_R, LIB_GND, LIB_FLAG]
body = header + "  (lib_symbols\n" + "\n".join("    " + l.replace("\n", "\n    ") for l in libs) + "\n  )\n"
body += "\n".join(out) + '\n  (sheet_instances (path "/" (page "1")))\n)\n'

def to_kicad6(txt):
    """Down-convert the KiCad 8 text to KiCad 6 syntax (version 20211123): same content, older file layout."""
    import re
    txt = txt.replace('(kicad_sch (version 20231120) (generator "eeschema") (generator_version "8.0")', '(kicad_sch (version 20211123) (generator eeschema)')
    for a in (" (exclude_from_sim no)", " (dnp no)", " (fields_autoplaced yes)"):
        txt = txt.replace(a, "")
    # per-symbol (instances ...) blocks -> one (symbol_instances ...) table at the end
    insts = []
    def grab(m):
        block = m.group(0)
        uid = re.search(r'\(uuid "([^"]+)"\)', block.split("\n", 1)[0]).group(1)
        ref = re.search(r'\(reference "([^"]+)"\)', block).group(1)
        val = re.search(r'\(property "Value" "([^"]*)"', block).group(1)
        insts.append((uid, ref, val))
        return re.sub(r'\n  \(instances .*\)\)\)\)\)$', ')', block, flags=re.S)
    txt = re.sub(r'^\(symbol \(lib_id [^\n]*\n(?:  [^\n]*\n)*?  \(instances [^\n]*\n?|^\(symbol \(lib_id [^\n]*\n(?:  [^\n]*\n)*?  \(instances [^\n]*$', grab, txt, flags=re.M)
    table = "  (symbol_instances\n" + "".join('    (path "/%s" (reference "%s") (unit 1) (value "%s") (footprint ""))\n' % (u, r, v) for u, r, v in insts) + "  )\n"
    txt = txt.rstrip()
    assert txt.endswith(")")
    return txt[:-1] + table + ")\n"

outdir = sys.argv[1] if len(sys.argv) > 1 else "."
if "--kicad6" in sys.argv:
    body = to_kicad6(body)
    outdir = sys.argv[1]
os.makedirs(outdir, exist_ok=True)
with open(os.path.join(outdir, PROJECT + ".kicad_sch"), "w") as f: f.write(body)
pro = {"meta": {"filename": PROJECT + ".kicad_pro", "version": 1},
       "sheets": [[ROOT_UUID, "Root"]], "text_variables": {}, "libraries": {"pinned_symbol_libs": [], "pinned_footprint_libs": []}}
with open(os.path.join(outdir, PROJECT + ".kicad_pro"), "w") as f: json.dump(pro, f, indent=2)
print("wrote", outdir)
