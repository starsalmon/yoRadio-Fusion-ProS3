#!/usr/bin/env python3
"""Regenerate April's Speaker wiring PDF, net list CSV and the net list table in the hardware doc.

    python3 tools/docs/make_aprils_wiring_pdf.py            # writes docs/aprils-speaker-wiring.pdf,
                                                            # docs/hardware/aprils-speaker-netlist.csv,
                                                            # refreshes the table in docs/APRILS_SPEAKER_HARDWARE.md
Needs reportlab (pip install reportlab). Data: tools/docs/aprils_speaker_hw.py (single source).
"""
import csv, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from aprils_speaker_hw import *   # noqa
from reportlab.lib.pagesizes import A4, landscape
from reportlab.pdfgen import canvas
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.platypus import Paragraph, Table, TableStyle

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT_PDF = os.path.join(ROOT, "docs", "aprils-speaker-wiring.pdf")
OUT_CSV = os.path.join(ROOT, "docs", "hardware", "aprils-speaker-netlist.csv")
OUT_MD = os.path.join(ROOT, "docs", "APRILS_SPEAKER_HARDWARE.md")
W, H = landscape(A4)

COL = dict(spi="#d81b60", i2s="#1e88e5", btn="#43a047", bt="#8e24aa", power="#e53935", gnd="#000000",
           ctrl="#fb8c00", onboard="#6d4c41", caution="#9e9e9e")
LEG = [("spi", "SPI (TFT/SD)"), ("i2s", "I2S / amp"), ("btn", "Buttons"), ("bt", "Node link"), ("power", "Power"),
       ("gnd", "Ground"), ("ctrl", "I2C"), ("onboard", "On-board fixed"), ("caution", "Proposal / verify")]
FOOT = "Sources: " + FW_REF + " + " + NODE_REF + "."


def C(k):
    return colors.HexColor(COL[k])


def header(c, title, page):
    c.setFillColor(colors.HexColor("#263238")); c.rect(0, H - 34, W, 34, fill=1, stroke=0)
    c.setFillColor(colors.white); c.setFont("Helvetica-Bold", 15); c.drawString(24, H - 23, title)
    c.setFont("Helvetica", 7.5); c.drawRightString(W - 24, H - 22, "%s (%s) | page %d" % (DATE, REV, page))
    x = 24
    c.setFont("Helvetica", 7)
    for k, lab in LEG:
        c.setFillColor(C(k)); c.rect(x, H - 52, 9, 7, fill=1, stroke=0)
        c.setFillColor(colors.HexColor("#333333")); c.drawString(x + 12, H - 51, lab)
        x += 24 + c.stringWidth(lab, "Helvetica", 7)


def footer(c, extra=None):
    c.setFillColor(colors.HexColor("#555555")); c.setFont("Helvetica", 6)
    y = 24
    if extra:
        for i, ln in enumerate(extra):
            c.drawString(24, y + 8 * (len(extra) - i), ln)
    c.drawString(24, 16, FOOT[:230]); c.drawString(24, 9, FOOT[230:460])


def box(c, x, y, w, h, title, lines, fill="#ffffff", edge="#333333", tsize=9.5):
    c.setFillColor(colors.HexColor(fill)); c.setStrokeColor(colors.HexColor(edge)); c.setLineWidth(1.2)
    c.roundRect(x, y, w, h, 6, fill=1, stroke=1)
    c.setFillColor(colors.black); c.setFont("Helvetica-Bold", tsize); c.drawCentredString(x + w / 2, y + h - 14, title)
    c.setFont("Helvetica", 6.8)
    yy = y + h - 25
    for ln in lines:
        c.drawCentredString(x + w / 2, yy, ln); yy -= 8.5


def line(c, pts, kind, label=None, lx=None, ly=None, width=1.8, dash=None):
    c.setStrokeColor(C(kind)); c.setLineWidth(width)
    if dash: c.setDash(dash)
    p = c.beginPath(); p.moveTo(*pts[0])
    for q in pts[1:]: p.lineTo(*q)
    c.drawPath(p, stroke=1, fill=0); c.setDash()
    if label:
        c.setFillColor(C(kind)); c.setFont("Helvetica-Bold", 6.5)
        c.drawString(lx if lx is not None else pts[0][0] + 3, ly if ly is not None else pts[0][1] + 3, label)


