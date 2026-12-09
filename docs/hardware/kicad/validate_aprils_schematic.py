#!/usr/bin/env python3
"""Compare the netlist kicad-cli exports from aprils_speaker.kicad_sch with docs/hardware/aprils-speaker-netlist.csv.

The CSV is parsed independently of the generator (regexes on the From/To text, pin names/numbers resolved from the
exported netlist, '(pin N)' claims in the CSV cross-checked against the symbol numbering).

  kicad-cli sch export netlist --format kicadxml --output net.xml aprils_speaker.kicad_sch
  python3 validate_aprils_schematic.py aprils-speaker-netlist.csv net.xml
Exit code 0 = match.
"""
import csv, re, sys, collections
import xml.etree.ElementTree as ET

csv_path, xml_path = sys.argv[1], sys.argv[2]
root = ET.parse(xml_path).getroot()

pins = collections.defaultdict(dict)       # ref -> {pin number: pinfunction}
net_of = {}                                # (ref, pin) -> net name
nets = collections.defaultdict(set)
for net in root.find("nets"):
    name = net.get("name").lstrip("/")
    for node in net:
        key = (node.get("ref"), node.get("pin"))
        pins[key[0]][key[1]] = node.get("pinfunction") or ""
        net_of[key] = name
        nets[name].add(key)

def num_for(ref, token):
    hits = [n for n, f in pins[ref].items() if f.split("/")[0] == token]
    if not hits:
        raise SystemExit("cannot resolve %s %s" % (ref, token))
    return hits

errors = []
def err(msg):
    errors.append(msg); print("MISMATCH:", msg)

def resolve(ref, txt):
    """Return list of pin numbers for 'ref txt' where txt is the CSV text after the reference."""
    txt = txt.strip()
    m = re.match(r"pins? ([\d, ]+?)(?:\s*\(|$)", txt)
    if m:
        return [n.strip() for n in m.group(1).split(",") if n.strip()]
    if not txt:
        return None
    if txt.startswith("LDO2 3V3"):
        return num_for(ref, "3V3_LDO2")
    if re.match(r"3V3 \(LDO1\)", txt):
        return num_for(ref, "3V3_LDO1")
    tok = txt.split()[0]
    m = re.search(r"\(pins? ([\d, ]+)\)", txt)
    if tok == "GND" and m:
        return [n.strip() for n in m.group(1).split(",")]
    nums = num_for(ref, tok)
    if tok == "GND" and len(nums) > 1 and ref != "U2":
        nums = nums[:1]
    # cross-check numbers quoted in the CSV, e.g. 'CLK (4)', 'IO26 (pin 10)', 'IO16 (RX, pin 27)', '3V3 (pin 1)'
    q = re.search(r"\((?:[A-Za-z]+, )?(?:pin )?(\d+)\)", txt)
    if q and q.group(1) not in nums and not txt.startswith("BAT"):
        err("%s %s: CSV says pin %s, schematic has %s" % (ref, tok, q.group(1), nums))
    return nums

SPLIT = re.compile(r"\s\+\s|,\s(?=[UAMR]\d(?:\s|$))|\s/\s")
def endpoints(cell):
    out = []
    for piece in SPLIT.split(cell):
        piece = piece.strip()
        m = re.match(r"([UAMR]\d)\b\s*(.*)$", piece)
        if not m:
            continue            # e.g. 'SD_CS' after a slash, '(no connection)'
        ref, rest = m.groups()
        out.append((ref, rest))
    return out

expected = collections.defaultdict(set)     # net -> {(ref, pin)}
unconnected_expected = set()
rows = list(csv.DictReader(open(csv_path)))
for r in rows:
    net = r["net"]; frm = r["from"]; to = r["to"]
    if net == "(on-board)" or net == "ALS":
        continue                              # on-board Feather connections, not external nets
    if net == "3V3_1":
        unconnected_expected.add(("U1", num_for("U1", "3V3_LDO1")[0])); continue
    if net == "SHDN_PD":
        # 'U3 SHDN' and 'R1 (4.7 k) to GND': R1 pin 1 shares SHDN's node, pin 2 is GND
        shdn = num_for("U3", "SHDN")[0]
        expected["@same:U3.%s" % shdn].add(("R1", "1")); expected["GND"].add(("R1", "2")); continue
    if net == "SD_CS_PU":
        cs = num_for("M2", "CS")[0]
        expected["@same:M2.%s" % cs].add(("R2", "1")); expected["3V3_2"].add(("R2", "2")); continue
    for cell in (frm, to):
        for ref, rest in endpoints(cell):
            if ref == "R1" and not rest:
                expected[net].add(("R1", "2")); continue
            nums = resolve(ref, rest)
            for n in nums:
                expected[net].add((ref, n))
# the Node's EN has no connection (docs) and 3V3_1 feeds nothing
unconnected_expected.add(("U2", num_for("U2", "EN")[0]))

# resolve '@same:' pseudo nets
for k in [k for k in expected if k.startswith("@same:")]:
    ref, pin = k[6:].split(".")
    actual = None
    for n, ks in expected.items():
        if (ref, pin) in ks and not n.startswith("@"):
            actual = n
    if actual is None:
        err("no expected net holds %s.%s" % (ref, pin))
    else:
        expected[actual] |= expected.pop(k)

ok_nets = 0
for name, want in sorted(expected.items()):
    got = nets.get(name)
    if got is None:
        err("net %s missing from schematic netlist" % name); continue
    if got != want:
        err("net %s: missing %s, extra %s" % (name, sorted(want - got), sorted(got - want)))
    else:
        ok_nets += 1
claimed = set().union(*expected.values())
extra_nets = [n for n in nets if n not in expected and not n.startswith("unconnected-")]
for n in extra_nets:
    err("schematic has net %s that is not in the CSV: %s" % (n, sorted(nets[n])))
for ref_pin in unconnected_expected:
    n = net_of.get(ref_pin, "")
    if not n.startswith("unconnected-"):
        err("%s should be unconnected but is on %s" % (ref_pin, n))
# every remaining pin must be unconnected
stray = [(k, v) for k, v in net_of.items() if k not in claimed and not v.startswith("unconnected-")]
for k, v in stray:
    err("pin %s is on net %s but not in the CSV" % (k, v))

total_pins = sum(len(v) for v in pins.values())
print("CSV rows parsed: %d, expected nets: %d, nets matching exactly: %d/%d" % (len(rows), len(expected), ok_nets, len(expected)))
print("pins in schematic: %d, connected per CSV: %d, unconnected (no-connect): %d" % (total_pins, len(claimed), total_pins - len(claimed)))
print("RESULT:", "MATCH" if not errors else "%d MISMATCHES" % len(errors))
sys.exit(1 if errors else 0)
