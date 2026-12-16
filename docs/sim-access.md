# Changing the SIM through the base

**Carrier A14.1 extends the SIM opening 6 mm between Walter’s two socket rows.** The extension reaches under the holder so you can grip the card while sliding it parallel to Walter. The larger opening provides room to turn the card after it clears the holder. Access through the closed case still requires a hatch in the base.

[![A14.1 carrier detail with the rounded extension between J2 and J3](images/pcb-a14-sim.png)](images/pcb-a14-sim.png)

![Carrier opening, proposed base cutout and card travel in plan and side views](images/sim-access.svg)

## What Walter provides

The [Walter mechanical drawing, Figure 5 and Table 4](https://quickspot.io/datasheet/walter_datasheet.pdf#page=10) places the nano-SIM holder on the underside near the module's antenna end. It is 40.20 mm from the USB-C end and offset 0.50 mm toward the pin 28 row. Use the USB end as Y = 0, with Y increasing toward the antenna. The sketch looks down through the module. Mirror the template as needed when working from the bottom of the case.

[Section 6.2](https://quickspot.io/datasheet/walter_datasheet.pdf#page=11) specifies a push-pull holder. Feed the card from the antenna end toward USB, then pull it toward the antenna end to remove it. With the manufacturer's recommended Würth 61301411821 socket, the module underside sits 11.8 mm above the carrier. Subtract the 1.35 mm holder height for roughly 10.45 mm below it. That figure applies to the recommended socket. The [A14 BOM](../hardware/BOM.csv) budgets Samtec strips, so measure the assembled stack before designing the door.

## Carrier and base dimensions

Use Walter’s coordinates for the sketch above. For KiCad placement, use the [carrier coordinates](hardware.md#carrier-and-screws) with the rear left board corner as the origin. The module centerline is at carrier X = 55.50 mm and its USB end is at carrier Y = 39 mm.

| Feature | Walter coordinates in mm | Carrier coordinates in mm |
| --- | --- | --- |
| Main 28 × 32 opening | X = −14 to +14, Y = 45–77 | X = 41.50–69.50, Y = 84–116 |
| 10 × 6 extension | X = −4.50 to +5.50, Y = 39–45 | X = 51–61, Y = 78–84 |
| Holder center | X = +0.50, Y = 40.20 | X = 56, Y = 79.20 |

The extension follows the holder’s 0.50 mm offset toward pin 28. Its tip reaches 1.20 mm past the holder center toward USB. All eight arcs have a 2 mm radius. The shoulders blend into the main opening at carrier X = 49 and 63 mm. The last two header pads are at carrier Y = 81.74 mm. Their 1.70 mm copper diameter leaves **1.41 mm** to the straight edge at Y = 84 mm. Check solder clearance and the card path on a physical sample.

- **Optional base hatch** — Start with a 34 mm wide by 38 mm long opening at Walter Y = 44.5–82.5 mm. Extend it 6 mm toward USB between the rows, with a 12 mm width centered on Walter X = +0.50 mm and R2 transitions. This gives 0.50 mm beyond the PCB tip and 1 mm each side of the straight neck. Mock up the opening before cutting the Hammond base. Check that the lip shields the header posts. Use a flush plastic cover and nonmetallic retention.
- **Antenna** — For P000000100, the [24.8 × 6 mm antenna keepout](https://quickspot.io/datasheet/walter_datasheet.pdf#page=12) covers Y = 49–55 mm. The PCB opening spans that region. Keep metal, including rack ears, screws and wiring, at least 15 mm away per the module guide. Verify the antenna clearance with the case sitting on its rack shelf.
- **Access** — Disconnect DC and USB before opening the hatch. Use a nonconductive grip if necessary. A shelf or the equipment below may block the hatch. Plan to slide the unit out for service. If in-rack SIM changes are required, consider an edge notch and a side or rear door aligned with card travel.

The [placement drawing](../hardware/BaudGuard-placement.pdf) shows the routed window at 1:1. The case opening is a proposal. Only the optional base hatch requires cutting the Hammond shell. With an intact base, open the case and lift the socketed Walter for SIM service. Mock up the final two sockets, a dummy carrier with the window, a real module and the case floor. Confirm the card can be installed, gripped and removed without bending the module or lifting it out of its sockets. Keep the window clear of board supports and power traces. If layout permits an overhang, a perimeter notch can replace the enclosed cutout.

## Fabrication

The second closed contour on `Edge.Cuts` defines the finished boundary. Keep all copper, vias and parts clear of the opening and apply the fabricator's copper-to-edge spacing. For a notch, incorporate the recess into the outer contour. Verify the exported Gerbers and fabrication preview, including the orientation relative to pin 1.

| Vendor | Published guidance |
| --- | --- |
| [OSH Park](https://docs.oshpark.com/submitting-orders/board-outline/) | Supports non-plated closed internal cutouts. Their standard 1.7272 mm mill leaves about 0.864 mm internal radius. The R2 opening clears that limit. Billing uses the bounding rectangle. |
| [JLCPCB](https://jlcpcb.com/blog/pcb-board-outline) | Supports internal routed cutouts on the mechanical outline. Its outline guide lists a 0.4 mm minimum inside radius. R2 leaves margin. Check the selected service's current routing and copper setbacks when quoting. |
