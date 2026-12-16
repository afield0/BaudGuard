# A14 rear panel for the Hammond 1598BBBK

The USB-A socket takes the cable supplied with the external [Waveshare USB-HUB-4U](https://www.waveshare.com/usb-hub-4u.htm). Only the switched 5 V power cable is captive. The panel holds the socket and relieves tension on both cables. The Pico handles USB data directly.

[Dimensioned drawings, sheet 3](../../docs/BaudGuard-A15-fit.pdf#page=3) · [Carrier and cable route](../../docs/hardware.md#rear-hub-leads) · [Parts and pricing](../BOM.csv)

## Print the small section first

Use the [55 mm test section](rear-A14-test.stl) with the [1 mm shim](usb-shim.stl). Both files use millimeters. Print at 100% with the flat outside face down. Support the overhanging side walls and the bridge behind the socket as needed. Clear the grooves, opening and nut pocket. Check the fit in the actual case before printing the [146 × 29 mm panel](rear-A14.stl).

| Item | Check on the test section |
| --- | --- |
| [Adam Tech CG-P-M8-1.25](https://app.adam-tech.com/products/download/data_sheet/244366/cg-p-m8-1-25-data-sheet.pdf) | Ø8.30 through hole. Inside hex recess 12.90 across flats, 0.40 deep, leaving a 1.25 wall under the nut. The 1.65 panel alone exceeds the 1.50 limit. |
| [Tensility 10-02222](https://www.tensility.com/products/10-02222) | Round 4 mm jacket in the gland’s 2.5–4.5 mm range. Confirm the 5.5 × 2.1 mm plug seats fully in the hub. |
| [Adafruit 1099 OTG adapter](https://www.adafruit.com/product/1099) | **Trial dimensions only.** Measure the socket molding and strain relief. The model assumes 16.4 wide × 9 high × 22 deep, 0.20 play per side and a centered boot up to Ø8. The [drawing](https://cdn-shop.adafruit.com/product-files/1099/C1228_datasheet.pdf#page=2) gives 110 ±10 mm overall and the listing allows longer cables. Check the supplied length against the [internal route](../../docs/hardware.md#rear-hub-leads). |
| External plugs | Trial boots are Ø10 for DC and 16.4 × 9 for USB. Fit the 9 V plug and USB-A plug simultaneously with the Ethernet cable latched. Try unplugging each separately. Verify full contact through the 14.8 × 7.6 USB opening and 0.75 front lip. |

The USB socket is held by its molded shoulders. If the molding is tapered, the plug bottoms on the panel or the socket moves, adjust the [holder geometry](rear.py) to the actual cable and repeat the test. Check lid clearance and both panel grooves. The assembly has no ingress rating.

## Assembly

1. Disconnect all power and cables. Fit the gland body and washer from outside. Seat the locknut in the inside recess with the flats vertical and tighten from the outside. Limit nut torque to 0.20 N·m. Install the gland before the USB adapter.
2. Measure the route to the secured hub. Plan for about 400 mm of cable overall, including 90–100 mm inside and enough slack to service the case. Keep the molded plug and shorten the free end from the supplied length. Feed the cut end from outside through the cap, seal and gland. Leave the clamp loose until the board is in place.
3. Lower the female USB-A end into the open cradle and slide it toward the outside against the lip. Slip the U-shaped shim down over the boot behind the molding. The backstop takes insertion force. Check that the shim stays captured with the lid fitted and after repeated connections.
4. Mate the panel and carrier, seat them in the case and fit the screws. Keep the cable clear of the driver until H2 is installed. Lay the round jacket over H2 and clamp the jacket at the gland. A gentle pull should leave the terminal end still. Route the OTG adapter above the DC cable to the Pico. Avoid pinching the cable or loading the Micro-B socket.
5. Identify the plug contacts by continuity, then strip and terminate the 24 AWG pair at J13. Connect **pin 1 to center (+5 V)** and **pin 2 to sleeve (GND)**. Check for shorts and verify polarity against the original hub supply. Label the lead **5 V HUB ONLY** and J1 **9 V IN**. Keep the 9 V adapter away from the hub.
6. Check open-circuit voltage and polarity at the loose plug. Power down, connect both hub leads and leave its separate wall supply unplugged. Run the [loaded tests](../../docs/a15-bringup.md) with the final cable and actual consoles. Check for at least 4.75 V at each USB port and keep sustained J13 current below 0.90 A.

## Regenerate

From the repository root, in a Python virtual environment, run

```sh
python3 -m pip install manifold3d==3.3.2 numpy
python3 hardware/panel/rear.py
```

The script checks nominal clearances and writes the three STLs beside it. For other assembly options, call `rear_panel(usb=False)` to omit both hub openings or `rear_panel(ethernet=False)` to omit ETH. Save the result under a separate filename using `save`. Check the [rear centerlines](../../docs/hardware.md#rear-connector-alignment) before changing the model.
