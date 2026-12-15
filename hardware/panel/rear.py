"""Make the A14 rear insert and left-end fit coupon. Dimensions are in mm.

Use the view from outside, with X from the left, Y above the lower edge and
Z into the box. Print with the outside face on the bed. The cradle is a
trial fit for an unflanged Micro-B to USB-A female OTG adapter.
"""

from pathlib import Path
import math
import struct

from manifold3d import Error, Manifold
import numpy as np

HERE = Path(__file__).resolve().parent
WIDTH, HEIGHT, THICK = 146.0, 29.0, 1.65
GLAND = (24.50, 14.25)
HOLE, LAND = 8.30, 1.25
USB = (10.35, 23.05)
# Measure the head including its taper, stopping at the narrower cable boot.
HEAD_WIDTH, HEAD_HEIGHT, HEAD_DEPTH = 16.4, 9.0, 22.0
SEAT, PLAY = 0.75, 0.20
STOP = THICK + HEAD_DEPTH + PLAY  # Leave room to drop in, then fit the shim.
SERIAL = (65.25, 85.50, 105.75, 133.15)
ETH, DC = (42.75, 17.30), (12.75, 12.85)


def block(x0, x1, y0, y1, z0, z1):
    return Manifold.cube((x1 - x0, y1 - y0, z1 - z0)).translate((x0, y0, z0))


def rect(center, w, h, z0=-1, z1=4):
    x, y = center
    return block(x - w / 2, x + w / 2, y - h / 2, y + h / 2, z0, z1)


def round_part(center, diameter, z0, z1, sides=96, angle=0):
    return (Manifold.cylinder(z1-z0, diameter/2, circular_segments=sides)
            .rotate((0, 0, angle)).translate((*center, z0)))


def rear_panel(usb=True, ethernet=True):
    panel = block(0, WIDTH, 0, HEIGHT, 0, THICK)
    # PJ-102AH is asymmetric. Axis is 6.5 above the base of its 11 mm face.
    panel -= rect((DC[0], DC[1]-1), 9.70, 11.70)
    for x in SERIAL:
        panel -= rect((x, 13.08), 17.30, 14.30)
    if ethernet:
        panel -= rect(ETH, 17.30, 14.30)
    if not usb:
        return panel

    # Recess the inside only. The seal sits on the flat outside face.
    panel -= round_part(GLAND, HOLE, -1, 3)
    panel -= round_part(GLAND, 12.9 / math.cos(math.pi/6), LAND, 3, 6, 30)
    x, y = USB
    left, right = x - HEAD_WIDTH/2 - PLAY, x + HEAD_WIDTH/2 + PLAY
    floor = y - HEAD_HEIGHT/2 - PLAY
    panel -= rect(USB, 14.8, 7.6)
    panel -= rect(USB, HEAD_WIDTH + 2*PLAY, HEAD_HEIGHT + 2*PLAY, SEAT, 3)

    # Print a top-loading socket seat. Keep the panel groove, J1 and the
    # gland nut clear. The short lands support the shoulders on insertion.
    panel += block(2.1, 6.9, 12.0, floor, THICK, STOP + 2)
    panel += block(left-1.1, 2.6, floor-1.5, floor, 4.5, STOP+2)
    panel += block(left-1.1, left, floor-1.5, 27.6, 4.5, STOP+2)
    panel += block(right, right+1.5, 22.3, 27.5, THICK, STOP+2)
    panel += block(right, right+1.5, floor-1.5, 22.5, 7.0, STOP+2)
    panel += block(left, right, floor-1.5, floor, 16.5, STOP+2)
    # The stop has an open slot for the narrower strain relief.
    panel += block(left, x-4.6, floor, 27.0, STOP, STOP+2)
    panel += block(x+4.6, right, floor, 27.0, STOP, STOP+2)
    return panel


def shim():
    # Slots over the boot between the overmold and the stop after insertion.
    # Keep a printable 1.2 mm bridge above the boot.
    return block(0, 16, 0, 10.2, 0, 1) - block(3.4, 12.6, -1, 9, -1, 2)


def clearance(panel, part, name):
    if (panel ^ part).volume() > 1e-5:
        raise ValueError(f"Interference at {name}")


