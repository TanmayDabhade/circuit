# The aircraft carrier

A ship after the Nimitz class sails off Sterling Naval Air Station. Its deck is solid and carries along what stands on it; four wires stop
an aircraft by its hook, and a landing light and the needles of the head-up display show the glide slope. Numbers are labelled as in
`README.md`; **estimated** means chosen here, without a source for the number.

## Ship

| Number | Value | Kind |
| --- | --- | --- |
| Length overall | 1,092 ft (333 m) | Published [1] |
| Length at the water | 1,040 ft | Published [1] |
| Width of the flight deck | 252 ft | Published [1] |
| Beam at the water | 134 ft | Published [1] |
| Deck above the water | 60 ft | Published as 57 ft [1] and about 65 ft [2], depending on load; we take a value between |
| Landing area turned to port | 9 degrees | Published [3]; other sources say 9.5 to 10 |
| Width of the landing area between its lines | 80 ft | Estimated |
| Plan of the deck, island, lifts, catapults, hull | `world/carrier.cpp`, `world/carrier_mesh.cpp` | Estimated from photographs, fitted to length and width |
| Speed | 25 knots | Estimated. The air is still here, so all the wind over the deck comes from the ship |
| Course | from map km 470, 455 towards 170 degrees | A choice: open water for six hours and more, tested |

The ship is where its course puts it at the time since the start of the flight. Going back to the start puts the ship back too.

## Wires and hook

| Number | Value | Kind |
| --- | --- | --- |
| Wires | 4, 40 ft apart | Published [3]. One source gives 60 ft for all four together, which does not fit |
| First wire | 170 ft from the stern along the landing area | Estimated |
| Way to a stop | 344 ft | Published [4]: Mk 7 Mod 3, 50,000 lb at 130 knots |
| Height of a wire | 2 to 5.5 in | Published [5]; a hook up to 5.5 in above the deck catches |
| Hook meets the deck | 230 ft from the stern | Derived: between the second and the third wire |
| Hook over the stern | 14 ft | Derived: 230 ft x tan 3.5 degrees |
| Sink the gear of the F/A-18C takes | 24 ft/s (1,440 ft/min) | Published, weak: a summary about the F/A-18E [6]. Before: 900 ft/min, transcribed |

Speed, slip and sink are measured against the deck. An aircraft slows down evenly, by v^2 / (2 x 344 ft). With the nose up the hook is lower than
the wheels, so it may catch before they touch. This holds for the cables on runways too.

## Catapults

| Number | Value | Kind |
| --- | --- | --- |
| Catapults | 2 over the bow, 2 over the landing area | Number published [1], places estimated |
| Power stroke | 310 ft | Published [10]: C-13-1, 309 ft 8 3/4 in |
| The most it gives | 80,000 lb at 140 knots | Published [11] |
| Speed through the air at the end | 1.2 times the stall speed at this weight | Estimated. 144 knots with missiles, 173 at 51,900 lb |
| Pull | even along the stroke | Estimated; real ones pull harder at first |
| Taking hold | nose wheel within 1 m along and 0.75 m beside the shuttle, within 10 degrees, slower than 2 m/s | Estimated |
| Launch | after 2 s of full throttle with free brakes | Estimated, in place of the signals between pilot and crew |

A real crew sets the catapult for the weight; here the simulation does. Only the F/A-18C has a launch bar (`launch_bar` in `aircraft.cfg`).
The bar holds the nose down during the stroke. After it the pilot has to pull: the jet then sinks 1 to 2 m and climbs. A real Hornet raises
its nose by itself; ours flies into the sea if nobody pulls.

With `--start carrier`, or START on the launch screen, a flight begins on the starboard bow catapult.

## Landing light

| Number | Value | Kind |
| --- | --- | --- |
| Glide slope | 3.5 degrees above the deck | Published [7] |
| Cells | 12 over 1.7 degrees, the lowest red | Published [8]; that two are red is estimated |
| Green lights beside it | 10 | Published [8] |
| Size | cells 0.3 m apart | Estimated, larger than real so that it can be read on a screen |
| Place | 135 m from the stern, outside the port edge | Estimated |
| Height of its middle | 1.3 m above the deck | Derived: for an eye 4.6 m above and 10.5 m ahead of the hook, both estimated from our F/A-18C |

The pilot sees one amber light, the ball. Level with the green ones it means on the slope, above them too high, below them too low, red far too low.

## Needles

With the hook down and the ship nearer than the airport of the flight, the head-up display shows the ship instead of the runway. The bars measure
at the end of the hook. Full deflection is 6 degrees to the side and 1.4 in height, received within 20 degrees and 20 NM. Only the
range has a source [9]; the angles are estimated.

## Escorts

