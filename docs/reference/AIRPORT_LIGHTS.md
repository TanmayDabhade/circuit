# Airport lights

What `world/airport_lights` places and `shaders/light.mat` draws. The standard is ICAO Annex 14, volume I, chapter 5; its text could
not be opened when this was written. **Published** means a source that was read says so. **Unchecked** means a common figure written from
general knowledge: compare it with the standard before calling it verified.

| Lights | Rule in Circuit | Status |
| --- | --- | --- |
| Runway edge, spacing | equal steps of at most 60 m | Published second-hand: 60 m for instrument runways ([discussion quoting the rule](https://www.pprune.org/pacific-general-aviation-questions/493029-runway-lighting-spacing.html)) |
| Runway edge, colour | white; yellow in the last 600 m or third of the runway, whichever is shorter | Published ([SKYbrary](https://www.skybrary.aero/articles/runway-lighting)) |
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
The intensities are **estimates**: about a tenth of full power for the runway, 5 cd for taxiways, full power for the PAPI. The lamps do not
light the ground around them.

Not there yet: approach lights before the threshold, stop bars, taxiway centreline lights, a rotating beacon.
