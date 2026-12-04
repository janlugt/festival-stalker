# Case

A 3D-printed case for the single board ([pcb/](../pcb/README.md)) and its
battery. Each tracker gets a body and centre cap in its own colour, with a
translucent ring over the 29 LEDs.

![photo render, studio light](renders/photo-day.png)
![photo render, in the dark](renders/photo-night.png)

Photo renders (Blender), with four LEDs lit as if pointing at four friends.
The second shows how the LEDs look through the ring in the dark.

![assembled](renders/assembly.png)
![exploded](renders/exploded.png)

- **Size:** Ø 73.2 × 18.9 mm, plus a lanyard ear at 12 o'clock (82.6 mm
  overall). At most about 32 g of filament (solid).
- **Weight:** roughly 75 g in all, estimated: case ~29 g, assembled board
  ~21 g, 803450 battery ~25 g. Not weighed yet.
- **Parts:**
  - **Shell:** the coloured body. It holds the battery, the flex antenna and
    the board.
  - **Ring:** the translucent diffuser over the LEDs. It also clamps the
    board down and carries the bayonet lugs.
  - **Cap:** the coloured centre disc over the GPS patch.
- **Board mounting:** the board has no mounting holes. It rests on six ribs.
  A lip under the ring clamps its edge, and two fins either side of the
  USB-C nose stop it from turning.
- **Lid retention:** a three-lug bayonet. Set the lid on with the lugs in
  their slots, press, and twist 20° clockwise until it clicks. The lugs sit
  at 0°, 90° and 270°, so the lid fits only one way. There are no screws or
  magnets near the compass.
- **Openings:**
  - USB-C at 6 o'clock, with a recess so the plug's overmould can reach the
    receptacle.
  - Slide switch at about 4:30, in a scoop so a fingernail or pen tip can
    reach the lever.

## Files

| File | What |
| --- | --- |
| [case.scad](case.scad) | The parametric model (OpenSCAD). Open it and use the Customizer to switch parts or change sizes. |
| [stl/shell.stl](stl/shell.stl) | Body, in print orientation (floor down). |
| [stl/lid.3mf](stl/lid.3mf) | Ring + cap, flipped and ready for a two-colour print (objects `ring-translucent` and `cap-colour`). |
| [stl/ring.stl](stl/ring.stl), [stl/cap.stl](stl/cap.stl) | The two lid halves in assembly orientation, for single-colour printers (flip them). |
| [fit_check.py](fit_check.py) | Exports the files above and checks the fit (see below). |
| [render_photo.py](render_photo.py) | Photo renders with Blender: `blender -b -P render_photo.py` after `fit_check.py`. The board is a simple model with its LEDs, USB-C and switch. |
| [renders/](renders/) | Previews. |

## Printing

- **Shell and cap:** PLA or PETG in the tracker's colour.
  - The colour should match the LED colour the other trackers show for it.
  - PETG copes better with a hot car or a sunny festival field (PLA softens
    at about 55 °C).
  - The shell prints floor down without supports. The USB-C and switch
    openings bridge 9.4 mm at most.
- **Ring:** translucent ("natural" or "clear") PETG or PLA.
  - Print the lid upside down (that is how the files are oriented), so the
    top face is on the bed. A textured PEI plate leaves a frosted top that
    diffuses well; a smooth plate gives a glossier ring with more visible
    hot spots.
  - Use 100 % infill, or at least enough walls and top/bottom layers to fill
    the ring. Infill patterns show through translucent plastic.
- **Lid on a two-colour printer (e.g. Bambu with AMS):**
  - Open `stl/lid.3mf`. When asked, load it as one object with two parts.
  - Assign the translucent filament to `ring-translucent` and the body
    colour to `cap-colour`.
  - The two halves meet on a cone, so they fuse into one lid.
- **Lid on a single-colour printer:**
  - Set `cap_gap = 0.1` in the Customizer.
  - Export the `ring_print` and `cap_print` parts and print them separately.
  - Glue the cap into the ring with a drop of CA glue. The cone seats it.

## Battery and antenna

- **Battery:** a LiPo pouch of up to 35 × 52 × 8 mm, including the
  protection board.
  - An "803450" (about 1500 mAh) fits; check the listed dimensions. A
    thinner one (e.g. a 603450, about 1000 mAh) fits too, with a thicker
    foam pad under it.
  - `bat_t` in `case.scad` sets the thickness. The board and lid move up
    with it, so the case can be made for another battery thickness.
  - It needs a JST-PH 2.0 plug and a protection circuit.
  - **Check the polarity:** J2 pin 1 is +. Many cheap batteries are wired
    the other way round.
  - The battery lies on the 45°–225° diagonal, with its wires at the 225°
    end (toward the JST connector). Low ridges on the floor locate it, and a
    thin strip of double-sided foam tape holds it. Keep the stack under
    8.8 mm, because the board sits 9 mm above the floor.
- **LoRa antenna:** the Molex 211140-0100 flex antenna (38 × 10 mm) sticks
  into the recess in the floor beside the battery, toward 10 o'clock.
  - Its coax goes up through the slot in the wall at about 10 o'clock and
    over the board edge to the E22's IPEX connector. The ring has a channel
    for it.
  - Tuck the spare cable beside the battery, on the switch side.
- **Range:** an 868 MHz antenna this close to a ground plane and a battery
  is a compromise. Test the range before the festival. If it's too short,
  first try the antenna flat on the outside of the floor.

## Assembly

1. Stick the antenna into its floor recess and the battery between its
   ridges.
2. Run the coax up its wall slot and the battery wires up the slot at about
   7:30.
3. Plug the battery into J2. Lower the board in with the USB-C between the
   two fins at 6 o'clock.
4. Clip the coax onto the E22's IPEX connector and lay the cable in its
   channel.
5. Put the lid on about 20° anticlockwise of home, so the three lugs drop
   into their slots. Press it down and twist clockwise until it clicks.

To open the case, twist the lid anticlockwise past the click and lift it.

## Fit check

```bash
cd case
python3 -m venv .venv && .venv/bin/pip install -r requirements.txt
.venv/bin/python fit_check.py --renders
```

The script exports the parts with OpenSCAD (Manifold backend) and checks
these for overlap:

- The shell against the board, battery and antenna. The board is the PCB
  plus boxes for its tall parts: USB-C, switch, JST and plug, GPS patch,
  E22 with its IPEX plug, and the LEDs.
- The lid against the board.
- The lid against the shell, at every degree of the twist and while it is
  lowered into the bayonet slots.

It also checks that the bayonet holds when the lid is pulled up, and that the
click bumps engage at the end of the twist.

**Not verified:**

- Nothing has been printed yet.
- Part heights come from datasheets and the footprints, because KiCad has
  no 3D models for most of these parts:
  - USB-C 3.26 mm;
  - JST with plug about 4.6 mm;
  - switch 1.4 mm;
  - E22 3 mm plus a mated IPEX plug 2.4 mm;
  - patch 4 mm.
- The IPEX position on the E22 is estimated from the manual, as (-10.8,
  9.6) in board coordinates.
- Print a shell and a lid with the first boards and adjust `clear` or
  `lip_gap` if needed. If the bayonet is too tight or too loose, change
  `lug_r1` in `case.scad`.
