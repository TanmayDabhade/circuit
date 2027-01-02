# F-16C cockpit: where everything is and how sure that is

The cockpit is built in code, not modelled: `game/cockpit_layout.cpp` lists every plate, switch, knob, key, lamp and word with its
place in millimetres on one of eight surfaces, `game/cockpit_panels.cpp` turns that list into a mesh, and
`game/cockpit_structure.cpp` builds the tub, the seat and the frames around it. `game/cockpit_parts.cpp` holds what moves.
`game/cockpit_design.h` says what a cockpit consists of, so that other aircraft can have their own; they share the seat, consoles and
hand controls through `game/cockpit_pieces.h`.

**Not every place is right to the millimetre.** Sizes of most instruments and panels are published measurements. Places on a
panel are read from a drawing, within about half a millimetre of that drawing. How the panels lean in space is estimated.

## Sources

| Source | Used for |
| --- | --- |
| [xflight.de, part tables](https://www.xflight.de) | Sizes measured on original parts. Values marked "~" there are listed as such below |
| xflight.de, front panel and console drawing of the Block 50/52 by Martin Schmitt | Places of all items, legends, scales of the round instruments |
| MS25212 | Console panels: 146.05 mm (5.75 in) wide, heights in steps of 9.53 mm (0.375 in) |
| MIL-STD-1333 | Which controls must be in reach |

The drawing is not in this repository, because it is somebody else's work. Its scale is 275 pixels for 100 mm. Check: a
multifunction display is 388 pixels wide, 141.1 mm, and 141.00 mm in the part table.

## Published sizes

In millimetres, width by height. `tests/test_cockpit.cpp` compares a selection with the layout, to 1.1 mm: two edges read to 1.5 pixels each.

| Part | Size |
| --- | --- |
| Multifunction display | 141.00 x 141.00 |
| Attitude indicator, airspeed, altimeter | 83 x 83 |
| Horizontal situation indicator, compass | ~83, ~60.5 |
| Standby attitude, clock, cabin pressure | 60.5 |
| Data entry display, pilot fault display | 85.72 x 31.75 |
| Hydraulic pressure | 27.2 |
| Chaff and flare panel | 141 x 95 |
| UHF radio | 145.5 x 123.82 |
| Electronic countermeasures | 145.5 x 66.67 |
| Electrical | 75.6 x 93.6 |
| Exterior lighting | 145.7 x 85.8 |
| Anti-g | 75.8 x 145.7 |
| Sensor power | 145.5 x 37.3 |
| Heights only, marked "~": engine start 200, zeroize 200, test 145.5, EPU 123.8, flight control 123.8, KY-58 123.8, lighting 114.3, data transfer 114.3, manual trim 104.8, avionics power 95.3, audio 76.2 and 38.1, oxygen 76.2, HUD 66.7, manual pitch 66.7, AVTR, fuel and air conditioning 57.2, anti-ice and nuclear consent 38.1 | |

## Controls

| Control | In the aircraft | Here |
| --- | --- | --- |
| Stick | A force sensor that hardly moves: 25 lb pitch, 17 lb roll | Swings 9 degrees, so that the command can be seen. **Deliberate** |
| Pedals | About half an inch | 25 mm each way. **Deliberate**. Toes tilt 12 degrees for the brakes |
| Throttle | On a rail along the left console | 160 mm from idle to full, at least 10 mm clear of everything beside the grip, the sill of the model included. **Estimated**. The names of the panels beside the rail are 12 to 15 mm farther in than in the drawing, and so is the MAX POWER switch with its guards, to make room for it |
| Gear handle | Wheel-shaped, red light inside while the gear moves | Swings 23 degrees up and down. **Estimated** |

Toggles, knobs, keys and thumbwheels move when clicked. These do something: the gear handle, the hook, START 2 of the jet fuel
starter, the parking brake beside ANTI-SKID, and the knob of the primary instrument lights. **Simplified**: START 2 alone starts the
engine and stops it again, where the real one needs main power, the starter and then the throttle. Behind the other switches there is no
system yet.

The grips are in `game/cockpit_grips.cpp`. Shapes and the places of their switches are **estimated** from the pictures of the side stick
and the throttle in the [DCS F-16C guide](https://www.digitalcombatsimulator.com/en/downloads/documentation/) (pages 83 and 86): we
looked at them and copied nothing.

| Grip | What is on it |
| --- | --- |
| Side stick, about 190 mm high | Red button, ringed trim hat, two castle hats for the thumb, one knob on the left side, a button on the right, trigger, hand rest and paddle on a bolted foot |
| Throttle of the F-16C and F-35A, about 175 mm across | Horn, saddle for the palm, head with two ribbed knobs, cursor, range knob in front, elevation wheel, radio hat, cut-off release |
| Two throttles of the F-22A, F/A-18C and F-15E | Our own simplification of one shape for all three |

## What surrounds the panels

After the named pictures of the cockpit in the same guide (pages 43 to 82), which is made for a game. Nothing was copied from it.

- The instrument panel and the gear panel are black, the pedestal and the auxiliary consoles grey. The hood is round at its shoulders.
- The frame of the canopy is a dark beam with hexagonal bolts. A grab rail runs to it from beside the instruments on each side.
- An aircraft is drawn around the three lights of the landing gear. The stick stands in a bright socket.
- CANOPY JETTISON on the left wall and EMERGENCY MANUAL CHUTE on the right of the seat have their words. They do nothing.

Sizes and places of all of these are **estimated** to about 1 cm. A dark sleeve covers the rail of the aircraft model, which has the paint
of the outside.

## Surfaces and light

- Every solid says what it is made of (`game::Finish`): paint, moulded plastic, rubber, metal, woven cloth, fleece or gloss.
  `shaders/cockpit.mat` computes grain, shine and worn edges from it at each pixel, so no picture files are needed and nothing blurs up
  close. The quality level "low" leaves the grain out.
- Edges are cut by up to 2.5 mm, as nothing made has a sharp one.
- While the aircraft loads, `game/cockpit_light` measures how much of the sky each place sees (24 directions on average, cubes of
  12.5 mm), so that foot wells and corners are dark. A seventh of the sunlight is added as light thrown back inside. Both **estimated**.
- Grips, switches, seat and panels cast shadows. Lettering, and the side walls with what is fixed to them, do not.

## Instruments

Airspeed, Mach number, height, attitude, heading, vertical speed, angle of attack, load factor, fuel and gear lights come from the simulation.
The angle of attack is shown as zero below 15 m/s, where it has no meaning.

**Made up from the throttle**, because the simulation has no engine model with these values: RPM, turbine temperature, nozzle, oil and
hydraulic pressure. Radar, warning receiver, caution lights and radios show that they are off or have nothing to say.

## Estimated

- Lean and place in space of the eight surfaces, and the eye at (0, 1.25, -2.75) m in body axes. They fit the canopy of our model.
- Colours and wear, wires and ribs at the side walls, the harness, the seat (after the ACES II: 30 degrees of recline, about 508 mm wide), the glareshield and the sides of the tub.
- The scales between two marks of an instrument.
- How far the head can lean. It stays under the canopy of the model, which is 3.08 m high above the seat in model axes.
