# Speed brake and arresting hook

`K` opens and shuts the speed brake, `J` lowers and raises the hook, and so does the HOOK switch in the cockpit. Sizes and angles are
labelled as in `README.md`; **estimated** means chosen here, without a source for the number.

## Speed brake

| Aircraft | What opens | Angle | Drag coefficient |
| --- | --- | --- | --- |
| F-16C | two pairs of panels beside the nozzle | 60 degrees between upper and lower panel, 43 with the gear down. Published [1] | 0.042 |
| F-22A | no panel: rudders outwards, ailerons up, flaperons down. Published [2], angles 25, 25 and 20 estimated | | 0.067 |
| F/A-18C | panel between the fins [3] | 60, estimated | 0.025 |
| F-35A | no panel: rudders outwards, flaperons down | 25 and 10, estimated | 0.049 |
| F-15E | panel on the back behind the cockpit [3] | 45, estimated | 0.027 |

No drag was found published. The coefficient is estimated as 1.2, a flat plate across the wind, times the area that the open parts show
from the front in our models, divided by the wing area. Flutter, buffet, and lift or pitch from the brake are not modelled.

Reference [1] quotes the F-16 manual: with the right main gear down and locked the panels stop at 43 degrees, so that they stay clear of the
runway, until the nose wheel is on the ground. `speed_brake.gear_down_share` is 43/60. We take the 60 degrees as the angle between the two panels. On
the other aircraft nothing limits the brake. It takes 2 s to open, control surfaces 1 s; both estimated.

## Hook and cable

| Number | Value | Kind |
| --- | --- | --- |
| Travel of the hook | 0.8 s | Transcribed, `FLIGHT_MODEL_REFERENCE.md` |
| Drag of the hook | 0.0005 | Transcribed, `aero.cd_hook` |
| Distance to stop | 1,200 ft | Published: BAK-12 with extended runout [4] |
| Cable behind the threshold | 1,500 ft | Published: 1,500 to 1,800 ft [5] |
| Discs on the runway | yellow, 10 ft wide, 30 ft between their middles, over the whole width | Published [6] |
| Cable lets go below | 0.5 m/s | Estimated |

A cable lies near both ends of the runway of every military airfield. It catches when the end of the lowered hook passes over it with the wheels on the
ground, or no more than 5.5 in above it. The wires of the ship: `AIRCRAFT_CARRIER.md`. From there the aircraft slows down evenly, by v^2 / (2 x 1,200 ft), whatever its weight, along its track. The real brake is softer at the start
and pulls harder in the middle. Wheel brakes and drag still act, so it stops a little shorter. Raising the hook drops the cable. Not modelled: the
rewinding cable, a hook that bounces over it, a limit on weight or speed, and the pull towards the middle of the runway.

## Sources

1. HAF F-16CJ-1, quoted in https://forum.dcs.world/topic/254932-speedbrakes. A forum, not the manual itself.
2. https://forum.dcs.world/topic/24145-f-22-aelerons-act-as-elevators-also/. A forum, weak.
3. https://migflug.com/afterburner/speed-brakes-air-brakes-explained-f-15-f-16-bae-146-l-39/
4. Boeing, https://www.boeing.com/resources/boeingdotcom/commercial/airports/faqs/arrestingsystems.pdf
5. AFMAN 11-6922, https://stg.wbdg.org/FFC/AF/AFMAN/116922_Aircraft_Arresting_Systems.pdf
6. AIM 2-3-14 as repeated by https://www.angleofattack.com/aim/chapter-2/2-3-14/. AC 150/5220-9B gives the same discs 15 ft apart
   from edge to edge, 25 ft between the middles.
