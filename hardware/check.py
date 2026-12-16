"""Check the A15 KiCad design and price sheet. Optionally plot the README images."""

import argparse
import csv
import json
import os
from collections import Counter
from decimal import Decimal
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET

import pcbnew

HERE = Path(__file__).resolve().parent
SCHEMATIC = "BaudGuard.kicad_sch"


def require(test, message):
    if not test:
        raise SystemExit(message)


def check_bom(design):
    parts = {part.get("ref"): part for part in design.findall("components/comp")}
    resistor = "Resistor_SMD:R_0805_2012Metric"
    critical = {
        "J9": ("1-84952-6", "Connector_FFC-FPC:TE_1-84952-6_1x16-1MP_P1.0mm_Horizontal"),
        "U22": ("TCA6408APWR", "Package_SO:TSSOP-16_4.4x5mm_P0.65mm"),
        "RV1": ("10k", "Potentiometer_SMD:Potentiometer_Bourns_3314G_Vertical"),
        "Q12": ("BSS138-7-F", "Package_TO_SOT_SMD:SOT-23"),
        "R92": ("68R", resistor),
        "R93": ("100R", resistor),
        **{ref: ("10k", resistor) for ref in ("R89", "R90", "R91", "R94")},
        "U20": ("TSR 2-2450N", "Converter_DCDC:Converter_DCDC_TRACO_TSR2-24xxN_TSR2-24xxxN_THT"),
        "U21": ("OKR-T/3-W12-C", "BaudGuard:OKR_T3_W12_C"),
        "C59": ("22u 25V", "Capacitor_SMD:C_1210_3225Metric"),
        "C60": ("10u 16V", "Capacitor_SMD:C_1206_3216Metric"),
        "F1": ("5A fast", "Fuse:Fuse_1206_3216Metric"),
        "D2": ("SMBJ12CA", "Diode_SMD:D_SMB"),
        "U3": ("LM74502DDFR", "Package_TO_SOT_SMD:Texas_DDF0008A_SOT-8_1.6x2.9mm_P0.65mm"),
        **{ref: ("AOSP36326C", "Package_SO:SOIC-8_3.9x4.9mm_P1.27mm") for ref in ("Q10", "Q11")},
        **{ref: ("TPS2553DBVR", "Package_TO_SOT_SMD:SOT-23-6") for ref in ("U15", "U16")},
        **{ref: (value, resistor) for ref, value in (
            ("R47", "10k"), ("R48", "10k"), ("R50", "10k"), ("R61", "49k9"),
            ("R87", "523R"), ("R88", "523R"),
            ("R71", "86k6"), ("R72", "10k"), ("R85", "5k1"), ("R86", "26k1"))},
        **{ref: ("150u 35V", "Capacitor_THT:CP_Radial_D8.0mm_P3.50mm") for ref in ("C53", "C54")},
        **{ref: (value, "Capacitor_SMD:C_0805_2012Metric") for ref, value in (
            ("C55", "100n"), ("C56", "100n"), ("C57", "100n"), ("C58", "10n"),
            ("C61", "100n"), ("C62", "100n"))},
    }
    usb_parts = {"U15", "U16", "U21", "C42", "C43", "C44", "C45", "C46", "C53", "C54", "C55",
                 "C59", "C60", "R61", "R62", "R66", "R74", "R86", "R87", "R88", "D24"}
    for ref, (value, footprint) in critical.items():
        require(ref in parts and parts[ref].findtext("value") == value
                and parts[ref].findtext("footprint") == footprint, f"Check part {ref}")
    seen = set()
    costs = Counter()
    lcd_count = 0
    hub_wiring = {
        "Adafruit 1099": "Pico Micro-B to captive USB-A",
        "Tensility 10-02222": "J13 to hub",
        "Adam Tech CG-P-M8-1.25": "Rear panel / J13",
    }
    wiring_count = Counter()
    with (HERE / "BOM.csv").open(newline="", encoding="utf-8") as source:
        for row in csv.DictReader(source):
            refs = row["References"].split()
            group = row["Group"]
            qty = int(row["Qty"])
            part = row["Part or specification"]
            price = Decimal(row["Unit USD"])
            require(price * qty == Decimal(row["Extended USD"]), f"Check cost for {part}")
            require(price >= 0 and qty > 0, f"Invalid price or quantity for {part}")
            costs[group] += price * qty
            if group == "Modules" and part == "NHD-02161Z-FSY-YBW-C":
                require(row["Footprint or connection"].startswith("J9 /"), "Check LCD attachment")
                lcd_count += qty
            if part in hub_wiring:
                require(group == "USB option" and row["Footprint or connection"] == hub_wiring[part],
                        f"Check USB harness connection for {part}")
                wiring_count[part] += qty
            if group == "Supply":
                require(row["Footprint or connection"] == "J1"
                        and part == "MEAN WELL NGE30U09-P1J 9 V 3.33 A",
                        "Check regulated J1 supply")
            if group not in ("Carrier", "USB hardware", "Ethernet hardware", "PCB features", "DNP"):
                require(not refs, f"Unexpected board references for {part}")
                continue
            require(len(refs) == qty, f"Check quantity for {part}")
            values = {}
            for ref in refs:
                require(ref not in seen and ref in parts, f"Duplicate or unknown {ref}")
                if ref in critical or ref in usb_parts:
                    expected = "USB hardware" if ref in usb_parts else "Carrier"
                    require(group == expected, f"Check population for {ref}")
                if ref == "F1":
                    require(part == "0466005.NR", "F1 must match the 1206 land pattern")
                if ref == "RV1":
                    require(part == "3314G-1-103E", "Check contrast trimmer")
                if ref in ("U3", "U15", "U16", "U20", "U21", "J9", "U22"):
                    require(part == critical[ref][0], f"Check ordering code for {ref}")
                if ref in ("R71", "R72", "R87", "R88"):
                    require("0.1%" in part, f"Check divider or trim tolerance at {ref}")
                if ref in ("R86", "R61"):
                    require(" 1%" in part, f"Check current limit tolerance at {ref}")
                seen.add(ref)
                component = parts[ref]
                values[component.findtext("value")] = None
                actual = component.findtext("footprint")
                require(actual == row["Footprint or connection"], f"Footprint changed on {ref}")
                dnp = component.find("property[@name='dnp']") is not None
                require(dnp == (group == "DNP"), f"Population changed on {ref}")
            require(" / ".join(values) == row["Schematic values"], f"Check values for {refs}")
    require(wiring_count == Counter(hub_wiring.keys()), "Check rear USB harness quantities")
    require(lcd_count == 1, "Include one Newhaven LCD")
    require(seen == parts.keys(), f"Missing references {parts.keys() - seen}")
    print(f"{len(seen)} schematic references accounted for")
    total = Decimal(0)
    for name in ("Carrier", "Modules", "USB hardware", "USB option",
                 "Ethernet hardware", "Ethernet option", "Fabrication", "Shelf case", "Supply", "Rack option"):
        require(name in costs, f"Missing {name}")
        total += costs[name]
        print(f"{name:18}  ${costs.pop(name):>7.2f}     cumulative ${total:.2f}")
    require(set(costs) == {"DNP", "PCB features"} and not costs["PCB features"],
            "Unaccounted cost group or priced test pad")