Three destroyers and a cruiser sail along on fixed stations. They are scenery, but solid: who flies into one crashes, and one cannot land on
it. Their weapons are not shown. Code: `world/escorts.cpp`.

| Number | Value | Kind |
| --- | --- | --- |
| Destroyer, after the Arleigh Burke class, Flight IIA | 509.5 ft long, 66.5 ft wide | Published [13]. The Navy's fact file gives 59 ft, the beam at the water |
| Cruiser, after the Ticonderoga class | 567 ft long, 55 ft wide | Published [14] |
| Hulls, superstructures, funnels, masts, radar faces | `world/escorts.cpp` | Estimated, from memory of photographs; none could be opened from here |
| Plane guard | 0.75 NM behind the carrier and 280 m to port | Distance from a forum [15], weak. To port because the approach comes from the other side |
| The others | 1 to 1.8 NM from the carrier | Estimated, much nearer than real ones, which keep 5 to 10 miles away [15] and would hardly be seen |
| Numbers on the bows | 59, 81, 96, 103 | A choice, without reference to what these ships do |

## Grades

The logbook grades a pass at the ship instead of scoring it as a landing on a runway, where a firm touchdown costs points: nobody flares
over a deck. The limits are **estimated**; the worst of the three decides.

| Grade | Navy's points [12] | Ours | Wire | Sink | From the centreline |
| --- | --- | --- | --- | --- | --- |
| Perfect (the Navy's underlined OK) | 5 | 1,000 | 3 | 2.5 to 4.5 m/s | up to 1 m |
| OK | 4 | 800 | 2 or 3 | 2 to 5.5 m/s | up to 2.5 m |
| Fair | 3 | 600 | 2 to 4 | 1 to 6.5 m/s | up to 5 m |
| Bolter: no wire | 2.5 | 500 | | | |
| No grade | 2 | 400 | any | harder or softer | farther |

A real officer grades the whole approach, we only its end. A wave-off (1 point) is not noticed, and a cut pass (0) is a crash here.

## Not simulated

Steam, blast deflectors that rise, the sound of the catapult, wind, waves that move the ship, the burble behind it, an officer who talks the pilot down, aircraft on deck, a bolter's
Steam, blast deflectors that rise, the sound of the catapult, wind, waves that move the ship, the burble behind it, an officer who talks the pilot down, other ships and aircraft on deck, a bolter's
touch on the throttle, and a tower on the ship. One can taxi off the edge.

## Sources

1. https://en.wikipedia.org/wiki/Nimitz-class_aircraft_carrier and https://man.fas.org/dod-101/sys/ship/cvn-68.htm, as quoted by a search; the
   pages themselves could not be opened from here.
2. https://www.slashgear.com/1632790/aircraft-carrier-flight-deck-height/. Weak.
3. https://www.seaforces.org/usnships/cvn/Nimitz-class.htm, https://www.navalgazing.net/Main/The-Nimitz-Class and
   https://militarymachine.com/how-aircraft-carriers-launch-recover-jets, as quoted by a search.
4. https://navyaviation.tpub.com/14310/css/Table-3-1-Leading-Particulars-Of-Mk-7-Mod-3-Recovery-Equipment-75.htm
5. https://apps.dtic.mil/sti/tr/pdf/AD0864089.pdf or https://apps.dtic.mil/sti/tr/pdf/AD0838726.pdf: the search did not say which.
6. https://findtube.ai/video/v2xaCBf4WNI. A summary of a video. An airline pilots' forum gives 1,800 ft/min for navy aircraft.
7. https://www.airspacemag.com/how-things-work/the-meatball-8421491/
8. https://navyflightmanuals.tpub.com/P-1211/Improved-Fresnel-Lens-Optical-Landing-System-Iflols-P-12110021-21.htm
9. https://navyaviation.tpub.com/14342A/Automatic-Landing-System-238.html
10. https://navyaviation.tpub.com/14310/css/Chapter-4-Steam-Powered-Catapults-135.htm
11. https://en.wikipedia.org/wiki/Aircraft_catapult, as quoted by a search.
12. https://navyflightmanuals.tpub.com/P-1238/Grading-Passes-19.htm, as quoted by a search.
13. https://www.navy.mil/Resources/Fact-Files/Display-FactFiles/Article/2169871/destroyers-ddg-51/ and
    https://www.surflant.usff.navy.mil/Organization/Operational-Forces/Destroyers/USS-Forrest-Sherman-DDG-98/About-Us/, as quoted by a search.
14. https://www.seaforces.org/usnships/cg/Ticonderoga-class.htm, as quoted by a search.
15. https://forum.dcs.world/topic/213043-need-help-carrier-task-group-formations, as quoted by a search.