# ============================ page 1: block diagram ==========================================
def page_block(c, n):
    header(c, "April's Speaker - block diagram", n)
    # Feather centre
    box(c, 300, 255, 200, 190, "U1  FeatherS3[D] (ESP32-S3)",
        ["yoRadio env aprils-speaker", "USB-C, LiPo JST (BT1), MAX17048", "LDO1 = 3V3_1 : nothing external",
         "LDO2 = 3V3_2 : EN = IO39 (on awake, off+held low asleep)", "", "SPI 36/35/37  TFT_CS 38  DC 33  BL 10  SD_CS 1",
         "I2S 17/18/14  AMP_EN 3", "Btn A5 B6 X12 Y11   I2C SDA8 SCL9", "UART TX43 RX44   Node IO0 = IO7"],
        fill="#e3f2fd")
    # LiPo + boost
    box(c, 40, 380, 150, 60, "BT1  LiPo 1S", ["3.0 - 4.2 V", "charger on the Feather"], fill="#fff3e0")
    box(c, 40, 270, 190, 85, "U3  Pololu S7V8F5 (#2123)", ["5 V buck-boost, Vin 2.7-11.8 V, ~1 A", "VIN <- Feather BAT",
        "SHDN <- 3V3_2 (direct) + R1 4.7 k to GND", "off < 0.4 V, on > 1.2 V", "boost shutdown works (Cain, 7 Dec)"], fill="#ffebee")
    # HAT
    box(c, 590, 330, 210, 120, "A1  Pirate Audio 3W Amp HAT",
        ["ST7789 240x240, 2x MAX98357A, buttons A/B/X/Y", "pins 1 + 17 3V3 <- 3V3_2 (confirmed)", "pins 2 + 4  5 V <- U3 VOUT",
         "pin 22 AMP_EN <- IO3 (3.3 V logic)", "SPI + DC/CS/BL, I2S, buttons"], fill="#fce4ec")
    box(c, 590, 235, 100, 70, "M1  MPU6050", ["VCC <- 3V3_2", "SDA IO8 / SCL IO9", "own I2C PUs on VCC"], fill="#fffde7")
    box(c, 700, 235, 100, 70, "M2  microSD", ["VCC <- 3V3_2", "CS IO1", "SPI shared with TFT"], fill="#fffde7")
    box(c, 300, 70, 200, 120, "U2  Node NodeMCU-32S",
        ["classic-BT A2DP companion", "3V3 <- 3V3_2 (confirmed; not 5 V)", "IO16 RX <- IO43   IO17 TX -> IO44", "IO0 <- Feather IO7 (5 ms wake pulse); EN unused",
         "I2S 26 / 25 / 22 shared with the Feather", "flash: remove Node, use its own USB", "wakes: ext0 on GPIO0 (low)"], fill="#f3e5f5")
    # lines
    line(c, [(115, 380), (115, 355)], "power", "VBAT", 120, 362)
    line(c, [(190, 410), (245, 410), (245, 440), (300, 440)], "power", "BAT", 215, 415)
    line(c, [(230, 330), (300, 330)], "power", "VBAT", 235, 333)
    line(c, [(300, 295), (230, 295)], "power", "3V3_2 -> SHDN", 232, 284)
    line(c, [(500, 410), (590, 410)], "power", "3V3_2 -> HAT 1/17", 505, 413)
    line(c, [(230, 310), (260, 310), (260, 485), (700, 485), (700, 450)], "power", "5 V -> HAT 2/4", 330, 489, width=2.4)
    line(c, [(500, 380), (590, 380)], "spi", "SPI / CS / DC / BL", 510, 383)
    line(c, [(500, 360), (590, 360)], "i2s", "I2S + AMP_EN", 515, 363)
    line(c, [(500, 340), (570, 340), (570, 345), (590, 345)], "btn", "Buttons", 525, 343)
    line(c, [(500, 300), (545, 300), (545, 270), (590, 270)], "ctrl", "I2C + 3V3_2", 505, 303)
    line(c, [(500, 285), (530, 285), (530, 255), (700, 255), (700, 258)], "spi", "SD CS/SPI + 3V3_2", 532, 247)
    line(c, [(400, 255), (400, 190)], "bt", "UART 43/44, IO7 -> IO0, 3V3_2", 405, 215)
    line(c, [(360, 255), (360, 190)], "i2s", "I2S 17/18/14", 306, 230)
    c.setFillColor(colors.HexColor("#333333")); c.setFont("Helvetica", 7.2)
    t = ["3V3_2 (Feather LDO2) powers the HAT 3V3, IMU, SD, Node and the boost SHDN. It is on while awake and off, with IO39 held low, in deep sleep, so none of them draw in sleep.",
         "3V3_1 (LDO1) feeds only the Feather. All signal lines are 3.3 V. One common ground. Series 100 R on I2S and UART are already on the board.",
         "Sleep: hold A ~2 s on the player screen. Any of A/B/X/Y (IO5/6/12/11) wakes it (ext1, internal RTC pull-ups). Wake = full reboot."]
    for i, s in enumerate(t): c.drawString(24, 58 - 9 * i, s)
    footer(c)


