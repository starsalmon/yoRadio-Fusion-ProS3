# April's speaker: schematic for EasyEDA Pro import

Generated 9 Dec 2026 from [../aprils-speaker-netlist.csv](../aprils-speaker-netlist.csv) (hardware doc rev 7, 7 Dec 2026).
This is a starting point for the real schematic and PCB, not a finished design. **No footprints are assigned.**

## Files

| File | What it is |
|------|------------|
| aprils_speaker.kicad_sch / .kicad_pro | The schematic, KiCad 8 format (file version 20231120). Symbols are embedded, so no library is needed. |
| kicad6_fallback/ | The same schematic in KiCad 6 syntax (file version 20211123), in case EasyEDA Pro rejects the KiCad 8 file. |
| aprils_speaker_easyeda_import_kicad8.zip / aprils_speaker_easyeda_import_kicad6_fallback.zip | The same files as zips for EasyEDA Pro's import box. |
| aprils_speaker.pdf / preview.png | What it looks like (A3, one sheet). |
| aprils_speaker.net, aprils_speaker_netlist.xml | Netlists exported by kicad-cli 9.0.2. |
| erc.rpt, validation.txt | ERC report and the CSV-versus-schematic comparison. |
| gen_aprils_schematic.py | The generator. `python3 gen_aprils_schematic.py OUT_DIR` (add `--kicad6` for the fallback). The nets table in it is a hand transcription of the CSV. |
| validate_aprils_schematic.py | Re-parses the CSV independently and compares it with the netlist kicad-cli exports. |

Rebuild and check:

```bash
cd docs/hardware/kicad
python3 gen_aprils_schematic.py /tmp/sch
kicad-cli sch erc --output /tmp/sch/erc.rpt --format report --severity-all /tmp/sch/aprils_speaker.kicad_sch
kicad-cli sch export netlist --format kicadxml --output /tmp/sch/net.xml /tmp/sch/aprils_speaker.kicad_sch
python3 validate_aprils_schematic.py ../aprils-speaker-netlist.csv /tmp/sch/net.xml
```

## Import into EasyEDA Pro

EasyEDA Pro's docs say it imports KiCad files from versions below 10.0, and that its Format Converter accepts
.kicad_sch and .kicad_pro (https://prodocs.easyeda.com/en/import-export/import-kicad/ and
https://prodocs.easyeda.com/en/import-export/easyeda-pro-format-converter/). I could not run EasyEDA Pro here, so the
import itself is untested.

1. Use `aprils_speaker_easyeda_import_kicad8.zip` as it is (no need to unzip it).
2. In EasyEDA Pro: File > Import > KiCad (or drag the zip onto the Start page). Choose the zip (or the .kicad_sch).
3. If that errors, try the Format Converter (the same Import menu) with the same zip.
4. If it still errors, repeat with `aprils_speaker_easyeda_import_kicad6_fallback.zip`.
5. Open the imported schematic. Every pin carries a net label named as in the CSV, so check Design Manager > Nets against the CSV.
6. Assign footprints to U1, U2, U3, A1, M1, M2, R1, R2 (hint in each part's Footprint_hint property), then Convert Schematic to PCB.

## How it is drawn

- One symbol per module: U1 FeatherS3[D] (28 header pins), U2 NodeMCU-32S (38 pins), U3 Pololu S7V8F5 (4 pins),
  A1 Pirate Audio HAT (the 40-pin Raspberry Pi header), M1 MPU6050 (GY-521) IMU, M2 CE09444 microSD. R1 4.7k, R2 10k.
- Connectivity is by net labels on a short wire at each pin, named exactly as the CSV (3V3_2, V5, VBAT, SPI_SCK, and so on).
  GND uses GND power symbols (one PWR_FLAG so ERC knows GND is driven).
- Every pin with no net has a no-connect flag. Pins the docs say have no connection: Feather 3V3 (LDO1, "3V3_LDO1") and Node EN.
  The other flagged pins are just unused by this design.
- SHDN_PD in the CSV is not its own net: U3 SHDN is tied directly to 3V3_2, and R1 4.7k runs from that node to GND.
- R2 (10k) is between SD_CS and 3V3_2. Nothing else is added: no I2C pull-ups, no button pull-ups, no nodeflash header, no Node EN wire.

## Pin sources

- FeatherS3[D]: Unexpected Maker pinout card
  (https://github.com/UnexpectedMaker/um-series-d/blob/main/pinout_cards/FeatherS3D_pinout.webp) and its schematic
  (schematics/schematic-feathers3d-p1.pdf in the same repo). Names and order are from the card; the pin NUMBERS 1-28 are ours
  (left header 1-16 with USB at the top, right header 17-28). They are not an official numbering.
- NodeMCU-32S: Ai-Thinker NodeMCU-32S specification v1.3, pin table (read through the iotcrazy.com copy,
  https://iotcrazy.com/download/NodeMCU-32S%20Core%20Development%20Board.pdf). Pins 1-19 left, 20-38 right.
  Pins 9, 10, 14, 25, 27, 28, 32, 36 and 38 match the numbers quoted in the CSV.
- Pirate Audio HAT / Raspberry Pi header: https://pinout.xyz/pinout/pirate_audio_3w_amp (every HAT pin in the CSV matches it,
  including Button Y on pin 18 / GPIO 24 and pin 38 / GPIO 20 on older boards).
- Pololu S7V8F5: https://www.pololu.com/product/2123 (four connections: SHDN, VIN, GND, VOUT; the pin order in the symbol follows the repo docs).
- GY-521 (MPU6050) and CE09444 pin order: taken from the repo hardware doc and the common GY-521 header order (VCC GND SCL SDA XDA XCL AD0 INT);
  check them against the actual boards.

## Things to check before layout

1. Feather pin numbering is ours. Use the real FeatherS3[D] footprint (UM publishes a KiCad one for the other Series[D] boards; check for this one) and map pins by name.
2. The doc says the LDO2 3V3 pad is "header pad 13". On the pinout card it is the last pad of the 16-pin header, next to TX (pad 16 in our numbering). Confirm on the board.
3. pinout.xyz also marks Pi pins 3 and 5 (GPIO2/GPIO3, I2C1) on the Pirate Audio page. The netlist leaves them unconnected; confirm against the HAT schematic.
4. M1 and M2 pin orders (see above), and that the Pololu pin order matches your module.
5. Open items in the hardware doc still apply (button pull-ups, NCP167 load, 50 ms boost start-up).
6. The Feather's ALS (IO4) and the other on-board-only signals (IO2, 34, 39, 40, 41, 13) are not on the header, so they are not in this schematic.