def check_connections(design):
    # Use physical pad numbers from the parts, independent of KiCad's net naming.
    for part in design.findall("components/comp"):
        ref = part.get("ref")
        footprint = part.findtext("footprint", "")
        require(not ref.startswith("K") and not footprint.startswith("Relay_"),
                f"Unexpected relay {ref} on fixed-wiring carrier")
    refs = {part.get("ref") for part in design.findall("components/comp")}
    require(not refs.intersection({"J12", "D26", "U14"}), "Legacy USB carrier parts found")
    require(refs.isdisjoint({"Q7", "Q8", "F2", "F3", "D1", "D18", "R39", "C41"}),
            "Old power parts on the dual-buck carrier")
    removed = {"D12", "D13", "D14", "D15", "R32", "R33", "R34", "R35"}
    require(not refs.intersection(removed), "Serial activity indicator returned")
    panel_parts = {"SW2", "D16", "D17", "R36", "R37", "R38", "C37"}
    require(not refs.intersection(panel_parts), "Unexpected front-panel switch or indicator circuit")
    pins = {}
    nets = set()
    for net in design.findall("nets/net"):
        name = net.get("name")
        require(not re.search(r"USB_(DP|DM|D[+-])", name), "USB data must stay in the cable")
        require(not re.search(r"(?:^|/)ACT[1-4]$", name), "Unexpected serial activity net")
        if name.startswith("unconnected-"):
            continue
        nodes = net.findall("node")
        require(len(nodes) >= 2, f"Single-pin net {name}")
        nets.add(name)
        for node in nodes:
            pins[f"{node.get('ref')}.{node.get('pin')}"] = name

    checked = set()

    def path(contacts, *, exact=False):
        names = {pins.get(contact) for contact in contacts.split()}
        require(None not in names and len(names) == 1, f"Open or crossed path {contacts}")
        name = names.pop()
        require(name not in checked, f"Short between expected paths at {contacts}")
        if exact:
            connected = {pad for pad, net in pins.items() if net == name}
            require(connected == set(contacts.split()), f"Unexpected branch on {contacts}")
        checked.add(name)

    for contacts in (
        "U20.2 U21.3 C2.2 C59.2 C60.2 R87.2 R88.2 "
        "J1.2 U3.2 J3.2 U7.15 U7.29 U7.43 J4.3 J9.1 J9.5 J9.MP Q1.2 "
        "U22.8 Q12.2 R90.2 R91.2 C61.2 C62.2 RV1.1 "
        "J10.3 J10.8 J10.13 J10.18 J11.3 J11.13 J11.18 J13.2 J14.2 "
        "U9.15 U10.15 U12.1 U12.2 U12.3 U12.8 U13.7 U15.2 U16.2 TP15.1 C53.2 C54.2 C55.2 R86.2 C57.2 C58.2 "
        "D2.2 C1.2 Q5.2 R47.2 R49.2 R51.2 R52.2 R61.2 R62.2 R67.2 R68.2 R72.2 R74.2 D24.1 "
        "C33.2 C38.2 C39.2 C42.2 C43.2 C44.2 C45.2 C46.2 SW1.2 "
        "J15.1 J15.2 J16.1 Q9.2 U17.2 U18.1 U18.4 U18.7 U18.10 U18.13 U19.1 U19.3 "
        "R75.2 R76.2 R77.2 R79.2 C47.2 C48.2 C49.2 C50.2 C51.2 C52.2",
        "U4.3 U1.8 U1.5 U7.14 U7.28 U7.42 U8.8 U9.16 U10.16 J4.1 TP5.1 "
        "U12.16 R45.1 R46.1 R48.1 R50.2 C38.1 C33.1",
        "J2.8 U1.6 TP1.1", "U1.7 U2.3 TP2.1", "U2.5 U2.6 D3.2 TP3.1 U22.16 U22.2 C62.1 J9.2 RV1.3 R92.1",
        "D3.1 U5.2 J3.1 R4.1 TP4.1 U17.1 C47.1",
        "U5.3 U19.5 R78.1 C52.1 U6.20 U11.8 U22.1 C61.1 R89.1 R94.1 TP6.1 Q2.1 Q3.1 U13.14 R53.1 R54.1 R55.1 R56.1 R70.1 C39.1",
        "U1.2 C8.1 C9.1 JP1.1", "U1.3 C10.1", "U1.1 SW1.1", "U2.4 C12.1",
        "J2.5 U6.2", "J2.6 U6.4", "J2.7 U6.12", "J3.4 U6.6", "J3.10 U6.1",
        "U6.18 U7.2", "U6.16 U7.48", "U6.8 U7.1", "U6.14 U7.3",
        "J3.11 Q1.3", "U7.20 R20.1", "R20.2 Q1.1",
        "J3.9 U6.19", "U6.9 R19.1", "U6.13 R19.2 U7.41 J4.2",
        "U7.16 U8.5", "U7.17 U8.2", "U7.18 U8.6", "U7.19 U8.1",
        # Switched I2C bus, always-on expander, boot and reset.
        "U11.1 U22.15 J3.6 R30.2 Q3.2", "U11.2 U22.14 J3.5 R31.2 Q2.2",
        "U12.14 R45.2 Q2.3", "U12.15 R46.2 Q3.3",
        # Charge pumps for the two identical TRS3232E transceivers.
        "U9.1 C24.1", "U9.3 C24.2", "U9.4 C25.1", "U9.5 C25.2", "U9.2 C26.1", "U9.6 C27.1",
        "U10.1 C29.1", "U10.3 C29.2", "U10.4 C30.1", "U10.5 C30.2", "U10.2 C31.1", "U10.6 C32.1",
        "J2.14 R5.2 R6.1",
    ):
        path(contacts)
    # Verify all branches of each shared signal, especially the SWD/UPDI handoff.
    for contacts in (
        "U7.34 Y1.1 C22.1", "U7.35 Y1.2 C23.1",
        # The top-side socket takes a straight tail with the same pin numbers.
        "U22.3 R89.2", "U22.13 R94.2", "U22.4 J9.4", "U22.5 R90.1 J9.6",
        "U22.9 J9.11", "U22.10 J9.12", "U22.11 J9.13", "U22.12 J9.14",
        "RV1.2 J9.3", "R92.2 J9.15", "Q12.3 J9.16",
        "R93.1 Q12.1 R91.1", "J3.13 R93.2",
        "U12.4 R67.1 R69.2", "J11.5 R69.1 Q6.1",
        "U12.6 Q4.1 R51.1", "U12.7 Q5.1 R52.1", "Q5.3 J11.11",
        "J3.14 R53.2 Q6.2", "Q6.3 Q4.2 R54.2 U13.1 U13.4",
        "Q4.3 R70.2 U13.10 U13.13",
        "J2.2 R55.2 U13.2", "U13.3 R57.1", "R57.2 J10.1",
        "J2.3 R56.2 U13.5", "U13.6 R58.1", "R58.2 J10.2",
        "J3.8 U6.11 R12.2 U13.9", "U13.8 R59.1", "R59.2 J14.1",
        "J3.7 U6.7 U13.12", "U13.11 R60.1", "R60.2 J14.3",
        # WIZ850io dedicated bus. Only MISO travels back to Walter.
        "J2.9 R77.1 U18.5", "U18.6 R81.1", "R81.2 J15.4",
        "J2.10 R76.1 U18.2", "U18.3 R80.1", "R80.2 J15.3",
        "J2.11 R83.1", "R83.2 U18.11", "U18.12 R79.1 J16.6",
        "J2.12 R78.2 U18.9", "U18.8 R82.1", "R82.2 J15.5",
        # Retained expander, switched power and active-low reset at the module.
        "U12.5 R68.1 U19.2", "U19.4 R75.1 U17.3",
        "U12.11 R49.1 Q9.1", "Q9.3 R84.2 J16.5",
        "U17.5 U18.14 TP13.1 C48.1 C49.1 C50.1 C51.1 R84.1 J16.2 J16.3",
        # Disconnect both polarities with the common-source input pair.
        "J1.1 F1.1",
        "F1.2 D2.1 C1.1 TP11.1 U3.1 U3.5 R71.1 C56.1 C57.1 Q10.5 Q10.6 Q10.7 Q10.8",
        "Q10.1 Q10.2 Q10.3 Q11.1 Q11.2 Q11.3 U3.8",
        "Q10.4 Q11.4 U3.6 R85.1", "U3.4 C56.2", "U3.7 R71.2 R72.1", "R85.2 C58.1",
        # Check the protected input and both independent outputs, including the trim pair.
        "Q11.5 Q11.6 Q11.7 Q11.8 U20.1 U21.2 C2.1 C59.1",
        "U20.3 U2.1 U4.2 TP8.1 R40.1 C3.1 C11.1",
        "U21.4 TP9.1 U15.1 U16.1 C42.1 C44.1 C45.1 C53.1 C55.1 C60.1",
        "U21.5 R87.1 R88.1",
        # P4 enables both active-high switches. Check P7 and P5 independently.
        "U12.9 R47.1 U15.3 U16.3",
        "U12.12 R50.1 U15.4 TP14.1", "U15.5 R86.1",
        "U15.6 C54.1 TP12.1 R66.1 R74.1 J13.1", "R66.2 D24.2",
        "U12.10 R48.2 U16.4", "U16.5 R61.1",
        "U16.6 J11.1 C46.1 C43.1 R62.1 TP10.1",
    ):
        path(contacts, exact=True)
    for header, used in (("J10", {1, 2, 3, 8, 13, 18}), ("J11", {1, 3, 5, 11, 13, 18})):
        for pin in range(1, 21):
            require((f"{header}.{pin}" in pins) == (pin in used), f"Check {header}.{pin}")
    for index, (tx, rx) in enumerate(((44, 45), (10, 11), (38, 39), (4, 5))):
        driver = f"U{9 + index // 2}"
        jack = f"J{5 + index}"
        ti, ro, to, ri = ((11, 12, 14, 13), (10, 9, 7, 8))[index % 2]
        path(f"U7.{tx} {driver}.{ti} R{26 + index}.2", exact=True)
        path(f"U7.{rx} {driver}.{ro}", exact=True)
        # Each RS-232 line goes directly to one jack and its protection diode.
        path(f"{driver}.{to} {jack}.6 D{4 + index * 2}.1", exact=True)
        path(f"{driver}.{ri} {jack}.3 D{5 + index * 2}.1", exact=True)
        for pad in ("4", "5", "SH"):
            require(pins[f"{jack}.{pad}"] == pins["J1.2"], f"Check {jack} return")
        for pad in (1, 2, 7, 8):
            require(f"{jack}.{pad}" not in pins, f"Unexpected {jack} connection")
    # Compare the branches with the rail pads, independent of any net labels.
    rail_pads = ("TP8.1", "TP5.1", "TP3.1", "TP4.1", "TP6.1")
    for offset, supply in enumerate(rail_pads):
        resistor, led = f"R{40 + offset}", f"D{19 + offset}"
        require(pins[f"{resistor}.1"] == pins[supply], f"Wrong rail on {resistor}")
        path(f"{resistor}.2 {led}.2")
        require(pins[f"{led}.1"] == pins["J1.2"], f"Check polarity or return on {led}")
    # IO5 now drives backlight PWM. Keep the four unused LCD data lines open.
    for pad in ("J2.13", "J3.12", "U22.6", "U22.7", "J9.7", "J9.8", "J9.9", "J9.10",
                "J2.4", "J3.3", "J1.3", "U3.3", "U21.1", "U12.13", "J15.6", "J16.4", "U17.4"):
        require(pad not in pins, f"Reserved pad {pad} connected")
    print(f"{len(nets)} connected nets, {len(checked)} distinct paths checked")