# ============================ page 2: power tree =============================================
def page_power(c, n):
    header(c, "April's Speaker - power tree and sleep behaviour", n)
    def node(x, y, w, h, t, sub, f="#ffffff", e="#333333"):
        box(c, x, y, w, h, t, sub, fill=f, edge=e, tsize=8.5)
    node(30, 400, 110, 50, "USB-C 5 V", ["Feather VBUS", "VBUS sense IO34"], "#fff3e0")
    node(30, 320, 110, 50, "LiPo 1S", ["3.0 - 4.2 V", "JST on Feather"], "#fff3e0")
    node(190, 340, 150, 90, "U1 FeatherS3[D]", ["charger + power path", "BAT bus -> LDO1, LDO2, BAT pad (VIN confirmed)"], "#e3f2fd")
    node(400, 440, 190, 60, "3V3_1 (LDO1)", ["ESP32-S3, flash, PSRAM", "NO external loads (Cain, 7 Dec)"], "#e8f5e9")
    node(400, 255, 190, 150, "3V3_2 (LDO2, NCP167BMX330TBG)", ["EN = IO39, 700 mA rated", "ON while awake; OFF + IO39 held low in sleep", "", "Loads:", "A1 HAT 3V3 (pins 1 + 17)", "M1 IMU, M2 SD card",
         "U2 Node 3V3 (80-400 mA)", "U3 SHDN + R1 4.7 k to GND (0.7 mA)", "on-board NeoPixel"], "#e8f5e9")
    node(190, 210, 150, 80, "U3 Pololu S7V8F5", ["VIN <- BAT (confirmed)", "SHDN <- 3V3_2", "5 V out ~1 A"], "#ffebee")
    node(640, 208, 160, 70, "V5 (5 V rail)", ["A1 HAT pins 2 + 4", "2x MAX98357A DAC/amp", "OFF in sleep"], "#ffebee")
    line(c, [(140, 425), (190, 410)], "power", "5 V", 150, 420)
    line(c, [(140, 345), (190, 360)], "power", "VBAT", 150, 340)
    line(c, [(340, 400), (400, 465)], "power", "LDO1", 345, 440)
    line(c, [(340, 370), (400, 340)], "power", "LDO2", 350, 362)
    line(c, [(265, 340), (265, 290)], "power", "BAT -> VIN", 270, 310)
    line(c, [(400, 285), (340, 255)], "power", "3V3_2 -> SHDN", 345, 275)
    line(c, [(340, 236), (640, 236)], "power", "VOUT 5 V", 470, 240, width=2.6)
    rows = [["Rail", "Source", "Awake", "Deep sleep", "Loads"],
            ["VBAT", "LiPo / USB path", "on", "on", "Feather, Pololu VIN (SHDN leakage ~10 uA per volt of VIN, ~40 uA at 4.2 V)"],
            ["3V3_1", "Feather LDO1", "on", "on", "Feather only. Nothing external."],
            ["3V3_2", "Feather LDO2 (IO39)", "on", "OFF, IO39 held LOW (gpio_hold)", "HAT 3V3, IMU, SD, Node, Pololu SHDN + R1, NeoPixel"],
            ["V5", "Pololu S7V8F5, SHDN = 3V3_2", "on", "OFF", "HAT 2x MAX98357A DAC/amp (pins 2 + 4)"],
            ["AMP_EN (IO3)", "Feather GPIO", "high while playing", "held LOW", "HAT pin 22"]]
    st = ParagraphStyle("t", fontName="Helvetica", fontSize=7, leading=8.4)
    sb = ParagraphStyle("b", parent=st, fontName="Helvetica-Bold")
    data = [[Paragraph(x, sb if i == 0 else st) for x in r] for i, r in enumerate(rows)]
    t = Table(data, colWidths=[70, 140, 70, 150, 330])
    t.setStyle(TableStyle([("GRID", (0, 0), (-1, -1), 0.4, colors.HexColor("#bbbbbb")), ("BACKGROUND", (0, 0), (-1, 0), colors.HexColor("#eceff1")), ("VALIGN", (0, 0), (-1, -1), "TOP")]))
    tw, th = t.wrapOn(c, W, H); t.drawOn(c, 24, 190 - th + 10)
    y = 190 - th - 14
    c.setFillColor(colors.HexColor("#333333")); c.setFont("Helvetica", 7.2)
    notes = ["Wake order: IO39 high -> 3V3_2 up -> SHDN high -> V5 up -> (AMP_EN_AFTER_BOOST_MS = 50 ms) -> AMP_EN after I2S is running. Sleep order: amp off, display sleep, UART/IO7 hi-Z, IO39 low + held.",
             "SHDN off level: 100 k (internal, to VIN) vs R1 4.7 k to GND gives Vin x 4.7/104.7 = 0.19 V at 4.2 V (limit 0.4 V, holds up to Vin ~ 8.9 V). Awake: 3V3_2 = 3.3 V > 1.2 V = on.",
             "Pololu S7V8F5 steps UP from a 1S LiPo, so its output current is below 1 A at low battery (see the Pololu graph). No reverse-polarity protection. Add bulk capacitance near the HAT 5 V pins in the PCB."]
    for s in notes:
        c.drawString(24, y, s); y -= 9
    footer(c)


# ============================ page 3: Feather ================================================
FEATHER_L = [("RST", "unused", "caution"), ("3V3", "3V3_1 (LDO1): no external connection", "power"), ("IO0", "BOOT strap, unused", "caution"),
             ("GND", "GND -> HAT, SD, IMU, Node, Pololu, R1", "gnd"), ("IO17", "I2S_BCLK -> HAT pin 12 + Node IO26", "i2s"),
             ("IO18", "I2S_LRC -> HAT pin 35 + Node IO25", "i2s"), ("IO14", "I2S_DOUT -> HAT pin 40 + Node IO22", "i2s"),
             ("IO12", "BTN_X <- HAT pin 36 (BCM16)", "btn"), ("IO6", "BTN_B <- HAT pin 31 (BCM6)", "btn"), ("IO5", "BTN_A <- HAT pin 29 (BCM5)", "btn"),
             ("IO36 SCK", "SPI_SCK -> HAT pin 23 + SD CLK", "spi"), ("IO35 MO", "SPI_MOSI -> HAT pin 19 + SD MOSI", "spi"),
             ("IO37 MI", "SPI_MISO <- SD MISO", "spi"), ("IO44 RX", "BT_UART_RX <- Node IO17", "bt"), ("IO43 TX", "BT_UART_TX -> Node IO16", "bt"),
             ("LDO2 3V3", "3V3_2 -> HAT 1/17, IMU, SD, Node 3V3, Pololu SHDN + R1", "power")]
