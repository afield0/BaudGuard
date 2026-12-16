"""Render the A15 carrier with KiCad 9. Never save over the layout."""

import argparse
import math
import os
from pathlib import Path
import subprocess
import tempfile

import pcbnew

HERE = Path(__file__).resolve().parent
OUT = HERE.parent / "docs/images"
DARK = (.095, .10, .12)
METAL = (.72, .73, .72)


def solid(center, size, color=DARK, sides=4, horizontal=False):
    """Simple VRML preview blocks for packages absent from Debian's KiCad 9 models."""
    x, y, z = center
    w, d, h = size
    ring = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    if sides > 4:
        ring = [(math.cos(i * math.tau / sides), math.sin(i * math.tau / sides))
                for i in range(sides)]
    points = []
    for end in (-1, 1):
        for u, v in ring:
            dy, dz = (-end, v) if horizontal else (v, end)
            xyz = (x + w * u / 2, y + d * dy / 2, z + h * dz / 2)
            points.append(" ".join(f"{c / 2.54:.5f}" for c in xyz))
    faces = [range(sides - 1, -1, -1), range(sides, 2 * sides)]
    for i in range(sides):
        j = (i + 1) % sides
        faces.append((i, j, j + sides, i + sides))
    indices = ", ".join(" ".join(map(str, face)) + " -1" for face in faces)
    rgb = " ".join(map(str, color))
    return f"""Shape {{
  appearance Appearance {{ material Material {{ diffuseColor {rgb} }} }}
  geometry IndexedFaceSet {{
    coord Coordinate {{ point [ {", ".join(points)} ] }}
    coordIndex [ {indices} ]
  }}
}}
"""


def ic(width, length, height, pitch, pins):
    shapes = solid((0, 0, height / 2 + .1), (width, length, height))
    for i in range(pins // 2):
        y = ((pins // 2 - 1) / 2 - i) * pitch
        for sign in (-1, 1):
            x = sign * (width / 2 + .38 * pitch)
            shapes += solid((x, y, .2), (pitch, pitch * .34, .36), METAL)
    return shapes


def previews():
    # Local model axes. Dimensions in mm. These are visual aids only.
    jack = solid((0, -6.5, 5.5), (9, 14.4, 11))
    jack += solid((0, -13.72, 6), (6.5, .15, 6.5), METAL, 32, True)
    jack += solid((0, -13.83, 6), (5.5, .1, 5.5), (.02, .02, .02), 32, True)
    jack += solid((0, -13.91, 6), (2, .1, 2), METAL, 24, True)
    terminal = solid((2.54, .2, 5), (10.16, 10.2, 10), (.08, .43, .29))
    for x in (0, 5.08):
        terminal += solid((x, -4.92, 4), (3.6, .2, 4.1))
        terminal += solid((x, 0, 10), (3.6, 3.6, .25), METAL, 24)
        terminal += solid((x, 0, 10.14), (2.9, .52, .05))
    # Upright 3 A module. Origin at the square control pin, dimensions in mm.
    sip = solid((3.4, -1.3, 8.75), (10.4, 1.3, 16.5), (.04, .25, .17))
    sip += solid((3.4, 1.08, 11), (8.6, 3.7, 8.6), (.2, .22, .24))
    sip += solid((3.4, 2.95, 11), (6.7, .08, 6.7), (.28, .29, .3), 24, True)
    for i in range(5):
        sip += solid((1.7*i, 0, 1), (.75, .75, 6), METAL, 12)
    bulk = solid((1.75, 0, 5.9), (8, 8, 11.6), (.05, .12, .16), 32)
    bulk += solid((1.75, 0, 11.72), (7.3, 7.3, .1), METAL, 32)
    bulk += solid((1.75, 0, 11.8), (6.2, .16, .07))
    bulk += solid((1.75, 0, 11.8), (.16, 6.2, .07))
    for x in (0, 3.5):
        bulk += solid((x, 0, -.8), (.6, .6, 2.3), METAL, 10)
    # Top-side bottom-contact ZIF and top-adjust contrast trimmer.
    zif = solid((0, -1.9, 1.28), (21.87, 5.4, 2.56), (.85, .81, .72))
    zif += solid((0, -4.75, 1.05), (23.92, 1.7, 1.55))
    for i in range(16):
        zif += solid((i - 7.5, 1.8, .14), (.36, 2.4, .27), METAL)
    pot = solid((0, 0, 1.05), (4.8, 4.8, 2.1), (.09, .27, .54))
    pot += solid((0, 0, 2.36), (3.7, 3.7, .55), (.85, .81, .72), 32)
    pot += solid((0, 0, 2.65), (2.75, .46, .04))
    return {"J9": zif, "RV1": pot, "U20": solid((-2.36, -2.54, 5), (8.5, 14.9, 10)), "U21": sip,
            "C53": bulk, "C54": bulk, "J1": jack, "J13": terminal,
            "F1": solid((0, 0, .45), (3.2, 1.6, .8), (.81, .76, .6)),
            "U1": ic(1.6, 2.9, .9, .65, 8), "U6": ic(7.5, 12.8, 2.3, 1.27, 20),
            "U3": ic(1.6, 2.9, .9, .65, 8)}


def boards(temp):
    board = pcbnew.LoadBoard(str(HERE / "BaudGuard.kicad_pcb"))
    parts = previews()
    for fp in board.GetFootprints():
        ref = fp.GetReference()
        if fp.IsDNP():
            fp.Models().clear()
        elif ref in parts:
            path = temp / f"{ref}.wrl"
            path.write_text("#VRML V2.0 utf8\n" + parts[ref], encoding="ascii")
            model = pcbnew.FP_3DMODEL()
            model.m_Filename = str(path)
            fp.Models().clear()
            fp.Models().push_back(model)
        elif ref in {"J5", "J6", "J7", "J8"}:
            model = fp.Models()[0]
            model.m_Filename = str(model.m_Filename).replace("RJHSE5380", "RJHSE538X")
    pcbnew.SaveBoard(str(temp / "carrier.kicad_pcb"), board)
    for fp in board.GetFootprints():
        fp.Models().clear()
    pcbnew.SaveBoard(str(temp / "bare.kicad_pcb"), board)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--preview", action="store_true", help="small draft PNGs in the current directory")
    parser.add_argument("--view", choices=("carrier", "top", "bottom"), help="render one view")
    args = parser.parse_args()
    cache = Path.home() / ".cache/baudguard-kicad/3dmodels"
    if cache.is_dir():
        os.environ.setdefault("KICAD9_3DMODEL_DIR", str(cache))
    with tempfile.TemporaryDirectory() as folder:
        temp = Path(folder)
        boards(temp)
        for view in ([args.view] if args.view else ("carrier", "top", "bottom")):
            angle = view == "carrier"
            width, height = (1960, 1500) if angle else (2100, 2460)
            if args.preview:
                width, height = width * 2 // 5, height * 2 // 5
            image = (Path.cwd() if args.preview else OUT) / f"pcb-a15-{view}.png"
            source = temp / ("carrier.kicad_pcb" if angle else "bare.kicad_pcb")
            subprocess.run(["kicad-cli", "pcb", "render", "--background", "opaque",
                            "--quality", "basic",
                            "--width", str(width), "--height", str(height),
                            *(["--floor"] if angle and not args.preview else []),
                            "--side", "bottom" if view == "bottom" else "top",
                            "--rotate", "318,0,152" if angle else "0,0,0",
                            "--zoom", ".85" if angle else ".93",
                            "-o", image, source], check=True)


if __name__ == "__main__":
    main()
