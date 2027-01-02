# Gameplay rules of the old simulator

**Transcribed** from `game.rs`, `sim.rs`, `plan.rs`, `taxi.rs`. In Circuit these belong in `game/`: the simulation reports what happened, the game
decides what it means.

## Starts

Parked on a stand; lined up on the runway; or on an 8 km final at 3° with landing flaps and gear down.

## Warnings, most urgent first

Only the first that applies is shown, with what to do about it.

| Warning | Condition |
| --- | --- |
| STALL | angle of attack above 92% of the stall angle, or speed below 1.05 stall speed |
| PULL UP | ground 6 s ahead is more than 25 m higher than here, and the aircraft is less than 60 m above it |
| ROLL | below 60 m with more than 100° of bank |
| OVER-G | beyond the limit; jets 0.5 g earlier; or below the negative limit |
| OVERSPEED | equivalent airspeed above the never-exceed speed |
| GEAR | below 55 m, descending, gear up, after having taken off |
| SINK RATE | below 18 m, descending faster than 7 m/s |
| WINGS | below 12 m with more than 20° of bank |
| FLAPS | above the flap limit; jets retract them by themselves instead |
| TRAFFIC | another aircraft close by |

## Touchdown

The exact limits are in `docs/migration/FLIGHT_MODEL_REFERENCE.md`. Landing score: `max(0, round(1000 - 0.9 * sink_ft_min - 9 * offset_m))`,
with the offset from the centreline. Below 250 ft/min "butter-smooth", below 500 "smooth", below 750 "firm", else "hard but safe".
On the ship the wire, the sink and the line give a grade instead: `AIRCRAFT_CARRIER.md`.

## Flight plan

The aim point is 300 m past the threshold; the glide path 3°.

| Point | Place | Altitude |
| --- | --- | --- |
| DEP | 5 km past the far end of the departure runway | 3,000 ft |
| IAF | 14 km before the aim point | on the glide path, rounded up to 100 ft, at least 3,000 ft |
| FAF | 7 km before the aim point | on the glide path, to the nearest 10 ft |
| Runway | the threshold | field elevation |

The arrival runway is the one whose IAF is nearest. The next point becomes active within 2,000 m of the current one, 1,200 m for the FAF.

Circuit keeps DEP and the glide path, and plans the rest itself (`game/route`):

- Into the pattern: to a point abeam the middle of the runway at 45° to the downwind leg, or across the middle of the field from the
  other side, as FAA AC 90-66C
  describes. The pattern is at 1,500 ft, as AIM 4-3-3 gives for large and fast aircraft. Turns are to the left, except where hills stand there
  and the right side is free: RKAM, NMER and NSKA.
- Straight in, suggested when the aircraft comes from that side: IAF and FAF on the 3° glide path.
- On the way, at least 2,000 ft above the ground, as 14 CFR 91.177 asks for in mountains. The descent loses 1,000 ft in 3 miles, later
  and steeper where hills are in the way.
- Who strays far from the line gets a new route from where they are. Who misses a straight-in approach goes on into the pattern.
- The player's own points, up to six, come between the departure and the arrival, in the order in which they were added. Over each the
  aircraft is 2,000 ft above everything on the legs to both sides of it.
- To the ship, after the approach by instruments in CV NATOPS (Case III): level at 1,200 ft from 10 NM behind it, then down the 3.5° slope
  of its landing light, which that altitude meets at 3 NM. Simplified: no marshal stack and no gate at 5,000 ft. The points move with
  the ship every 500 m. Who passes it gets a new route from where they are.

## Tower

One key speaks for the pilot, and the tower answers by situation: parked, taxi clearance; at the hold, takeoff clearance, or hold while
another aircraft is on the runway or on final; in the air, landing clearance or "be ready to go around". Taxi routes are shortest
paths over a graph of taxiway centrelines, drawn as green lights.

## Worth keeping

- Warnings say what to do, not only what is wrong.
- Key help lists only what this aircraft has.
- Typing text clears held keys first, so a "w" does not push the nose down.
- Menus and background windows stop drawing at full speed.
- Not worth keeping: settings failed to save without a word and were not written atomically. Circuit only writes a default file today;
  when it starts saving changes, write to a temporary file, rename it, and report failure.