FEATHER_R = [("BAT", "VBAT -> Pololu VIN (LiPo)", "power"), ("EN", "unused", "caution"), ("5V", "USB VBUS: not used for the amp", "caution"),
             ("IO11", "BTN_Y <- HAT pin 18 (BCM24)", "btn"), ("IO10", "BL_PWM -> HAT pin 33 (BCM13)", "spi"), ("IO7", "NODE_IO0 -> Node IO0 (5 ms wake pulse)", "bt"),
             ("IO3", "AMP_EN -> HAT pin 22 (BCM25)", "i2s"), ("IO1", "SD_CS -> SD CS", "spi"), ("IO38", "TFT_CS -> HAT pin 26 (BCM7)", "spi"),
             ("IO33", "TFT_DC -> HAT pin 21 (BCM9)", "spi"), ("IO9 SCL", "I2C_SCL -> IMU SCL (+ MAX17048)", "ctrl"), ("IO8 SDA", "I2C_SDA <-> IMU SDA (+ MAX17048)", "ctrl")]


def page_feather(c, n):
    header(c, "U1  FeatherS3[D] header (top view, USB-C at top)", n)
    bx, bw, top, step = W / 2 - 55, 110, H - 88, 24.5
    c.setFillColor(colors.HexColor("#212121")); c.roundRect(bx, 56, bw, top - 56 + 14, 8, fill=1, stroke=0)
    c.setFillColor(colors.HexColor("#9e9e9e")); c.rect(bx + 35, top + 6, 40, 12, fill=1, stroke=0)
    c.setFillColor(colors.white); c.setFont("Helvetica-Bold", 9); c.drawCentredString(bx + bw / 2, top - 20, "FeatherS3[D]")
    c.setFont("Helvetica", 6); c.drawCentredString(bx + bw / 2, 62, "ESP32-S3  16 MB / 8 MB PSRAM")
    c.drawCentredString(bx + bw / 2, 90, "on-board: IO2 ALRT,")
    c.drawCentredString(bx + bw / 2, 82, "IO34 VBUS, IO39 LDO2 EN,"); c.drawCentredString(bx + bw / 2, 74, "IO40 RGB, IO41 RF switch")
    def col(items, left):
        for i, (pin, lab, k) in enumerate(items):
            y = top - 36 - i * step
            px = bx + 8 if left else bx + bw - 8
            c.setFillColor(C(k)); c.circle(px, y, 5.5, fill=1, stroke=0)
            c.setFillColor(colors.black); c.setFont("Helvetica-Bold", 7.4)
            if left:
                c.drawRightString(bx - 8, y - 2.5, pin)
            else:
                c.drawString(bx + bw + 8, y - 2.5, pin)
            bw2 = c.stringWidth(lab, "Helvetica", 6.6) + 10
            c.setFillColor(C(k))
            if left:
                c.roundRect(bx - 66 - bw2 - 6 - 20 + 10, y - 6, bw2 + 8, 12, 2, fill=1, stroke=0); c.setFillColor(colors.white); c.setFont("Helvetica", 6.6)
                c.drawString(bx - 66 - bw2 - 6 - 20 + 14, y - 2.5, lab)
            else:
                xx = bx + bw + 66
                c.roundRect(xx, y - 6, bw2 + 8, 12, 2, fill=1, stroke=0); c.setFillColor(colors.white); c.setFont("Helvetica", 6.6); c.drawString(xx + 4, y - 2.5, lab)
    col(FEATHER_L, True); col(FEATHER_R, False)
    footer(c, ["Header GPIOs: 0 1 3 5 6 7 8 9 10 11 12 14 17 18 33 35 36 37 38 43 44. LDO2 3V3 pad is labelled 13 on the board (not GPIO13). Pin order carried from rev 3 (UM KiCad symbol): re-check vs the footprint.",
               "The vertical STEMMA QT (IO15/IO16 + LDO2 3V3) is no longer used: the Node link moved to IO43/IO44. Firmware pins: boards/aprils_speaker.h."])


# ============================ page 4: HAT 40-pin =============================================
HAT = {1: ("3V3", "3V3_2 (also pin 17)", "power"), 2: ("5V", "V5 <- Pololu VOUT", "power"), 3: ("BCM2", "", None), 4: ("5V", "V5 <- Pololu VOUT", "power"),
       5: ("BCM3", "", None), 6: ("GND", "GND", "gnd"), 7: ("BCM4", "", None), 8: ("BCM14", "", None), 9: ("GND", "GND", "gnd"), 10: ("BCM15", "", None),
       11: ("BCM17", "", None), 12: ("BCM18", "I2S_BCLK <- IO17", "i2s"), 13: ("BCM27", "", None), 14: ("GND", "GND", "gnd"), 15: ("BCM22", "", None), 16: ("BCM23", "", None),
       17: ("3V3", "3V3_2 (LCD logic)", "power"), 18: ("BCM24", "BTN_Y -> IO11", "btn"), 19: ("BCM10", "SPI_MOSI <- IO35", "spi"), 20: ("GND", "GND", "gnd"),
       21: ("BCM9", "TFT_DC <- IO33", "spi"), 22: ("BCM25", "AMP_EN <- IO3 (3.3 V logic)", "i2s"), 23: ("BCM11", "SPI_SCK <- IO36", "spi"), 24: ("BCM8", "", None),
       25: ("GND", "GND", "gnd"), 26: ("BCM7", "TFT_CS <- IO38", "spi"), 27: ("BCM0", "", None), 28: ("BCM1", "", None), 29: ("BCM5", "BTN_A -> IO5", "btn"),
       30: ("GND", "GND", "gnd"), 31: ("BCM6", "BTN_B -> IO6", "btn"), 32: ("BCM12", "", None), 33: ("BCM13", "BL_PWM <- IO10", "spi"), 34: ("GND", "GND", "gnd"),
       35: ("BCM19", "I2S_LRC <- IO18", "i2s"), 36: ("BCM16", "BTN_X -> IO12", "btn"), 37: ("BCM26", "", None), 38: ("BCM20", "(older HATs: Btn Y)", "caution"),
       39: ("GND", "GND", "gnd"), 40: ("BCM21", "I2S_DATA <- IO14", "i2s")}


