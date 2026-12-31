# F-16C: missiles, bombs, tanks and pods

What `aircraft/stores.cpp` puts on which station, how it changes the flight, and how `game/store_meshes.cpp` draws it.
"Published" figures were read in search results of the pages linked below, not in a flight manual. **Estimated** ones have no source
and may be replaced by anyone who finds one.

## Stations

Numbered from the left wing tip as the pilot sits: 1 and 9 wing tips, 2 and 8 outer, 3 and 7 middle, 4 and 6 inner pylons, 5
centreline, 5L and 5R beside the inlet. "CFT" stands for the shoulders. Places were measured on the 3D model, in body axes.

| Station | Takes | Hook x, y, middle z (m) |
| --- | --- | --- |
| 1, 9 | One missile | ±4.97, 0.18, 2.45 |
| 2, 8 | One missile | ±3.72, -0.27, 1.95 |
| 3, 7 | Missiles, bombs, racks, Maverick, HARM | ±2.62, -0.31, 1.05 |
| 4, 6 | 370 gal tank, bombs | ±1.70, -0.17, 0.45 |
| 5 | 300 gal tank, jamming pod | 0, -0.66, 2.05 |
| 5L, 5R | HARM targeting system; targeting pod | ±0.70, -0.42, -1.75 |
| CFT | Conformal tanks | on the skin |

Two AIM-9X side by side on stations 3 and 7 make eight. No air force flies that on the F-16, which carries at most six, one to a
station. The game allows it and says so.

## Stores

| Store | Mass | Length, diameter (m) | Kind |
| --- | --- | --- | --- |
| AIM-9M | 190 lb | 2.87, 0.127 | Published [1] |
| AIM-9X | 186 lb | 3.02, 0.127 | Published [2] |
| AIM-120C | 356 lb | 3.66, 0.178 | Published [3] |
| GBU-12 | 510 lb | 3.28, 0.273 | Published [4] |
| GBU-24 | 2,315 lb | 4.39, 0.457 | Published [5] |
| GBU-31 | 2,036 lb | 3.88, 0.457 | Published [6] |
| GBU-38 | 558 lb | 2.35, 0.273 | Published [6] |
| GBU-54 | 580 lb | 2.45, 0.273 | Estimated: a GBU-38 with a seeker |
| MK-82 | 500 lb | 2.21, 0.273 | Nominal class; length estimated |
| AGM-65D | 485 lb | 2.49, 0.305 | Published [7] |
| AGM-88C | 800 lb | 4.17, 0.254 | Published [8] |
| Sniper | 446 lb | 2.52, 0.30 | Published [9] |
| LITENING | 440 lb | 2.20, 0.406 | Published [10] |
| Conformal tanks | 900 lb, 450 US gal | drawn from photographs | Published [11] |
| 370 and 300 gal tanks | 185 and 150 kg empty | 5.40, 0.67; 5.00, 0.60 | Volume published [12], the rest estimated |
| ALQ-184, HARM targeting system | 288 kg, 90 lb | 3.96, 0.33; 1.42, 0.20 | Estimated |

Racks: BRU-57 265 lb, published [13]. TER-9/A 93 lb, LAU-117 135 lb, LAU-118 120 lb and the twin rail 60 kg are estimated. Fuel weighs 6.7 lb
per US gallon. That gives 6,970 lb for all three tanks; [12] says 6,950.

1. <https://www.navair.navy.mil/product/AIM-9M-Sidewinder>
2. <https://www.navair.navy.mil/product/AIM-9X-Sidewinder>
3. <https://www.navy.mil/Resources/Fact-Files/Display-FactFiles/Article/2168352/aim-120-advanced-medium-range-air-to-air-missile-amraam>
4. <https://www.navy.mil/Resources/Fact-Files/Display-FactFiles/Article/2166820/>, <https://www.af.mil/About-Us/Fact-Sheets/Display/Article/104572/>; mass from Wikipedia
5. <https://en.wikipedia.org/wiki/GBU-24_Paveway_III>
6. <https://www.af.mil/About-Us/Fact-Sheets/Display/Article/104572/>
7. <https://www.af.mil/About-Us/Fact-Sheets/Display/Article/104577/agm-65-maverick/>
8. <https://www.af.mil/About-Us/Fact-Sheets/Display/Article/104574>
9. <https://www.af.mil/About-Us/Fact-Sheets/Display/Article/104527/sniper-pod/>
10. <https://www.acc.af.mil/About-Us/Fact-Sheets/Display/Article/199176/litening-iierat/>
11. <https://defense-update.com/?p=9959>, <https://en.wikipedia.org/wiki/Conformal_fuel_tank>
12. <https://aerospaceweb.org/aircraft/fighter/f16/>
13. <https://www.l3harris.com/sites/default/files/2022-06/bru-57-sell-sheet-sas-62121-v2-trp.pdf>

## What they do to the flight

`with_loadout()` changes a copy of the aircraft's configuration before the flight starts:

- **Mass**: stores and racks are payload; tanks add to the fuel. All fuel is one quantity, so tanks are not emptied first.
- **Drag**: each store adds its frontal area times a coefficient of 0.24 to 0.6, divided by the wing area, to `cd_zero`. **Estimated**: no
  drag index table was found. Four GBU-12 with tanks and pods add 0.015, which nearly doubles the clean value.
- **Limits**: with bombs, air-to-ground missiles or wing tanks the stores configuration switch belongs at CAT III. Pilots'
  forums give an angle of attack limit of 16 to 18 degrees instead of 25 and about 40 % less roll rate; Circuit uses 17
  degrees and 40 % (<https://forum.falcon-bms.com/post/93>, <https://forum.dcs.world/topic/216468-cat-iiii-loading>). Real wing
  tanks alone may be CAT I.
- **Take-off weight**: at most 42,300 lb, published [12]. The Air Force's sheet for the Block 50/52 says "around 39,000"
  (<https://www.shaw.af.mil/About-Us/Fact-Sheets/Display/Article/663884/f-16c-fighting-falcon/>). Heavier loadouts are marked as forbidden.

Not simulated: releasing or firing anything, seekers and lasers, the roll moment of an uneven load (the game only warns), the shift
of the centre of gravity, and structural limits with stores.

## Drawing

One mesh in body axes for `shaders/cockpit.mat`, which casts a shadow. Lengths and diameters are those above; noses, fins and bands were
drawn from memory of photographs. Yellow bands mean a live warhead, brown ones a rocket motor. The model's own stores were taken out
of its files (`docs/engineering/ASSET_PIPELINE.md`); its pylons stay when nothing hangs there.
