# Ground model inputs

These are provisional simulation inputs. They are unsuitable for operating or maintaining a real aircraft.
Only numerical parameters were taken from the following public references. No external code or assets are required.

## Sources and differences

- **F-16C** uses the FlightGear F-16 Block 50 [mass data](https://github.com/NikolaiVChr/f16/blob/efde1c4108a963220cce5f6f76b1bfb7f15c02ac/Systems/jsb-mass-50.xml)
  and [contacts](https://github.com/NikolaiVChr/f16/blob/efde1c4108a963220cce5f6f76b1bfb7f15c02ac/Systems/jsb-ground-reactions.xml).
  Subtract the 8.5 inch centre station from wheel stations −3.02153 and 0.56097 m.
  Use a symmetric 2.35070 m track and centre the nose tire. Circuit's main wheel nodes are 1.72 m
  aft of the asset origin in the rest pose. Aligning that axle gives a centre offset of +1.37493 m
  along body Z. This leaves about 4 cm longitudinal mismatch at the nose. Steering limit 32°.
- **C172S** uses the [JSBSim C172R](https://github.com/JSBSim-Team/jsbsim/blob/498e1d0ce37b892dd0ee0d1836b1e15c6b8e963b/aircraft/c172r/c172r.xml)
  as a related-variant proxy. Nose, centre and main stations are −6.8, 39 and 58.2 inches.
  Track is 86 inches. The 10° steering limit describes direct steering. Ignore the tail skid.
- **DA40 NG** uses the [FlightGear DA40 NG](https://github.com/sryu1/DA40/blob/0d50a457edb203b9ac6058b41cac1b33922acf28/da40ng-jsb.xml)
  alpha model. Nose, centre and main stations are −3.03444, −1.642 and −1.25862 m.
  Track is 2.89214 m. Centre the nose wheel. The 360° caster designation is modeled as a freely
  aligning nose wheel with no pedal steering. Use differential braking. The source describes its
  yaw inertia as tuned for taxi behaviour.
- **F/A-18C** uses the [FlightGear Hornet](https://github.com/SammySkycrafts/F-18C/blob/a26d89f456a37ca96e45aa3b830ce0f07884f9e9/F-18-yasim.xml)
  for its springs and dampers only. The wheels stand where they do in Circuit's 3D model: wheelbase 5.42 m and track 3.11 m are
  published (`F18C.md`), and the mass centre, 0.80 m ahead of the main wheels, is estimated. Use the diagonal inertias from the [NASA F-18 HARV model mirror](https://github.com/jmoriarty221B/Thesis/blob/1f6508b8b30affc626eec2dfa72ac3f8247efa03/F-18%20HARV/References/NASA%20F-18%20Model/90471main_HARV_model.m)
  as a research-variant proxy. The Hornet reference provides relative spring and damping factors.
  For an initial SI estimate scale the F-16 coefficients by 16000/12000, the ratio of Circuit full
  masses, to preserve the vertical natural frequency and damping ratio of the combined springs.
  Borrow its grip limits. Match the old low-speed steering gain using atan(5.42 × 0.65 / 4).
  The mass-centre position, strut response, grip and steering need validation against F/A-18C data.

## Reproduction

| Type | Roll, pitch, yaw (slug ft²) | Spring nose/main (lbf/ft) | Damping nose/main (lbf s/ft) | Grip nose/main |
| --- | --- | --- | --- | --- |
| F-16C | 9007.5, 49956, 56770 | 17250/37500 | 4250/7500 | 0.6/0.8 |
| C172S | 948, 1346, 1967 | 1800/5400 | 600/1600 | 0.8/0.8 |
| DA40 NG | 900, 1200, 5000 | 4600/3400 | 800/1200 | 0.8/0.6 |
| F-22A | in `F22A.md` | those of the F-16C times 2.346 | the same | 0.6/0.8 |
| F-35A | in `F35A.md` | those of the F-16C times 1.828 | the same | 0.6/0.8 |
| F-15E | in `F15E.md` | those of the F-16C times 2.310 | the same | 0.6/0.8 |
| F/A-18C | 22632.6, 174246.3, 189336.4 | scaled above | scaled above | 0.6/0.8 |

Multiply inertia by 1.3558179483314 and map pitch, yaw, roll onto body X, Y, Z. Neglect cross products
of inertia. Multiply spring and damping values by 4.4482216152605 / 0.3048. Grip uses peak static
friction on a dry paved surface. Rolling resistance remains the profile's paved coefficient.
The common axle cornering slope uses the small-angle derivative of the
[JSBSim tire curve](https://github.com/JSBSim-Team/jsbsim/blob/498e1d0ce37b892dd0ee0d1836b1e15c6b8e963b/src/models/FGLGear.cpp),
0.06 × 2.8 × main grip × 180/π per radian. The combined tire force is capped at each wheel's own grip.
Full brake uses 90% of that grip. With all of it a touch of the pedals turned every jet around: the locked main wheels slid sideways
while the nose wheel still held. The share is estimated.

For physics-only profiles, place the origin at the horizontal mass centre. Use Circuit's loaded
origin height as the reference. At configured empty + payload + full fuel weight W, the nose carries
W × main aft distance / wheelbase and the mains split the rest. Add each static load divided by
its spring rate to the reference height for the unloaded wheel reach. Hold those lengths fixed
during fuel burn. Mass changes during flight, while mass centre and inertia remain fixed.

## Nose wheel of the jets

| Type | Most, degrees | Held straight from, knots |
| --- | --- | --- |
| F-16C | 32 | 70 |
| F/A-18C | 41 | 63 |
| F-22A | 45 | 68 |
| F-35A | 44 | 71 |
| F-15E | 41 | 73 |

- **70 knots for the F-16C:** pilots of simulators [quote its manual](https://forum.dcs.world/topic/218178-f-16-nose-wheel-steering-issues) so. Others
  say 50 to 80. The manual itself was not at hand.
- **The others are estimated:** the same share of their approach speed, because the rudder takes over where it has enough air. No published
  number was found for them.
- **Below that speed** the wheel turns only as far as a turn with 0.3 g sideways needs, atan(0.3 g L / v²) with the wheelbase L: all the way up
  to about 8 knots, 6 to 10 degrees at 20 knots. **Estimated.** With more the tire would skid.
- Real pilots switch the steering on and off and have two ranges, such as 16 and 75 degrees in the
  [F/A-18](https://forum.dcs.world/topic/178377-fa-18c-nose-wheel-steering). Here it does so by itself. Brakes and rudder steer at any speed.
