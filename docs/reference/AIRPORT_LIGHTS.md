# Airport lights

What `world/airport_lights` places and `shaders/light.mat` draws. The standard is ICAO Annex 14, volume I, chapter 5; its text could
not be opened when this was written. **Published** means a source that was read says so. **Unchecked** means a common figure written from
general knowledge: compare it with the standard before calling it verified.

| Lights | Rule in Circuit | Status |
| --- | --- | --- |
| Runway edge, spacing | equal steps of at most 60 m | Published second-hand: 60 m for instrument runways ([discussion quoting the rule](https://www.pprune.org/pacific-general-aviation-questions/493029-runway-lighting-spacing.html)) |
| Runway edge, colour | white; yellow in the last 600 m or third of the runway, whichever is shorter | Published ([SKYbrary](https://www.skybrary.aero/articles/runway-lighting)) |
| Runway edge, to all sides | 50 cd more, white, for pilots beside the runway | Unchecked |
| Approach lights, runways over 2 km | 900 m of bars 4 m wide, one every 30 m; a bar 30 m wide at 300 m | Unchecked |
| Approach lights, other runways | 420 m of single lamps every 60 m; the same bar at 300 m | Unchecked |
| Threshold and end | green towards the approach, red towards the runway | Published (SKYbrary; [FAA AIM 2-1](https://www.faa.gov/air_traffic/publications/atpubs/aim_html/chap2_section_1.html)) |
| Threshold and end, number | one every 3 m or closer, across the whole width | Unchecked |
| Centreline, colour | white; red and white in turn from 900 to 300 m before the end; then red | Published (SKYbrary) |
| Centreline, where | every 30 m, on runways longer than 2 km | Spacing unchecked; the limit is Circuit's choice |
| Taxiway and apron edge | blue, all round, at most 60 m apart | Colour published (SKYbrary, FAA AIM); spacing unchecked |
| PAPI | settings and transition as in `world/approach_guidance` | Sources there |

Lamps stand 1.5 m outside the runway edge and 1 m outside taxiways.

## Brightness

A lamp has an intensity in candela and is drawn with the luminance that spreads it over the smallest dot the eye resolves, taken as a third
of a pixel. It then fades with the square of the distance and drowns in daylight as real ones do, by the same exposure as everything else.
The intensities are **estimates**: about a tenth of full power for the runway and its approach at night and ten times as much by day, 5 cd for taxiways, full power for the PAPI. `shaders/light.mat` takes the step between day and night from the exposure. The lamps do not
light the ground around them.

Not there yet: flashing lights in the approach, stop bars, taxiway centreline lights, a rotating beacon.

## Ground

Colours are chosen so that a field can be found from the air, and lie within these figures for the reflected share of sunlight. Runways are
worn asphalt, 0.125 to 0.165; asphalt goes from 0.05 when new to as much as 0.15, and concrete reaches 0.35
([review of pavements](https://arxiv.org/pdf/2409.12242), read as a search result only). Taxiways and aprons are concrete of 0.24 to 0.28. The
mown grass reaches 120 m beyond the pavement, and rolled gravel takes its place in the desert; both are our own choice.

## Instrument landing system

Every runway has one, in the direction of takeoff. `runway_sight()` in `game/cockpit_readings` measures as its receivers would.

| Quantity | Value | Status |
| --- | --- | --- |
| Line, full deflection | 107 m beside the threshold, seen from the far end | Unchecked |
| Glide path, full deflection | 0.7 degrees | Unchecked |
| Reach | line 18 nautical miles within 35 degrees; path 10 within 8 degrees | Unchecked |
| Bars on the head-up display around the flight path marker, broken without a signal | | Second-hand, from [a simulator's documentation](https://github.com/NikolaiVChr/f16/wiki/HUD) |

The real aircraft shows the bars only after the pilot has chosen the mode; Circuit shows them whenever the line is received.
