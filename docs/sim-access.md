# Changing the SIM through the base

**A bottom hatch is plausible with a routed carrier opening and a socketed Walter.** The critical dimension is the space to grip the card and slide it parallel to the module. The card cannot drop straight out through a hole directly under the holder.

![Proposed carrier opening and card travel in plan and side views](images/sim-access.svg)

## What Walter provides

The [Walter mechanical drawing, Figure 5 and Table 4](https://quickspot.io/datasheet/walter_datasheet.pdf#page=10) places the nano-SIM holder on the underside near the module's antenna end. It is 40.20 mm from the USB-C end and offset 0.50 mm toward the pin 28 row. Use the USB end as Y = 0, with Y increasing toward the antenna. The sketch looks down through the module. Mirror the template as needed when working from the bottom of the case.

[Section 6.2](https://quickspot.io/datasheet/walter_datasheet.pdf#page=11) specifies a push-pull holder. Feed the card from the antenna end toward USB, then pull it toward the antenna end to remove it. With the manufacturer's recommended Würth 61301411821 socket, the module underside sits 11.8 mm above the carrier. Subtract the 1.35 mm holder height for roughly 10.45 mm below it. That figure applies to the recommended socket. The [A13 BOM](../hardware/BOM.csv) budgets Samtec strips, so measure the assembled stack before designing the door.

## First fit study

- **Carrier** — A13 includes a 28 mm wide by 32 mm long rounded rectangle with 2 mm corner radii. It is centered across Walter and runs from Y = 45 to 77 mm. The last header pad centers are at Y = 42.74 mm. With the vendor's 2 mm round pads, the nearest copper ends at Y = 43.74 mm, leaving 1.26 mm to the cut. Recheck actual pad, solder, trace and socket clearances in layout.
- **Case** — Start with a 34 mm wide by 38 mm long clear aperture from Y = 44.5 to 82.5 mm, a beveled lip and a flush removable plastic cover. Use nonmetallic retention near the antenna. Check card access with the board on its actual standoffs. Cover the header posts and leave a path to recover a dropped card.
- **Antenna** — For P000000100, the [24.8 × 6 mm antenna keepout](https://quickspot.io/datasheet/walter_datasheet.pdf#page=12) covers Y = 49–55 mm. The PCB opening spans that region. Keep metal, including rack ears, screws and wiring, at least 15 mm away per the module guide. Verify the antenna clearance with the case sitting on its rack shelf.
- **Access** — Disconnect DC and USB before opening the hatch. Use a nonconductive grip if necessary. A shelf or the equipment below may block the hatch. Plan to slide the unit out for service. If in-rack SIM changes are required, consider an edge notch and a side or rear door aligned with card travel.

These are candidate dimensions for a printed test fixture. The [placement study](../hardware/BaudGuard-placement.pdf) now includes the actual window on Edge.Cuts. Only the optional base hatch requires cutting the Hammond shell. With an intact base, open the case and lift the socketed Walter for SIM service. Mock up the final two sockets, a dummy carrier with the window, a real module and the case floor. Confirm the card can be installed, gripped and removed without bending the module or lifting it out of its sockets. Keep the window clear of board supports and power traces. If layout permits an overhang, a perimeter notch can replace the enclosed cutout.

## Fabrication

The second closed contour on `Edge.Cuts` defines the finished boundary. Keep all copper, vias and parts clear of the opening and apply the fabricator's copper-to-edge spacing. For a notch, incorporate the recess into the outer contour. Verify the exported Gerbers and fabrication preview, including the orientation relative to pin 1.

| Vendor | Published guidance |
| --- | --- |
| [OSH Park](https://docs.oshpark.com/submitting-orders/board-outline/) | Supports non-plated closed internal cutouts. Their standard 1.7272 mm mill leaves about 0.864 mm internal radius. The proposed R2 opening clears that limit. Billing uses the bounding rectangle. |
| [JLCPCB](https://jlcpcb.com/blog/pcb-board-outline) | Supports internal routed cutouts on the mechanical outline. Its outline guide lists a 0.4 mm minimum inside radius. R2 leaves margin. Check the selected service's current routing and copper setbacks when quoting. |
