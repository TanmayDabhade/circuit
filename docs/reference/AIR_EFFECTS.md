# What the air shows around a jet

What `game/moist_air`, `game/air_trail` and `game/air_effects` compute and `shaders/trail.mat`, `flame.mat`, `wing_mist.mat` and
`shock_cone.mat` draw. It is only seen: the simulation knows nothing of it. **Published** and **estimated** as in `README.md`.

| What | When | Where |
| --- | --- | --- |
| Flame of the afterburner | Last tenth of the throttle, where the simulation adds wet thrust. Below it only the nozzle glows | `nozzle.*` in `aircraft.cfg` |
| Vortices | The pressure in their cores is low enough for water to condense | Wing tips; also the strakes of the F-16C and F/A-18C |
| Mist over the wings | The same over the upper side, which needs a harder turn | `wing.*` in `aircraft.cfg` |
| Cone of mist | Mach 0.95 to 1.11 in moist air, for about four seconds | Around the wings |
| Contrails | Criterion of Schmidt and Appleman: from about 9,900 m (32,000 ft) at -49 C | Each nozzle |
| Smoke | Behind a training missile in flight, with the flame of its motor | `AirCombat::missile`, which is only read |

Other players' jets show the same, from the state that arrives over the network. It has no fuel, so a jet without fuel but with the lever
forward still shows a flame to others.

## Water in the air

- Saturation pressure over water: Magnus formula with the numbers of the WMO, 611.2 Pa exp(17.62 t / (243.12 + t)) [1]. Published.
- Temperature and pressure: the standard atmosphere of the simulation.
- Relative humidity: **estimated**, 50 % at the ground under a clear sky and up to 80 % under many clouds, rising to the base of the clouds,
  40 % high above them. So mist is rare under a clear sky and common below broken clouds.
- Where the flow lowers the pressure, air cools as it does without exchange of heat, and what is above saturation becomes mist. Real
  drops need time to grow, so this is an upper limit.

## Load at which it starts, 500 m high at 220 m/s

Derived from the program, for an F-16C of 11 t and an F-15E of 20 t.

| Clouds | Vortices | Mist over the wings |
| --- | --- | --- |
| Clear | 3.8 to 4.0 g | 6.9 to 7.6 g |
| Few | 3.1 to 3.2 g | 4.5 to 5.1 g |
| Scattered | 2.8 to 2.9 g | 3.6 to 4.0 g |
| Broken | 2.3 to 2.4 g | 2.4 to 2.7 g |

The pressure on the upper side is taken as 0.55 of the lift, and the core of a vortex as 3 % of the span wide. Both are **estimated**.

## Cone

The cone shows while the jet passes the speed of sound in moist air and is gone once the whole flow is supersonic. It also fades after three
to five seconds if the speed stays there, because in photographs and films it lasts a moment: **estimated**. It comes back when the jet
leaves that range and returns, also while slowing down. High up the air is too dry for it.

## Contrails

The exhaust mixes with the air along a straight line of vapour pressure over temperature. Its slope is 1.25 x 1004 x p / (0.622 x 43.2e6
x (1 - 0.3)): 1.25 kg of water from each kg of kerosene, 43.2 MJ/kg, and 0.3 of it pushing the aircraft (estimated). If the line crosses
saturation over water, there is a contrail [2, 3]. It starts about 60 m behind the aircraft, grows and fades over 90 s. In real air that is
moist enough for ice it can stay for hours.

## Flame

Bright diamonds stand where the pressure of the jet swings about that outside [4]. Here they are 1.2 nozzle diameters apart. On the
F-22A the flame turns with the flaps of the nozzle (`nozzle.surface`), up to 20 degrees up or down with the stick. Colours, length
(7.5 nozzle diameters) and brightness are **estimated** from the look of photographs. By day one sees through it.

## Drawing

- A trail is a row of boxes. Each pixel adds up a bell-shaped density along the line of sight exactly, so pieces join without seams and one
  can fly through them. Places are kept in ECEF.
- Flame and wing mist are marched, 30 and 20 steps, in a box that covers little more than themselves. The cone is 12 thin shells.
- None of it has depth that other transparent things could be sorted by. So the order is fixed: contrails seen from below the clouds,
  clouds, everything else here, the canopy, the displays and the head-up display. Smoke behind a cloud therefore shows in front of it.
- It throws no shadow. In the dark the flame lights what is behind the nozzle, through things too: this light has no shadows.

## Sources

1. WMO, Guide to Instruments and Methods of Observation (WMO-No. 8), annex on formulas for humidity.
2. U. Schumann, On conditions for contrail formation from aircraft exhausts, Meteorologische Zeitschrift 5 (1996), 4 to 23.
   https://doaj.org/article/1008ca67621e41bdb3df6e6603af2e22 (abstract read, not the paper)
3. Contrails, Comptes Rendus Physique 6 (2005). https://comptes-rendus.academie-sciences.fr/physique/item/10.1016/j.crhy.2005.05.002.pdf
4. https://en.wikipedia.org/wiki/Shock_diamond