def page_hat(c, n):
    header(c, "A1  Pirate Audio 3W Amp HAT - 40-pin header (Pi numbering, pin 1 top-left)", n)
    cx, top, step = W / 2, H - 82, 19.2
    c.setFillColor(colors.HexColor("#212121")); c.rect(cx - 22, top - 20 * step - 4, 44, 20 * step + 12, fill=1, stroke=0)
    for p in range(1, 41):
        row, right = (p - 1) // 2, (p % 2 == 0)
        y = top - row * step
        nm, lab, k = HAT[p]
        px = cx + (12 if right else -12)
        kk = k or "caution"
        c.setFillColor(C(k) if k else colors.white); c.setStrokeColor(colors.black); c.circle(px, y, 6.2, fill=1, stroke=1 if not k else 0)
        c.setFillColor(colors.white if k else colors.black); c.setFont("Helvetica-Bold", 5.6); c.drawCentredString(px, y - 2, str(p))
        c.setFillColor(colors.black); c.setFont("Helvetica-Bold", 7.2)
        if right: c.drawString(cx + 24, y - 2.5, nm)
        else: c.drawRightString(cx - 24, y - 2.5, nm)
        if lab:
            tw = c.stringWidth(lab, "Helvetica", 6.8) + 8
            c.setFillColor(C(kk))
            if right:
                c.roundRect(cx + 66, y - 6.5, tw, 13, 2, fill=1, stroke=0); c.setFillColor(colors.white); c.setFont("Helvetica", 6.8); c.drawString(cx + 70, y - 2.5, lab)
            else:
                c.roundRect(cx - 66 - tw, y - 6.5, tw, 13, 2, fill=1, stroke=0); c.setFillColor(colors.white); c.setFont("Helvetica", 6.8); c.drawString(cx - 62 - tw, y - 2.5, lab)
    footer(c, ["Pin 22 (BCM25) is the DAC/amp ENABLE, 3.3 V logic, active high: never put 5 V on it. 3V3 pins 1 and 17 on 3V3_2, 5 V pins 2 and 4 from the Pololu VOUT.",
               "Buttons are active low. Firmware assumes no external button pull-ups (internal RTC pull-ups wake it from sleep): check the HAT schematic before copying pull-ups into the PCB."])


# ============================ page 5: Node ===================================================
NODE_L = [(1, "3V3", "3V3 <- 3V3_2 (supply)", "power"), (2, "EN", "not connected (no net)", "caution"), (3, "SVP IO36", "", None), (4, "SVN IO39", "", None),
          (5, "IO34", "", None), (6, "IO35", "", None), (7, "IO32", "", None), (8, "IO33", "", None), (9, "IO25", "I2S_LRC <-> Feather IO18 / HAT 35", "i2s"),
          (10, "IO26", "I2S_BCLK <-> Feather IO17 / HAT 12", "i2s"), (11, "IO27", "", None), (12, "IO14", "", None), (13, "IO12", "", None),
          (14, "GND", "GND", "gnd"), (15, "IO13", "", None), (16, "SD2 IO9", "flash: do not use", "caution"), (17, "SD3 IO10", "flash: do not use", "caution"),
          (18, "CMD IO11", "flash: do not use", "caution"), (19, "5V", "not connected (supply is the 3V3 pin from 3V3_2)", "caution")]
NODE_R = [(38, "GND", "GND", "gnd"), (37, "IO23", "", None), (36, "IO22", "I2S_DATA <-> Feather IO14 / HAT 40", "i2s"), (35, "TX IO1", "UART0 TX (ROM loader; no PCB header)", "caution"),
          (34, "RX IO3", "UART0 RX (ROM loader; no PCB header)", "caution"), (33, "IO21", "", None), (32, "GND", "GND", "gnd"), (31, "IO19", "", None), (30, "IO18", "", None),
          (29, "IO5", "", None), (28, "IO17", "BT_UART_RX: TX2 -> Feather IO44", "bt"), (27, "IO16", "BT_UART_TX: RX2 <- Feather IO43", "bt"), (26, "IO4", "", None),
          (25, "IO0", "NODE_IO0 <- Feather IO7 (wake, active low)", "bt"), (24, "IO2", "", None), (23, "IO15", "", None), (22, "SD1 IO8", "flash: do not use", "caution"),
          (21, "SD0 IO7", "flash: do not use", "caution"), (20, "CLK IO6", "flash: do not use", "caution")]