def run(*args):
    subprocess.run(args, check=True, cwd=HERE)


def check_paper(pdf, sheets, width, height):
    # Ask for every page so a single portrait or mixed-size sheet cannot slip through.
    info = subprocess.check_output(
        ["pdfinfo", "-f", "1", "-l", str(sheets), pdf], text=True
    )
    require(re.search(rf"^Pages:\s+{sheets}\s*$", info, re.M), f"Wrong page count in {pdf.name}")
    sizes = re.findall(r"^Page\s+\d+ size:\s+([\d.]+) x ([\d.]+) pts", info, re.M)
    rotations = re.findall(r"^Page\s+\d+ rot:\s+(-?\d+)", info, re.M)
    require(len(sizes) == sheets and rotations == ["0"] * sheets, f"Check orientation in {pdf.name}")
    for number, (w, h) in enumerate(sizes, 1):
        require((float(w), float(h)) == (width, height),
                f"{pdf.name} page {number} is {w} x {h} pts, expected {width} x {height}")
    print(f"{pdf.name} verified on {sheets} pages at {width / 72:g} x {height / 72:g} inches")


def check_copper(path):
    board = pcbnew.LoadBoard(str(path))
    pads = {}
    openings = []
    for footprint in board.GetFootprints():
        for pad in footprint.Pads():
            ref = f"{footprint.GetReference()}.{pad.GetNumber()}"
            pads[ref] = pad
            if pad.GetAttribute() in (pcbnew.PAD_ATTRIB_SMD, pcbnew.PAD_ATTRIB_CONN):
                box = pad.GetBoundingBox()
                openings.append((ref, box.GetX(), box.GetRight(), box.GetY(), box.GetBottom()))

    # Looking down on the board, LCD contact 1 enters the leftmost pad.
    for contact in range(1, 17):
        pad = pads[f"J9.{contact}"]
        target = (pcbnew.FromMM(70 + 75.5 + contact), pcbnew.FromMM(30 + 122.3))
        require(pad.IsOnLayer(pcbnew.F_Cu) and not pad.IsOnLayer(pcbnew.B_Cu) and tuple(pad.GetPosition()) == target,
                f"Check mating position of LCD contact {contact}")

    # Pin positions relative to the rear left of the carrier, viewed from above.
    # The SIPs have different pitches and pin 1 functions. Check every hole.
    for ref, x, y, dx, dy, drill, count in (
        ("U20", 94.68, 49.76, -2.54, 0, 1.40, 3),
        ("U21", 104.20, 55.05, 0, 1.70, 0.94, 5),
    ):
        for i in range(count):
            pad = pads[f"{ref}.{i + 1}"]
            target = (pcbnew.FromMM(round(70 + x + i * dx, 3)),
                      pcbnew.FromMM(round(30 + y + i * dy, 3)))
            require(tuple(pad.GetPosition()) == target
                    and tuple(pad.GetDrillSize()) == (pcbnew.FromMM(drill),) * 2,
                    f"Check {ref} pin {i + 1} against the module drawing")
    for ref in ("C2", "C59", "C60", "R87", "R88", "TP3", "TP8"):
        require(pads[f"{ref}.1"].GetParentFootprint().GetLayer() == pcbnew.B_Cu,
                f"Check underside placement of {ref}")
    print("Verified converter footprints and underside placement.")

    # DRC allows a via in a same-net pad. Reserve another 80 µm outside
    # each SMD pad's bounding box for mask registration and tenting.
    vias = 0
    tracks = []
    for item in board.GetTracks():
        if isinstance(item, pcbnew.PCB_VIA):
            vias += 1
            x, y = item.GetPosition()
            limit = item.GetDrillValue() / 2 + pcbnew.FromMM(0.08)
            for ref, left, right, top, bottom in openings:
                dx = max(left - x, x - right, 0)
                dy = max(top - y, y - bottom, 0)
                require(dx * dx + dy * dy >= limit * limit,
                        f"Via drill near {ref} at {x / 1e6:g}, {y / 1e6:g} mm")
        else:
            tracks.append(item)
    print(f"Checked {vias} via drills against {len(openings)} surface pads.")

    # Count routed length, so splitting a trace into segments cannot change the metric.
    project = json.loads(path.with_suffix(".kicad_pro").read_text())
    settings = project["net_settings"]
    require(project["board"]["design_settings"]["rules"]["min_clearance"] >= 0.15
            and all(c["clearance"] >= 0.20 for c in settings["classes"]),
            "Keep the 0.15 mm board floor and 0.20 mm net-class clearances")
    default = next(c for c in settings["classes"] if c["name"] == "Default")
    require(default["track_width"] == 0.35, "Check general signal routing width")
    supplies = {"GND", "V33_AO", "PICO_3V3"}
    supplies.update(rule["pattern"] for rule in settings["netclass_patterns"]
                    if rule["netclass"] in ("DC input", "Main power", "Low voltage"))
    signals = [t for t in tracks if t.GetNetname() not in supplies]
    total = sum(t.GetLength() for t in signals)
    nominal = pcbnew.FromMM(default["track_width"])
    wide = sum(t.GetLength() for t in signals if t.GetWidth() >= nominal)
    junctions = {}
    for track in signals:
        for end in (track.GetStart(), track.GetEnd()):
            key = (track.GetNetCode(), track.GetLayer(), tuple(end))
            junctions.setdefault(key, set()).add(track.GetWidth())
    changes = sum(len(widths) > 1 for widths in junctions.values())
    print(f"{wide / total:.1%} of {total / 1e6:.1f} mm of signal copper is at least 0.35 mm wide.")
    print(f"{changes} same-layer signal junctions change width.")

    # Check both sides, including supply taps and the LCD routes around RV1 and U22.
    crystal_pins = ("U7.34", "U7.35")
    crystal = {pads[pin].GetNetCode() for pin in crystal_pins}
    feeds = {pads[pin].GetNetCode() for pin in
             ("U20.3", "D3.1", "U21.4", "J13.1", "J11.1", "U17.5")}
    for track in tracks:
        if track.GetNetCode() in crystal:
            continue
        minimum = pcbnew.FromMM(0.50) if track.GetNetCode() in feeds else nominal
        require(track.GetWidth() >= minimum,
                f"Check {track.GetNetname()} at {tuple(track.GetStart())}, minimum {minimum / 1e6:g} mm")

    # Local layout budget including the optional load capacitor branch.
    for pin in crystal_pins:
        net = pads[pin].GetNetCode()
        legs = [t for t in board.GetTracks() if t.GetNetCode() == net]
        require(legs and all(not isinstance(t, pcbnew.PCB_VIA) and t.GetLayer() == pcbnew.F_Cu
                             for t in legs), f"Keep {pin} crystal routing on top without vias")
        length = sum(t.GetLength() for t in legs) / 1e6
        require(length <= 6, f"Check {pin} crystal routing length of {length:.3f} mm")
        print(f"{pin} to Y1 including load branch measures {length:.3f} mm.")

    # Check wide main paths separately from short switch pin necks and taps.
    for start, end, width in (("J1.1", "F1.1", 1.6), ("F1.2", "Q10.5", 1.25),
                              ("Q10.2", "Q11.2", 1.15), ("Q11.7", "U20.1", 1.25),
                              ("Q11.7", "U21.2", 1.3), ("U21.4", "C53.1", 1.3),
                              ("U20.3", "U2.1", 0.6), ("C53.1", "C42.1", 1.3),
                              ("C42.1", "U15.1", 0.55), ("U15.6", "J13.1", 0.55)):
        links = {}
        for track in tracks:
            if (track.GetLayer() == pcbnew.F_Cu and track.GetWidth() >= pcbnew.FromMM(width)
                    and track.GetNetCode() == pads[start].GetNetCode()):
                a, b = tuple(track.GetStart()), tuple(track.GetEnd())
                links.setdefault(a, set()).add(b)
                links.setdefault(b, set()).add(a)
        seen = set()
        pending = [tuple(pads[start].GetPosition())]
        while pending:
            point = pending.pop()
            if point not in seen:
                seen.add(point)
                pending.extend(links.get(point, ()))
        require(tuple(pads[end].GetPosition()) in seen,
                f"Check {width} mm minimum front copper between {start} and {end}")
    print("Verified protected input, system and USB track widths.")


