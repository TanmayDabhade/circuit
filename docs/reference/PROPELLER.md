# Propeller performance

The production approximation uses advance ratio J = V / (n D), with airspeed magnitude V in m/s,
reference shaft rate n in revolutions per second and propeller diameter D in metres. It assumes axial
flow near trim. Fixed reference RPM omits the actual governor and fixed-pitch RPM dynamics.

- C172S uses the related C172R model as a proxy. The JSBSim [propeller](https://github.com/JSBSim-Team/jsbsim/blob/498e1d0ce37b892dd0ee0d1836b1e15c6b8e963b/engine/prop_Clark_Y7570.xml)
  has a 75 inch diameter (1.905 m). The [engine](https://github.com/JSBSim-Team/jsbsim/blob/498e1d0ce37b892dd0ee0d1836b1e15c6b8e963b/engine/engIO360C.xml) lists 2700 RPM.
- DA40 NG uses 1.90 m and the configured 2300 RPM maximum from the FlightGear [MTV-6-R model](https://github.com/sryu1/DA40/blob/0d50a457edb203b9ac6058b41cac1b33922acf28/Engines/MTV-6-R.xml).

The static caps (1875 and 2200 N) and climb efficiencies (0.70 and 0.58) are simulation fits to the
[recorded performance targets](FLIGHT_PERFORMANCE.md). The fit interpolates between climb and cruise
efficiency over J = 0.55 to 0.95 and holds endpoint values outside this range. Static thrust limits the
low-speed power expression. Fuel flow still follows shaft power. The legacy fixture adapter retains
its original constant efficiencies and static caps. No recorded samples changed.

At sea level, still air, full fuel and payload adjusted to reach the listed mass, use full throttle,
back stick and the configured takeoff flaps. Measure roll to first wheel release with all wheels unloaded.
For climb, scan clean excess power divided by weight at 0.25 m/s intervals from 25 to 90 m/s below stall angle.
This estimates steady climb. A flown trajectory and independent flight manual validation remain outstanding.

| Aircraft | Mass kg | Roll target m | Climb target ft/min |
| --- | ---: | ---: | ---: |
| C172S | 1157 | 293 | 730 |
| DA40 NG | 1310 | 397 | 651 |