def verify(panel):
    # Nut flats parallel to the sides of the 14 mm channel. Leave the thread
    # at full length even with the outside sealing washer compressed.
    nut = round_part(GLAND, 12.6 / math.cos(math.pi/6), LAND, LAND+4.7, 6, 30)
    thread = round_part(GLAND, 8, -1, 7.5)
    cap = round_part(GLAND, 12/math.cos(math.pi/6), -22, -1.5, 6, 30)
    gland = nut + thread + cap + round_part(GLAND, 13, -1.5, 0)
    head = rect(USB, HEAD_WIDTH, HEAD_HEIGHT, SEAT, SEAT + HEAD_DEPTH)
    jack = rect((DC[0], DC[1]-1), 9, 11, 0, 14.4)
    pcb = block(2.75, 143.25, 4.75, 6.35, 2.55, 163.05)
    wiz = block(31.25, 54.25, 6.35, 26.10, 2.55, 27.55)
    cable = round_part(USB, 8, STOP-.25, STOP+7)
    for name, item in (("gland", gland), ("socket", head), ("USB boot", cable),
                       ("barrel jack", jack), ("board", pcb), ("Ethernet", wiz)):
        clearance(panel, item, name)
    spacer = shim().translate((USB[0]-8, USB[1]-4.5, STOP-1))
    for item in (head, cable, panel):
        clearance(spacer, item, "socket shim")
    # Drop the adapter behind the lip and then slide it toward the opening.
    drop = rect((USB[0], USB[1]+6), HEAD_WIDTH, HEAD_HEIGHT+12, THICK, STOP-PLAY)
    clearance(panel, drop, "socket installation")
    clearance(gland, drop, "socket against the locknut")
    # Check simultaneous insertion with trial external plug boots.
    dc_plug = round_part(DC, 10, -25, 0)
    usb_plug = rect(USB, 16.4, 9, -25, 0)
    clearance(dc_plug, usb_plug, "external plug boots")
    window = block(1.75, WIDTH-1.75, 1.2, HEIGHT-1.2, -25, 0)
    if (usb_plug - window).volume() > 1e-5:
        raise ValueError("USB boot fouls the case bezel")
    clearance(spacer, block(0, 55, 29.5, 35, 5, 50), "shim against lid")
    for item in (jack, pcb, wiz, head, dc_plug, usb_plug):
        clearance(gland, item, "gland or 9 V plug")
    clearance(head, jack, "USB above J1")
    # Y is the panel height here. The H2 lid boss is above the DC wire.
    clearance(panel, rect((25.8, 26.875), 8, 5.25, 9.73, 17.73), "H2 lid boss")
    clearance(panel, rect((25.8, 7.85), 8.6, 3, 9.43, 18.03), "H2 screw")
    if not (6.35 + 3 < GLAND[1]-2 and GLAND[1]+2 < 6.35 + 17.90):
        raise ValueError("H2 cable clearance")
    if not (LAND <= 1.5 and LAND+4.7+1.5 <= 7.5):
        raise ValueError("Insufficient thread for washer and nut")


def save(solid, filename):
    if solid.status() != Error.NoError or len(solid.decompose()) != 1:
        raise ValueError(f"Invalid solid for {filename}")
    mesh = solid.to_mesh()
    points = mesh.vert_properties[:, :3][mesh.tri_verts]
    normals = np.cross(points[:, 1]-points[:, 0], points[:, 2]-points[:, 0])
    lengths = np.linalg.norm(normals, axis=1)
    if np.any(lengths == 0):
        raise ValueError(f"Collapsed triangle in {filename}")
    with (HERE / filename).open("wb") as out:
        out.write(struct.pack("<80sI", b"BaudGuard A14 fit prototype, mm", len(points)))
        for normal, triangle in zip(normals / lengths[:, None], points):
            out.write(struct.pack("<12fH", *normal, *triangle.flat, 0))
    print(f"{filename}   {len(points)} triangles   {solid.volume()/1000:.2f} cm3")


if __name__ == "__main__":
    panel = rear_panel()
    verify(panel)
    save(panel, "rear-A14.stl")
    save(shim(), "usb-shim.stl")
    save(panel ^ block(0, 55, 0, 29, -1, 60), "rear-A14-test.stl")