def check_board(temp):
    board = "BaudGuard.kicad_pcb"
    report = temp / "drc.json"
    run("kicad-cli", "pcb", "drc", "--schematic-parity", "--all-track-errors",
        "--severity-all", "--format", "json",
        "-o", report, board)
    drc = json.loads(report.read_text(encoding="utf-8"))
    issues = drc["violations"] + drc["schematic_parity"] + drc["unconnected_items"]
    if issues:
        raise SystemExit(json.dumps(issues, indent=2))
    print("PCB routing, placement and schematic parity passed.")

    check_copper(HERE / board)
    positions = temp / "positions.csv"
    run("kicad-cli", "pcb", "export", "pos", "--format", "csv", "--units", "mm",
        "-o", positions, board)
    with positions.open(encoding="utf-8") as source:
        locations = {row["Ref"]: row for row in csv.DictReader(source)}

    # KiCad's position export has positive Y up. Measure from the rear left
    # corner of the carrier in the top view, then mirror for the rear view.
    def anchor(ref, angle=0):
        row = locations[ref]
        require(row["Side"] == "top" and float(row["Rot"]) == angle, f"Check {ref} orientation")
        return round(float(row["PosX"]) - 70, 3), round(-float(row["PosY"]) - 30, 3)

    require(anchor("J15") == (90.34, 6.4) and anchor("J16") == (110.66, 6.4),
            "Check direct WIZ850io rows and rear jack alignment")
    rear = [anchor("J1", 180)[0], 100.5]
    require(anchor("J1", 180)[1] == 11.15, "Check DC jack projection")
    for ref in ("J5", "J6", "J7", "J8"):
        x, y = anchor(ref)
        require(y == 5.06, f"Check {ref} setback")
        rear.append(x + 3.56)  # RJHSE5380 pin 1 to jack center
    # Measure from the left edge of the loose 146 mm end panel as viewed outside.
    require([round(73 + 70.25 - x, 2) for x in rear] == [12.75, 42.75, 65.25, 85.5, 105.75, 133.15],
            "Rear jack centers no longer match the 1598BB panel drawing")
    require(anchor("J2") == (46.61, 48.72) and anchor("J3") == (64.39, 48.72),
            "Check Walter socket position above SIM window")
    require(anchor("J10") == (106.86, 95.37) and anchor("J11") == (124.64, 95.37)
            and anchor("J14", 90) == (113.21, 143.63), "Check rear-facing Pico 2 and DEBUG")
    require(anchor("J13", 180) == (133.54, 70) and anchor("U15") == (105, 78.5),
            "Check J13 cable direction and hub switch position beside the OTG plug")
    require(anchor("J9") == (84, 124.1), "Check LCD flex socket orientation and position")
    pico_x = (anchor("J10")[0] + anchor("J11")[0]) / 2
    for ref, x, y in (("C49", 176.15, 38.25), ("C50", 176.65, 41.20)):
        cap = locations[ref]
        require(cap["Side"] == "bottom" and abs(float(cap["PosX"])) == x
                and abs(float(cap["PosY"])) == y, f"Check underside bypass at {ref}")
    check_case(board, temp, pico_x)