def page_node(c, n):
    header(c, "U2  Node ESP32-S (NodeMCU-32S, 38-pin) - top view, antenna at top", n)
    bx, bw, top, step = W / 2 - 55, 110, H - 96, 21
    c.setFillColor(colors.HexColor("#0d47a1")); c.roundRect(bx, 52, bw, top - 52 + 14, 6, fill=1, stroke=0)
    c.setFillColor(colors.HexColor("#b0bec5")); c.rect(bx + 12, top - 36, bw - 24, 50, fill=1, stroke=0)
    c.setFillColor(colors.black); c.setFont("Helvetica-Bold", 7.5); c.drawCentredString(bx + bw / 2, top - 8, "ESP32-WROOM-32")
    c.setFillColor(colors.white); c.setFont("Helvetica", 6); c.drawCentredString(bx + bw / 2, 56, "micro-USB (CP2102, UART0)")
    def col(items, left):
        for i, (pn, nm, lab, k) in enumerate(items):
            y = top - 44 - i * step
            px = bx + 8 if left else bx + bw - 8
            c.setFillColor(C(k) if k else colors.white); c.circle(px, y, 5.4, fill=1, stroke=0)
            c.setFillColor(colors.white if k else colors.black); c.setFont("Helvetica-Bold", 5.4); c.drawCentredString(px, y - 2, str(pn))
            c.setFillColor(colors.white); c.setFont("Helvetica-Bold", 7)
            if left: c.drawString(bx + 16, y - 2.5, nm)
            else: c.drawRightString(bx + bw - 16, y - 2.5, nm)
            if lab:
                tw = c.stringWidth(lab, "Helvetica", 6.6) + 8
                c.setFillColor(C(k))
                if left:
                    c.roundRect(bx - 12 - tw, y - 6, tw, 12, 2, fill=1, stroke=0); c.setFillColor(colors.white); c.setFont("Helvetica", 6.6); c.drawString(bx - 8 - tw, y - 2.5, lab)
                else:
                    c.roundRect(bx + bw + 12, y - 6, tw, 12, 2, fill=1, stroke=0); c.setFillColor(colors.white); c.setFont("Helvetica", 6.6); c.drawString(bx + bw + 16, y - 2.5, lab)
    col(NODE_L, True); col(NODE_R, False)
    footer(c, ["Pin numbers follow the Ai-Thinker NodeMCU-32S v1.3 table (1-19 left, 20-38 right from the USB end), carried from rev 3. Firmware: include/options.h, COMPANION_BOARD_NODEMCU32S.",
               "UART0 (IO1/IO3) is the ROM loader, so the Feather link on UART2 (IO16/IO17) cannot flash the Node. There is no PCB UART0 header (no space for extra pins).",
               "The Node is pulled out of the enclosure and flashed over its own USB. Do not plug USB in while it is installed. Boot straps IO0/2/5/12/15 are not used for signals."])


# ============================ page 6: small parts ============================================
def page_small(c, n):
    header(c, "U3 Pololu S7V8F5, M1 MPU6050, M2 microSD, R1 - small parts", n)
    def pins(x, y, title, rows, w=270):
        c.setFillColor(colors.HexColor("#eceff1")); c.setStrokeColor(colors.HexColor("#555555")); c.roundRect(x, y - 16 * len(rows) - 24, w, 16 * len(rows) + 40, 5, fill=1, stroke=1)
        c.setFillColor(colors.black); c.setFont("Helvetica-Bold", 9); c.drawString(x + 8, y + 6, title)
        for i, (pn, lab, k) in enumerate(rows):
            yy = y - 12 - i * 16
            c.setFillColor(C(k)); c.circle(x + 14, yy + 2, 5, fill=1, stroke=0)
            c.setFillColor(colors.black); c.setFont("Helvetica-Bold", 7.5); c.drawString(x + 24, yy - 1, pn)
            tw = c.stringWidth(lab, "Helvetica", 6.8) + 8
            c.setFillColor(C(k)); c.roundRect(x + 64, yy - 4, min(tw, w - 72), 12, 2, fill=1, stroke=0)
            c.setFillColor(colors.white); c.setFont("Helvetica", 6.8); c.drawString(x + 68, yy - 1, lab)
    pins(24, H - 90, "U3  Pololu S7V8F5 (#2123)  4 pins, 0.1 in", [("SHDN", "3V3_2 direct + R1 4.7 k to GND", "power"), ("VIN", "VBAT <- Feather BAT", "power"), ("GND", "GND", "gnd"), ("VOUT", "V5 -> HAT pins 2 + 4", "power")])
    pins(310, H - 90, "M1  MPU6050 (GY-521 style)", [("VCC", "3V3_2", "power"), ("GND", "GND", "gnd"), ("SCL", "I2C_SCL <- Feather IO9 (IMU pull-ups on VCC)", "ctrl"), ("SDA", "I2C_SDA <- Feather IO8 (IMU pull-ups on VCC)", "ctrl"), ("AD0, INT", "not connected (addr 0x68)", "caution")], 250)
    pins(24, H - 220, "M2  microSD (Core Electronics CE09444)", [("1 VCC", "3V3_2 (3.3 V only)", "power"), ("2 CS", "SD_CS <- Feather IO1 (no module PU)", "spi"), ("3 MOSI", "SPI_MOSI <- IO35 (shared)", "spi"), ("4 CLK", "SPI_SCK <- IO36 (shared)", "spi"), ("5 MISO", "SPI_MISO -> IO37", "spi"), ("6 GND", "GND", "gnd")])
    pins(310, H - 220, "R1  4.7 k", [("1", "Pololu SHDN (and 3V3_2)", "power"), ("2", "GND", "gnd")], 250)
    st = ParagraphStyle("n", fontName="Helvetica", fontSize=7.6, leading=9.6)
    txt = ("<b>SHDN.</b> Active high, internal 100 k pull-up to VIN. Off below 0.4 V, on above 1.2 V. With 3V3_2 up the pin is at 3.3 V (on). With 3V3_2 off, R1 holds it near 0.19 V (off) even at 4.2 V on VIN. "
           "Never add a pull-up to an always-on rail on this pin.<br/><br/>"
           "<b>3V3_2 net.</b> HAT 1 + 17, IMU, SD, Node 3V3 and SHDN are all on it; none of them may have a pull-up or protection diode to 3V3_1 or VBAT, or they leak in sleep.<br/><br/>"
           "<b>Sleep draw.</b> With IO39 held low every 3V3_2 load and the 5 V rail are off. The onboard MAX17048 stays cell-powered; firmware puts it into its own sleep over I2C first. What remains is the Feather in deep sleep, the sleeping gauge, and the SHDN leakage "
           "(about 10 uA per volt of VIN: ~40 uA at 4.2 V, set by the Pololu pull-up and R1).")
    p = Paragraph(txt, st); pw, ph = p.wrapOn(c, 250, 300); p.drawOn(c, 590, H - 90 - ph + 12)
    footer(c, ["Pololu S7V8F5 data (pololu.com/product/2123): Vin 2.7-11.8 V, fixed 5 V, SHDN under 0.4 V = off, over 1.2 V = on, no reverse-polarity protection, current falls when stepping up from a low Vin.",
               "Pin order for U3 is as labelled on the board edge (SHDN, VIN, GND, VOUT): check the silkscreen before layout."])


