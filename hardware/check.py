"""Check the A1 KiCad design and price sheet. Optionally plot the README images."""

import argparse
import csv
from collections import Counter
from decimal import Decimal
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET

HERE = Path(__file__).resolve().parent
SCHEMATIC = "BaudGuard.kicad_sch"


def require(test, message):
    if not test:
        raise SystemExit(message)


def check_bom(design):
    parts = {part.get("ref"): part for part in design.findall("components/comp")}
    seen = set()
    costs = Counter()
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
            if group not in ("Carrier", "PCB features", "DNP"):
                require(not refs, f"Unexpected board references for {part}")
                continue
            require(len(refs) == qty, f"Check quantity for {part}")
            values = {}
            for ref in refs:
                require(ref not in seen and ref in parts, f"Duplicate or unknown {ref}")
                seen.add(ref)
                component = parts[ref]
                values[component.findtext("value")] = None
                actual = component.findtext("footprint")
                require(actual == row["Footprint or connection"], f"Footprint changed on {ref}")
                dnp = component.find("property[@name='dnp']") is not None
                require(dnp == (group == "DNP"), f"Population changed on {ref}")
            require(" / ".join(values) == row["Schematic values"], f"Check values for {refs}")
    require(seen == parts.keys(), f"Missing references {parts.keys() - seen}")
    print(f"{len(seen)} schematic references accounted for")
    total = Decimal(0)
    for name in ("Carrier", "Modules", "Fabrication", "Shelf case", "Supply", "Rack option"):
        require(name in costs, f"Missing {name}")
        total += costs[name]
        print(f"{name:14}  ${costs.pop(name):>7.2f}     cumulative ${total:.2f}")
    require(set(costs) == {"DNP", "PCB features"} and not costs["PCB features"],
            "Unaccounted cost group or priced test pad")


def check_connections(design):
    # Use physical pad numbers from the parts, independent of KiCad's net naming.
    pins = {}
    nets = set()
    for net in design.findall("nets/net"):
        name = net.get("name")
        if name.startswith("unconnected-"):
            continue
        nodes = net.findall("node")
        require(len(nodes) >= 2, f"Single-pin net {name}")
        nets.add(name)
        for node in nodes:
            pins[f"{node.get('ref')}.{node.get('pin')}"] = name

    checked = set()

    def path(contacts):
        names = {pins.get(contact) for contact in contacts.split()}
        require(None not in names and len(names) == 1, f"Open or crossed path {contacts}")
        name = names.pop()
        require(name not in checked, f"Short between expected paths at {contacts}")
        checked.add(name)

    for contacts in (
        "J1.1 F1.1", "F1.2 D1.2", "D1.1 D2.1 U3.1",
        "J1.2 U3.2 J3.2 U7.15 U7.29 U7.43 J4.3 J9.1 Q1.2",
        "U3.3 U2.1 U4.2 TP8.1", "U4.3 U1.8 U1.5 U7.14 U7.28 U7.42 U8.8 U9.16 U10.16 J4.1 TP5.1",
        "J2.8 U1.6 TP1.1", "U1.7 U2.3 TP2.1", "U2.5 U2.6 D3.2 TP3.1",
        "D3.1 U5.2 J3.1 R4.1 TP4.1", "U5.3 U6.20 U11.8 J9.2 TP6.1",
        "U1.2 C8.1 C9.1 JP1.1", "U1.3 C10.1", "U1.1 SW1.1", "U2.4 C12.1",
        "J2.5 U6.2", "J2.6 U6.4", "J2.7 U6.12", "J3.4 U6.6", "J3.10 U6.1",
        "U6.18 U7.2", "U6.16 U7.48", "U6.8 U7.1", "U6.14 U7.3",
        "J3.11 Q1.3", "U7.20 R20.1", "R20.2 Q1.1",
        "J3.9 U6.19", "J3.8 U6.11", "U6.9 R19.1", "U6.13 R19.2 U7.41 J4.2", "U6.7 J3.7",
        "U7.16 U8.5", "U7.17 U8.2", "U7.18 U8.6", "U7.19 U8.1",
        "U11.1 J9.4 J3.6", "U11.2 J9.3 J3.5", "J3.12 SW2.1", "J2.14 R5.2 R6.1",
    ):
        path(contacts)
    for index, (tx, rx) in enumerate(((44, 45), (10, 11), (38, 39), (4, 5))):
        driver = f"U{9 + index // 2}"
        jack = f"J{5 + index}"
        ti, ro, to, ri = ((11, 12, 14, 13), (10, 9, 7, 8))[index % 2]
        path(f"U7.{tx} {driver}.{ti} R{26 + index}.2")
        path(f"U7.{rx} {driver}.{ro}")
        path(f"{driver}.{to} {jack}.6 D{4 + index * 2}.1")
        path(f"{driver}.{ri} {jack}.3 D{5 + index * 2}.1")
        path(f"J2.{index + 9} R{index + 32}.1")
        for pad in ("4", "5", "SH"):
            require(pins[f"{jack}.{pad}"] == pins["J1.2"], f"Check {jack} return")
        for pad in (1, 2, 7, 8):
            require(f"{jack}.{pad}" not in pins, f"Unexpected {jack} connection")
    # Compare the branches with the rail pads, independent of any net labels.
    rail_pads = ("D1.1", "TP8.1", "TP5.1", "TP3.1", "TP4.1", "TP6.1")
    for offset, supply in enumerate(rail_pads):
        resistor, led = f"R{39 + offset}", f"D{18 + offset}"
        require(pins[f"{resistor}.1"] == pins[supply], f"Wrong rail on {resistor}")
        path(f"{resistor}.2 {led}.2")
        require(pins[f"{led}.1"] == pins["J1.2"], f"Check polarity or return on {led}")
    for pad in ("J2.4", "J3.3", "J1.3"):
        require(pad not in pins, f"Reserved pad {pad} connected")
    print(f"{len(nets)} connected nets, {len(checked)} distinct paths checked")


def run(*args):
    subprocess.run(args, check=True, cwd=HERE)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--render", action="store_true", help="refresh PDF and seven PNGs")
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
        require(len(design.findall("design/sheet")) == 7, "Expected seven sheets")
        check_connections(design)
        check_bom(design)
        if args.render:
            pdf = HERE / "BaudGuard.pdf"
            run("kicad-cli", "sch", "export", "pdf", "-o", pdf, SCHEMATIC)
            run("pdftoppm", "-scale-to", "2800", "-png", pdf, HERE.parent / "docs/images/sheet")


if __name__ == "__main__":
    main()