def check_case(board, temp, pico_x):
    # The two side slots clear the shell screws. Only the four smaller PCB
    # screws should appear as 3.51 mm hits in the non-plated drill file.
    run("kicad-cli", "pcb", "export", "drill", "--excellon-separate-th",
        "--excellon-units", "mm", "-o", str(temp) + "/", board)
    drill = (temp / "BaudGuard-NPTH.drl").read_text(encoding="utf-8")
    tool = re.search(r"^(T\d+)C3\.510*$", drill, re.M)
    require(tool, "Missing 3.51 mm non-plated PCB mounting drill")
    hits = []
    active = None
    for line in drill.splitlines():
        if re.fullmatch(r"T\d+", line):
            active = line
        hit = re.fullmatch(r"X([\d.]+)Y-([\d.]+)", line)
        if active == tool[1] and hit:
            hits.append((round(float(hit[1]) - 70, 3), round(float(hit[2]) - 30, 3)))
    require(sorted(hits) == [(x, y) for x in (23.05, 117.45) for y in (11.18, 155.82)],
            f"Unexpected 1598BB mounting hole positions {hits}")

    source = (HERE / board).read_text(encoding="utf-8")
    segments = re.findall(r"\n\t\(segment\n(.*?)\n\t\)", source, re.S)
    require(segments and all(re.search(r'\(layer "[FB]\.Cu"\)', item) for item in segments),
            "Signal or power track on an inner plane")
    print(f"{len(segments)} outer-layer tracks. Rear bypass positions verified.")
    # KiCad checks components against these rule areas. Also catch a missing
    # or displaced area, which would otherwise quietly disable that check.
    zones = re.split(r"\n\s*\(zone\s+", source)[1:]
    for net, layer in (("GND", "In1.Cu"), ("V33_AO", "In2.Cu")):
        require(any(f'(net_name "{net}")' in zone and f'(layer "{layer}")' in zone
                    and "(filled_polygon" in zone for zone in zones),
                f"Missing filled {net} plane on {layer}")
    for name in ("Walter RF and SIM", *(f"H{i} screw and boss" for i in range(1, 5))):
        area = next((zone for zone in zones if f'(name "{name}")' in zone), "")
        require(all(f"({feature} not_allowed)" in area
                    for feature in ("tracks", "vias", "copperpour")),
                f"Missing copper keepout for {name}")

    for name, extent in {
        "LCD flex and latch": (75, 131.25, 92.8, 146.99),
        "Y1 quiet area": (29.05, 40.2, 42.05, 43.8),
        "Y1 capacitors": (29.1, 38.05, 32.95, 45.95),
        "M8 hub gland": (112.3, 0, 125.2, 5.1),
        "Pico OTG plug and bending space": (109, 15.7, 122.5, 93),
        "Rear hub 5V lead": (116, 15.7, 136, 63),
    }.items():
        zone = next((z for z in zones if f'(name "{name}")' in z), "")
        if name.startswith("Y1"):
            require('(layer "B.Cu")' in zone and "(tracks not_allowed)" in zone,
                    f"Check bottom trace keepout for {name}")
        else:
            require('"F.Cu"' in zone and "(footprints not_allowed)" in zone,
                    f"Missing front footprint keepout for {name}")
        coords = re.findall(r"\(xy ([\d.]+) ([\d.]+)\)", zone.split("(polygon")[-1])
        require(coords, f"Missing boundary for {name}")
        xs, ys = zip(*[(round(float(x) - 70, 3), round(float(y) - 30, 3)) for x, y in coords])
        require((min(xs), min(ys), max(xs), max(ys)) == extent, f"Check keepout for {name}")
        if name == "M8 hub gland":
            # The wide nut ends at Y 3.4. Only the M8 thread projects past 4.2.
            require(set(zip(xs, ys)) == {(x, y) for y, ends in (
                (0, (112.3, 125.2)), (4.2, (112.3, 114.25, 123.25, 125.2)),
                (5.1, (114.25, 123.25))) for x in ends}, "Check M8 nut and thread clearance")
            center = (min(xs) + max(xs)) / 2
            require(143.25 - center == 24.50 and min(xs) > 112 and max(xs) < 126,
                    "Gland must fit between WIZ850io and J1")
        if name == "Pico OTG plug and bending space":
            require((min(xs) + max(xs)) / 2 == pico_x, "Align boot with Pico USB")

    # Sample the KiCad 9 profile. DRC checks closed contours and copper clearance.
    points = set()
    for item in re.findall(r"\(gr_(?:arc|line)\s+.*?\(layer [^)]*\)", source, re.S):
        if '(layer "Edge.Cuts")' in item:
            for x, y in re.findall(r"\((?:start|mid|end) ([\d.]+) ([\d.]+)\)", item):
                points.add((round(float(x) - 70, 3), round(float(y) - 30, 3)))
    profile = {
        "corners": [(0, 0), (140.5, 0), (0, 160.5), (140.5, 160.5)],
        "post slots": [(x, y) for x in (4.495, 136.005) for y in (77, 90)]
                      + [(10.995, 83.5), (129.505, 83.5)],
        "SIM": [(x, y) for x in (41.5, 69.5) for y in (86, 114)]
               + [(x, y) for x in (43.5, 67.5) for y in (84, 116)],
        # R2 shoulders and tip. Walter's holder is 0.50 mm toward J3.
        "SIM extension": [(49, 84), (50.414, 83.414), (51, 82), (51, 80),
                          (51.586, 78.586), (53, 78), (59, 78), (60.414, 78.586),
                          (61, 80), (61, 82), (61.586, 83.414), (63, 84)],
        "LCD": [(56, 160.5), (56, 149), (58, 147), (110, 147), (112, 149), (112, 160.5)],
    }
    for feature, expected in profile.items():
        require(points.issuperset(expected), f"Check {feature} on Edge.Cuts")
    print("1598BBBK profile, four non-plated mounting holes and panel alignment passed.")