# ============================ pages: net list ================================================
def netlist_pages(c, n0):
    st = ParagraphStyle("c", fontName="Helvetica", fontSize=6.4, leading=7.4)
    sb = ParagraphStyle("h", parent=st, fontName="Helvetica-Bold", fontSize=6.8)
    head = ["#", "Net", "From", "To", "Domain", "In sleep", "Notes"]
    rows = [[Paragraph(h, sb) for h in head]]
    for i, r in enumerate(NETS, 1):
        rows.append([Paragraph(str(i), st), Paragraph("<b>%s</b>" % r["net"], st), Paragraph(r["frm"], st), Paragraph(r["to"], st),
                     Paragraph(r["dom"], st), Paragraph(r["sleep"], st), Paragraph(r["note"], st)])
    cw = [24, 66, 112, 144, 50, 60, 322]
    page = n0; idx = 1
    while idx < len(rows):
        header(c, "April's Speaker - net list for schematic capture" + (" (cont.)" if page > n0 else ""), page)
        avail = H - 62 - 36; chunk = [rows[0]]; used = 0
        while idx < len(rows):
            t = Table([rows[idx]], colWidths=cw); _, h = t.wrapOn(c, W, H)
            if used + h > avail - 14: break
            chunk.append(rows[idx]); used += h; idx += 1
        t = Table(chunk, colWidths=cw, repeatRows=1)
        sty = [("GRID", (0, 0), (-1, -1), 0.3, colors.HexColor("#c7c7c7")), ("BACKGROUND", (0, 0), (-1, 0), colors.HexColor("#eceff1")), ("VALIGN", (0, 0), (-1, -1), "TOP"),
               ("TOPPADDING", (0, 0), (-1, -1), 1.5), ("BOTTOMPADDING", (0, 0), (-1, -1), 1.5)]
        for j in range(1, len(chunk)):
            k = NETS[idx - len(chunk) + j - 1]["cat"]
            sty.append(("LINEBEFORE", (0, j), (0, j), 3, C(k)))
        t.setStyle(TableStyle(sty)); tw, th = t.wrapOn(c, W, H); t.drawOn(c, 24, H - 62 - th)
        footer(c); c.showPage(); page += 1
    return page


# ============================ final: protocol, PCB notes, confirm ============================
PCB_NOTES = [
 "Rails: 3V3_1 is unused outside the Feather. Put every off-Feather part (HAT 3V3 pins 1+17, IMU, SD, Node 3V3, SHDN) on 3V3_2 and keep every pull-up/protection for them on 3V3_2 too.",
 "U3 SHDN: wire to 3V3_2 directly and add R1 4.7 k to GND close to the pin. No pull-up. Do not drive it from a GPIO.",
 "Add bulk capacitance: >= 100 uF on 3V3_2 at the Node (BT TX peaks), and bulk on V5 at the HAT pins 2/4 for amp peaks. U3 has no reverse protection: protect VBAT if it leaves the board.",
 "LDO2 headroom: Node on 3V3_2 is more efficient than boost then the Node AMS1117, and uses fewer parts, but the load list on page 2 is an estimate. Check the NCP167 (700 mA) current, dropout and heat at Vin 5 V (USB) against the total 3V3_2 load.",
 "Flashing the Node: it is pulled out of the enclosure and flashed over its own USB (UART0). No PCB UART0 header (no space for extra pins). The Feather cannot flash it (link is UART2; ROM loader is UART0); /set?nodeflash=1 has been removed from the April firmware. Node EN has no net.",
 "Node strap and wake: IO0 needs a ~10 k pull-up to 3V3_2 (the NodeMCU board has it; a bare module does not). The NodeMCU already has EN RC; do not route EN. Keep IO0 loading tiny (no RC beyond ~1 nF): the Feather's 5 ms low pulse must end before the wake reset samples the strap, or it enters download mode. A 100-330 R series resistor between IO7 and IO0 is fine.",
 "Node USB is not accessible in the enclosure. Do not plug the Node's USB in while it is installed (it can back-feed 3V3_2).",
 "UART link: 100 R series each way (already on the board). TX idles high while awake (so the Node's RX never floats and the Node can idle-sleep); the Feather parks TX and IO7 hi-Z just before 3V3_2 drops. Do not add pull-ups to 3V3_1 on those lines.",
 "I2C: SDA/SCL (IO8/IO9) are shared with the Feather's onboard MAX17048 (cell-powered, addr 0x36). IMU pull-ups are on 3V3_2; no extra pull-ups. The gauge stays up with the battery; firmware puts it into its own sleep over I2C before LDO2 drops, and re-inits it after wake.",
 "SD: CE09444 confirmed (own CS pin, no module pull-up). Add R2 10 k CS pull-up to 3V3_2 on the PCB, plus 100 R series on CLK/MOSI/MISO/CS. LED caveat: any LED on 3V3_2 is lit whenever awake, and dark in sleep.",
 "Strap pins: IO3 (AMP_EN) is a JTAG-source strap (eFuse not set); IO0 (BOOT) unused; Node IO2/5/12/15 unused for signals. Keep Node antenna keep-out and the Feather u.FL (IO41 = HIGH) clear.",
]


