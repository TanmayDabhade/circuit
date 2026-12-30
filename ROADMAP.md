# Roadmap

Tasks for each version are in `docs/engineering/BACKLOG.md`. Each version is done when every criterion is demonstrated on macOS and Windows, by a test where one is possible.

## v0.0.1 Foundation

- [x] Window, renderer, sky, runway and F-16C on macOS
- [x] Simulation contracts compile and are tested without SDL or Filament
- [x] The macOS package runs from another folder without the repository
- [ ] The same on Windows: build, tests and package on a real machine

## v0.0.2 Aircraft rendering and camera

- Gear, gear doors, canopy, speedbrakes and leading-edge flaps move from state, matching the poses in `viper.rs`
- LOD0, LOD1 and LOD2 switch by size on screen with no visible jump in a recorded fly-by
- Chase, cockpit and fly-by cameras; none enters the ground or the airframe
- On-screen text for speed, altitude, heading and frame time
- Stencils on the right side of the fuselage are the right way up; they are upside down in the model
- Canopy and exhaust reviewed against reference photographs
- 60 fps at 1920x1200, balanced preset, on the development Mac, measured over 60 s

## v0.0.3 Flight dynamics and controls

- Forces and moments for the F-16C, C172S, F/A-18C and DA40NG replace the free fall
- The 22 reference scenarios run in CTest. Each matches the old simulator within the tolerances in the Codex handoff,
  or its deliberate difference is recorded
- Trimmed level flight holds altitude within 10 m for 5 minutes hands-off
- One minute of recorded input replays bit for bit
- Gamepad and joystick input with dead zones and response curves; never more than full deflection

## v0.0.4 Ground handling and takeoff

- Independent sprung wheels with braking and steering that respond to load
- Takeoff roll and liftoff speed within 10% of the published figure for each aircraft
- No contact is missed at 300 m/s descent (swept test)
- Landings and crashes are told apart by documented limits

## v0.0.5 Terrain

- Streamed terrain for one region, with physics and picture agreeing within 5 cm
- 30 minutes of flight without a frame over 50 ms caused by streaming, or growing memory
- Render origin follows the aircraft; no visible jitter 1,000 km from the start

## v0.0.6 Airport

- One complete airport, fictional like the terrain (decision 0006): runways, taxiways, signs, lights, buildings, approach guidance
- Night, dawn and dusk lighting
- Engine, wind and ground sounds

## v0.1.0 A complete circuit

- Start, taxi, take off, fly the pattern, land, taxi back and shut down, in the C172S and the F-16C
- A new player finishes a circuit using only what the program shows
- Signed and notarized macOS package and signed Windows package, installed on machines without developer tools
- One hour of play on each platform without a crash or a sanitizer finding