def plot_routing(temp):
    # Keep the title and scale in the margin, outside the 1:1 copper image.
    layers = [("F.Cu", "Front tracks"), ("In1.Cu", "Ground plane"),
              ("In2.Cu", "3.3 V always on"), ("B.Cu", "Back tracks")]
    pages = []
    for index, (layer, label) in enumerate(layers, 1):
        page = temp / f"copper-{index}.pdf"
        run("kicad-cli", "pcb", "export", "pdf", "--mode-single", "--include-border-title",
            "--drawing-sheet", "route-review.kicad_wks", "-D", f"PCB_LAYER={index:02}  /  {layer}",
            "-D", f"PCB_FUNCTION={label}", "-l", f"{layer},Edge.Cuts",
            "-o", page, "BaudGuard.kicad_pcb")
        pages.append(page)
    routing = HERE / "BaudGuard-routing.pdf"
    run("pdfunite", *pages, routing)
    check_paper(routing, 4, 792, 612)


def plot_layout(temp):
    # Give the front silk enough contrast on white without changing the editor theme.
    colors = temp / "9.0/colors"
    colors.mkdir(parents=True, exist_ok=True)
    theme = {
        "meta": {"name": "baudguard", "version": 5},
        "board": {"copper": {"f": "rgb(210,57,54)", "b": "rgb(31,109,193)"},
                  "f_silks": "rgb(22,44,67)", "edge_cuts": "rgb(17,34,60)"},
    }
    (colors / "baudguard.json").write_text(json.dumps(theme), encoding="utf-8")

    def plot(filename, layers):
        pdf = temp / filename
        subprocess.run(["kicad-cli", "pcb", "export", "pdf", "--mode-single", "--theme", "baudguard",
                        "-l", layers, "-o", pdf, "BaudGuard.kicad_pcb"],
                       check=True, cwd=HERE, env={**os.environ, "KICAD_CONFIG_HOME": str(temp)})
        return pdf

    pdf = plot("layout.pdf", "B.Cu,F.Cu,F.Silkscreen,Edge.Cuts")
    # A15 starts at (70, 30) mm. Include a 6 mm margin at 15 pixels per mm.
    run("pdftocairo", "-png", "-singlefile", "-r", "381", "-x", "960", "-y", "360",
        "-W", "2288", "-H", "2588", pdf, HERE.parent / "docs/images/pcb-a15-layout")
    # Detail of the SIM extension between J2 and J3, 18 px/mm.
    run("pdftocairo", "-png", "-singlefile", "-r", "457.2", "-x", "1872", "-y", "1710",
        "-W", "774", "-H", "504", pdf, HERE.parent / "docs/images/pcb-a15-sim")
    # Show the crystal pair and the entire flex approach on the component side.
    top = plot("details.pdf", "F.Cu,F.Silkscreen,Edge.Cuts")
    for name, scale, x, y, width, height in (
        ("crystal", 35, 17, 35, 27, 16),
        ("lcd", 25, 65, 118, 40, 30),
    ):
        run("pdftocairo", "-png", "-singlefile", "-r", str(25.4 * scale),
            "-x", str((70 + x) * scale), "-y", str((30 + y) * scale),
            "-W", str(width * scale), "-H", str(height * scale),
            top, HERE.parent / f"docs/images/pcb-a15-{name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--render", action="store_true", help="refresh both US paper sizes and sheet previews")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        report = Path(temp) / "erc.txt"
        netlist = Path(temp) / "bom.xml"
        try:
            run("kicad-cli", "sch", "erc", "--severity-all", "--exit-code-violations",
                "-o", report, SCHEMATIC)
        finally:
            if report.exists():
                print(report.read_text(encoding="utf-8"))
        run("kicad-cli", "sch", "export", "netlist", "--format", "kicadxml",
            "-o", netlist, SCHEMATIC)
        design = ET.parse(netlist)
        sheets = len(design.findall("design/sheet"))
        require(sheets == 11, "Expected eleven sheets")
        check_connections(design)
        check_bom(design)
        check_board(Path(temp))
        check_paper(HERE.parent / "docs/BaudGuard-A15-fit.pdf", 3, 792, 612)
        if args.render:
            placement = HERE / "BaudGuard-placement.pdf"
            views = []
            for side in ("F", "B"):
                view = Path(temp) / f"placement-{side}.pdf"
                options = ["--mirror"] if side == "B" else []
                layers = ("B.Fab,B.Silkscreen" if side == "B" else "F.Fab,User.Drawings,User.Comments")
                run("kicad-cli", "pcb", "export", "pdf", "--black-and-white", "--exclude-value",
                    *options, "-l", f"{layers},Edge.Cuts", "-o", view,
                    "BaudGuard.kicad_pcb")
                views.append(view)
            run("pdfunite", *views, placement)
            check_paper(placement, 2, 792, 612)
            plot_routing(Path(temp))
            plot_layout(Path(temp))
            pdf = HERE / "BaudGuard.pdf"
            run("kicad-cli", "sch", "export", "pdf", "-o", pdf, SCHEMATIC)
            check_paper(pdf, sheets, 1224, 792)  # ANSI B landscape, 72 points per inch.
            letter = HERE / "BaudGuard-Letter.pdf"
            run("pdftocairo", "-pdf", "-paper", "letter", pdf, letter)
            check_paper(letter, sheets, 792, 612)
            # Poppler zero-pads the entire series starting at ten pages.
            run("pdftoppm", "-scale-to", "2800", "-png", pdf, Path(temp) / "sheet")
            for number in range(1, sheets + 1):
                page = Path(temp) / f"sheet-{number:0{len(str(sheets))}d}.png"
                (HERE.parent / f"docs/images/sheet-{number}.png").write_bytes(page.read_bytes())


if __name__ == "__main__":
    main()