def page_last(c, n):
    header(c, "Protocol, PCB notes, confirmed and still open", n)
    st = ParagraphStyle("p", fontName="Helvetica", fontSize=6.5, leading=8.0, leftIndent=8, bulletIndent=0)
    sh = ParagraphStyle("hh", fontName="Helvetica-Bold", fontSize=8.5, leading=11)
    def col(x, wd, y0, title, items):
        c.setFillColor(colors.black); c.setFont("Helvetica-Bold", 8.5); c.drawString(x, y0, title); y = y0 - 6
        for it in items:
            if it.startswith("<b>") and it.endswith("</b>"):
                y -= 4
                p = Paragraph(it, sh); w_, h_ = p.wrapOn(c, wd, 400); p.drawOn(c, x, y - h_); y -= h_ + 2
            else:
                p = Paragraph(it, st, bulletText="-"); w_, h_ = p.wrapOn(c, wd, 400); p.drawOn(c, x, y - h_); y -= h_ + 2.5
        return y
    proto = ["Node link: 115200 8N1. PING -> PONG. After boot or wake the Node sends <b>READY wake=&lt;ext0|boot&gt;</b>, which the Feather treats as a PONG.",
             "Wake: if PING gets no PONG, Feather IO7 goes low for 5 ms then hi-Z; wait for READY; retry once. Verified 7 Dec: READY wake=ext0.",
             "Leaving BT: DISCONNECT, then SLEEP -> OK sleep; the Node deep-sleeps (ext0 on IO0, low). The Node also sleeps by itself after 30 s with no BT and no UART command.",
             "While 3V3_2 is on, TX idles high (7035b40) so the Node RX does not float. Before the Feather sleeps, TX and IO7 are parked hi-Z, then 3V3_2 goes off.",
             "Feather deep sleep: hold button A ~2 s on the player screen. A/B/X/Y wake it (ext1 any-low). Wake = reboot; 3V3_2, the 5 V rail and the Node cold-boot."]
    y = col(24, 250, H - 70, "Wake / sleep protocol", proto)
    y2 = col(300, 255, H - 70, "PCB notes", PCB_NOTES)
    right = ["<b>Confirmed (7 Dec).</b>"] + list(CONFIRMED) + ["<b>Still to confirm.</b>"] + list(CONFIRM)
    y3 = col(575, 245, H - 70, "Confirmed / still open", right)
    footer(c)


# ============================ csv / md ======================================================
def write_csv():
    os.makedirs(os.path.dirname(OUT_CSV), exist_ok=True)
    with open(OUT_CSV, "w", newline="") as f:
        w = csv.writer(f); w.writerow(["id", "net", "from", "to", "domain", "in_sleep", "category", "notes"])
        for i, r in enumerate(NETS, 1):
            w.writerow([i, r["net"], r["frm"], r["to"], r["dom"], r["sleep"], r["cat"], r["note"]])


def md_table():
    out = ["| # | Net | From | To | Domain | In sleep | Notes |", "|---|-----|------|----|--------|----------|-------|"]
    for i, r in enumerate(NETS, 1):
        esc = lambda s: s.replace("|", "/")
        out.append("| %d | `%s` | %s | %s | %s | %s | %s |" % (i, esc(r["net"]), esc(r["frm"]), esc(r["to"]), esc(r["dom"]), esc(r["sleep"]), esc(r["note"])))
    return "\n".join(out)


def refresh_md():
    if not os.path.exists(OUT_MD): return
    s = open(OUT_MD).read()
    new = "<!-- NETLIST:BEGIN (generated by tools/docs/make_aprils_wiring_pdf.py; edit tools/docs/aprils_speaker_hw.py) -->\n" + md_table() + "\n<!-- NETLIST:END -->"
    s2 = re.sub(r"<!-- NETLIST:BEGIN.*?<!-- NETLIST:END -->", lambda m: new, s, flags=re.S)
    open(OUT_MD, "w").write(s2)


def main():
    c = canvas.Canvas(OUT_PDF, pagesize=(W, H))
    c.setTitle("April's Speaker - wiring map (%s, %s)" % (REV, DATE)); c.setAuthor("Cain Davidson"); c.setSubject("Schematic/PCB source: power tree, pinouts, net list")
    n = 1
    for fn in (page_block, page_power, page_feather, page_hat, page_node, page_small):
        fn(c, n); c.showPage(); n += 1
    n = netlist_pages(c, n)
    page_last(c, n); c.showPage(); c.save()
    write_csv(); refresh_md()
    print("wrote", OUT_PDF, OUT_CSV, "pages", n)


if __name__ == "__main__":
    main()
