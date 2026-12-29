# Flight model of the Rust simulator

Everything needed to reproduce the old behaviour without the old repository. Transcribed from `flight.rs`, `aircraft.rs` and
`sim.rs` of the [Rust simulator](https://github.com/TanmayDabhade/flightsim/tree/42b3ad228dd80cccdd7b221553d5266519fce96e/game/src) at commit `42b3ad2`. This records what the old program did, **including its defects**; it is not a design for
the new one. Defect numbers refer to `docs/reference/KNOWN_DEFECTS.md`.

Units are SI and radians unless a name says otherwise. dt = 1/60 s, G = 9.81, rho0 = 1.225, KT = 1.94384 knots per m/s.
Frame: +X east, +Y up, -Z north, re-anchored under the aircraft each step. Rates w here use **pilot signs**: x nose up,
y nose right, z right wing down. `clamp(x, a, b)` limits x. `ease(c, t, r) = c + clamp(t - c, -r dt, r dt)`.

## Atmosphere

- density: `rho = 1.225 (1 - 2.2558e-5 h)^4.2559` below 11,000 m, else `0.3639 exp(-(h - 11000) / 6341.6)`; h is at least 0
- `sigma = rho / rho0`; speed of sound `a = sqrt(1.4 * 287.05 * max(288.15 - 0.0065 h, 216.65))`

## Lift

With trailing-edge flap `tef` and leading-edge flap `lef` in degrees:

- `flap_cl = tef * cl_per_deg`, `flap_clmax = tef * clmax_per_deg + lef / 25 * 0.2`, `flap_cd = tef * cd_per_deg`
- `base = cl0 + flap_cl`, `peak = cl_max + flap_clmax`, `stall = (peak - base) / cl_alpha`
- `neg_peak = -0.8 cl_max`, `neg_stall = (neg_peak - base) / cl_alpha`
- alpha > stall: `CL = max(peak - (alpha - stall) post_stall, 0.6)`
- alpha < neg_stall: `CL = min(neg_peak + (neg_stall - alpha) post_stall, -0.6)`
- otherwise: `CL = base + cl_alpha * alpha`

`stall_speed = sqrt(2 m G / (rho S (cl_max + flap_clmax)))`

## Drag

`CD = cd0 + gear * gear_pos + hook * hook_pos + flap_cd + CL^2 / (pi * oswald * aspect) + wave(Mach)`.
The gear term is absent for fixed gear. Wave drag: 0 below Mach 0.85; `wave_peak ((M - 0.85) / 0.25)^2` below 1.1; then falling
linearly to `wave_tail` at 1.6 and constant.

## Engines

Zero thrust with no fuel, but fuel flow does not depend on that. No spool-up.

- **Jet:** with an afterburner, `dry = min(thr / 0.9, 1)` and `burner = max((thr - 0.9) / 0.1, 0)`; otherwise `dry = thr`.
  Thrust `(dry * mil + burner * (ab - mil)) * sigma^0.7`.
  Fuel flow in kg/s `(tsfc_mil * dry * mil + tsfc_ab * burner * (ab - mil)) * sigma^0.7 / 3600` (P03)
- **Propeller:** `sp = max((sigma - 0.12) / 0.88, 0)`, thrust `thr * sp * min(static_thrust, efficiency * power / max(V, 1))`,
  fuel flow `bsfc * power / 1000 * thr * sp / 3600`

## Systems, each step, before motion

- elevator, aileron, rudder: `ease` to the stick at 6, 7, 5 per second
- throttle: `clamp(throttle + input * 0.6 dt, 0, 1)`; then `fuel = max(fuel - flow * dt, 0)`
- gear: `ease` at 1 / cycle_s; hook at 1 / 0.8
- Flaps without `auto`: `ease` to the selected angle at 6 deg/s
- Flaps with `auto`, where `a` is alpha in degrees, at least 0, and 0 on the ground:
  - `set` = a setting above 0 is selected and the speed is within its limit
  - manoeuvre flap `clamp((a - 2) 1.2, 0, 8)` below 250 kt, else 0
  - `tef` target `max(set ? selected : manoeuvre, gear_deg * gear_pos)`, at 15 deg/s
  - `lef` target `min(max((a - 3) 1.5, set or gear_deg * gear_pos > 1 ? 12 : 0), 25)`, at 20 deg/s

## In the air

f, u, r are the aircraft's forward, up and right directions. `V = max(|v|, 0.5)`, `q = rho V^2 S / 2`.

1. `alpha = atan2(-v.u, v.f)`, `beta = atan2(v.r, max(v.f, 1))`
2. lift acceleration `L = q CL / m`, for jets clamped to `[g_min G, g_max G]`; the drag polar uses the clamped CL
3. lift direction `ld` = u minus its part along v, normalized (u if degenerate, N06)
4. `acc = gravity + f T/m + ld L - v/|v| q CD/m - r q side sin(beta)/m`; load factor `(acc.u + G u.y) / G`
5. `v += acc dt`; later `position += v dt`

Rotation is commanded directly as rates; there are no moments of inertia.
`eff = clamp(V / ref_speed, 0.12, 1.5) (0.4 + 0.6 sigma)`, `roll_eff = min(eff, 1)`.

**Jets** (fly-by-wire):

- `pt = elev pitch_rate eff + turn compensation`
- `rt = ail roll_rate roll_eff + 0.07 rud eff`, `yt = rud yaw_rate eff + 2.2 beta eff`
- pt > 0 and alpha > alpha_max - 0.08: `pt *= max((alpha_max - alpha) / 0.08, 0)`
- pt < 0 and alpha < -0.2: `pt *= max((alpha + 0.3) / 0.1, 0)`
- pt > 0 and n > g_max - 0.8: `pt *= max((g_max - n) / 0.8, 0)`
- |alpha| > stall: `pt -= sign(alpha) (|alpha| - stall) 3.5`
- eff < 0.6: `pt -= 2.5 alpha (0.6 - eff)`

Turn compensation, with bank `b = |roll|`: `w = clamp((b - 0.09) / 0.35, 0, 1) clamp((1.92 - b) / 0.35, 0, 1)`; zero if w is zero.
`cos_gam = sqrt(max(1 - (v.y / V)^2, 0))`, `n = min(2.5, cos_gam / max(cos b, 0.05))`,
`corr = clamp(3 (n G - L) / (q/m cl_alpha), -0.5, 0.5)`, and if positive `corr *= clamp((stall - 0.035 - alpha) / 0.05, 0, 1)`.
Result `w max(1 - |elev| / 0.3, 0) (acc.ld / V + corr)`.

**Propeller aircraft:**

- `pt = acc.ld / V + eff (elev pitch_rate - stability (alpha - trim_alpha))`
- `rt = ail roll_rate roll_eff + 0.1 rud eff`, plus `clamp(40 beta (alpha - stall), -1.5, 1.5)` beyond the stall
- `yt = rud yaw_rate eff + 2.2 beta eff - 0.08 ail eff`
- trim: `k = tef / largest flap angle`, `v = trim_kt + (approach_kt - trim_kt) k` in knots,
  `trim_alpha = (2 m G / (rho0 v^2 S) - cl0 - flap_cl) / cl_alpha`

**Both:** within 3 s of liftoff, with `x = t / 3` and `k = x^2 (3 - 2x)`, pt is limited to +-(0.182 + 1.5 pitch_rate k) and the pitch
gain is 2.5 + 4.5 k; later it is 7. Then
`w.x += (pt - w.x) min(gain dt, 1)`, `w.y += (yt - w.y) min(4 dt, 1)`, `w.z += (rt - w.z) min(9 dt, 1)`.
The attitude turns by (w.x, -w.y, -w.z) dt in body axes.

## On the ground

Speed, heading and pitch only; roll is zero and height follows the ground. Alpha is the pitch angle.

- `L` and `D` accelerations as above with `CL(pitch)`; `mu` is `mu_paved` or `mu_rough`
- `rolling = mu max(G - L, 0) + scrub V / (1 + (V / 10)^2)`
- `V = max(V + (T/m - D - rolling - (brake ? brake : 0)) dt, 0)` (P05)
- `steer = clamp(rud + 0.5 ail, -1, 1)`, heading rate to the right `steer * steer_gain * min(V / 4, 1) / (1 + V / 22)`
- rotation speed `max(1.1 vs, 0.95 vlof)` at sea-level density, vs from `cl_max + flap_clmax`, vlof from `CL(max_pitch)`
- pitch-rate target: `0.14 elev` if V > 0.85 rotation speed and elev > 0; else -0.09 if pitch > 0; else 0.
  `w.x += (target - w.x) min(3 dt, 1)`, pitch limited to [0, max_pitch]
- horizontal velocity is `V cos(pitch)` (N03)
- **liftoff** when `L > 1.02 G` and elev > 0 (P06): roll 0, yaw and roll rates 0, velocity horizontal at V

**Touchdown** when the wheels are below the surface at the end of a step (N08): roll 0, pitch at least 0, speed along the
heading kept, everything else dropped. It is a crash off a runway, with gear_pos < 0.97, sink above `fpm`, bank above
`bank_deg` or nose below `-nose_deg`. Propeller aircraft also break beyond 1.5 times their g limits.

## Aircraft data

| Parameter | f16c | f18c | c172s | da40ng |
| --- | --- | --- | --- | --- |
| Model | jet | jet | propeller | propeller |
| empty, payload, fuel (kg) | 8570, 255, 3175 | 10400, 670, 4930 | 767, 138, 145 | 900, 211, 89 |
| S (m²) | 27.87 | 37.16 | 16.2 | 13.54 |
| cl_alpha, cl0 | 3.6, 0.05 | 4.0, 0.05 | 4.9, 0.30 | 5.0, 0.25 |
| cl_max, post_stall | 1.25, 2.4 | 1.40, 2.4 | 1.55, 3.0 | 1.55, 3.0 |
| cd0, oswald, aspect | 0.0175, 0.8, 3.2 | 0.020, 0.8, 3.5 | 0.029, 0.75, 7.32 | 0.022, 0.8, 10.5 |
| drag of gear, hook | 0.012, 0.0005 | 0.012, 0.0005 | 0, 0 | 0, 0 |
| wave_peak, wave_tail | 0.032, 0.024 | 0.035, 0.025 | 0, 0 | 0, 0 |
| side | 0.6 | 0.6 | 0.6 | 0.6 |
| mil, ab (kN) | 76, 131 | 98, 158 | | |
| tsfc_mil, tsfc_ab (kg/(N h)) | 0.0775, 0.19 | 0.0826, 0.1886 | | |
| power (kW), static thrust (N) | | | 134, 1700 | 125, 2100 |
| efficiency, bsfc (kg/(kW h)) | | | 0.62, 0.27 | 0.78, 0.23 |
| flap settings (deg at kt limit) | 0 | 0, 30 at 250, 45 at 250 | 0, 10 at 110, 20 at 85, 30 at 85 | 0, 20 at 108, 42 at 91 |
| takeoff setting (index) | 0 | 1 | 1 | 1 |
| cl, clmax, cd per degree | 0.0125, 0.015, 0.0005 | 0.01, 0.011, 0.0007 | 0.02, 0.015, 0.001 | 0.0145, 0.011, 0.0007 |
| auto flaps, gear_deg | yes, 20 | yes, 0 | no, 0 | no, 0 |
| gear cycle (s), limit (kt) | 3.0, 300 | 2.2, 250 | fixed | fixed |
| g_max, g_min | 9, -3 | 7.5, -3 | 3.8, -1.52 | 3.8, -1.52 |
| alpha_max (deg), vne (kt) | 25, 800 | 24, 750 | none, 163 | none, 178 |
| roll, pitch, yaw rate (rad/s) | 4.7, 1.05, 0.4 | 3.8, 0.95, 0.4 | 1.2, 0.95, 0.5 | 1.35, 1.0, 0.5 |
| ref_speed (m/s) | 85 | 85 | 50 | 55 |
| stability (1/s), trim (kt) | | | 3.0, 100 | 3.0, 120 |
| mu paved, rough | 0.02, 0.1 | 0.02, 0.1 | 0.02, 0.08 | 0.02, 0.08 |
| scrub, brake (m/s²), steer gain | 0.03, 5.0, 0.65 | 0.03, 5.0, 0.65 | 0.03, 3.5, 0.8 | 0.03, 3.5, 0.8 |
| max_pitch (deg) | 13 | 12 | 12 | 11 |
| touchdown fpm, bank, nose (deg) | 800, 12, 4 | 900, 12, 4 | 700, 10, 3 | 700, 10, 3 |
| approach (kt), origin height (m) | 150, 1.6 | 135, 1.6 | 65, 1.6 | 70, 1.6 |

These numbers were tuned to match published performance and are not manufacturer data.
