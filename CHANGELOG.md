# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/); versions follow semantic versioning.

## [Unreleased]

### Added

- A download page for players, which offers the package for the computer it is opened on, and a workflow with which the owner publishes
  a version: Actions, Release, Run workflow. One Mac package now serves Apple silicon and Intel. Nothing is published yet.
- The licence lets players download, install and play the versions that the owner publishes.
- The air shows what a jet does: a flame with bright diamonds in full afterburner, vortices from wing tips and strakes, mist over the
  wings in hard turns, a cone of mist near the speed of sound, contrails above about 32,000 ft, and a trail of smoke behind a training
  missile. They depend on speed, load, height and how moist the air is, so choose more clouds to see more. Other players show them too.
- Multiplayer. On the new ONLINE page, one player hosts a game and sends the invitation, a short code, to friends, who paste it and join.
  Games in the same network are listed without one. Everybody chooses the blue or the red team. In flight there are the others'
  aircraft with moving gear and flaps, their names, their places on the map, messages (Enter to all, Y to the team, F5 to F8 for quick
  calls), the roster with the best landings (Tab), and a tower that knows about them. Players cannot collide with or hit each other.
- Voice radio with others. Hold `C` and talk; `L` or a click on the panel at the left edge changes between the squad's channel, four
  private ones and off. The panel shows who is on which channel and who speaks. The engine gets quieter while somebody does. Choose the
  microphone under Setup. Everybody in a game needs this version.
- Invitations work over the internet where the host's router opens a port when asked, by UPnP or NAT-PMP. For others there is
  `--public-address`.
- Fly to any airfield. Click it on the map (M), then **SET DEST**. The game suggests a route: into the traffic pattern at 45 degrees from
  the side it lies on, or straight in when the jet already comes from there, high enough over the hills. Change it with **PATTERN** and
  **STRAIGHT IN**. The route is on the map, on the navigation displays and the head-up display of all five jets, and in the line at
  the top, which goes on to guide the landing there. The tower and the logbook follow to the new airfield.
- Starting the engine. Choose **Parked, engine off** as the start, go into the cockpit (9) and click the switch that the line at the top
  names. Half a minute later the engine idles; gauges, displays and sound come up with it. The same switch shuts it down, standing on
  the ground.
- More switches in the cockpits work: the parking brake, which lets go when the throttle goes forward (all but the F/A-18C), the knob for the lit letters on the
  panels (F-16C, F-22A, F/A-18C, F-15E) and the flap switch of the F/A-18C.
- A round map at the upper left, with the heading up: compass, airfields, other aircraft, the ship and the route, and below it speed,
  altitude and the way to the next point. N changes its range from 5 to 80 miles, or puts it away.
- Three destroyers and a cruiser sail with the carrier. One follows behind as the plane guard. They are solid, so keep clear of them.
- Grades for landings on the carrier, on the scale of the Navy: perfect, OK, fair, bolter and no grade, by wire, sink and line. The
  screen and the logbook name the grade; before, a good trap scored like a bad landing.
- Catapults on the carrier. Choose the F/A-18C and START: ON THE CARRIER on the launch screen, or click the ship on its chart
  (`--start carrier`). Full throttle with the brakes off fires the catapult after two seconds; then hold Down to climb. After a landing
  one can taxi to a catapult and fly again.
- Parallel runways and end links at 12 airfields. All 22 gain maintenance bays, operations buildings, perimeter fencing, service vehicles, green taxi lights and weathered concrete.

- An aircraft carrier under way off Sterling Naval Air Station, to land on with the F/A-18C: a solid deck that moves, four wires, a
  landing light whose ball shows the glide slope, lights for the night and a wake. It is on the map as CVN. With the hook down
  and the ship nearer than the airport, the head-up display and the line at the bottom lead to it.
- Life on the land: woods, hedgerows, single trees, farms, and villages with a church at road crossings, whose windows are lit at
  night. Country roads, and small hills between the airports. The quality level sets how far away they show; on high, trees and
  houses throw shadows. One can fly through them.
- Clouds that one can fly around, into and above. Their light follows the sun, and they shade the ground. Choose clear, few,
  scattered or broken clouds under Setup (`sky.clouds` in the settings file).
- Spoken tower clearances, pull-up warnings, acquisition tone and a simulated incoming radar lock alert.
- Speed brakes and arresting hooks on all five jets: in flight, on the model and in the cockpit. `K` opens the brake, `J` or the HOOK
  switch lowers the hook. Military runways have a cable near both ends, marked by yellow discs, that stops an aircraft within 1,200 ft.
- The F-15E Strike Eagle can be flown. Its model is made in code (`tools/make_f15e.py`), with conformal tanks and room for two. Its front
  cockpit has two 6 in displays with a colour one between them. Eleven stations carry up to twelve bombs, a targeting and a
  navigation pod. Choose it on the launch screen or with `--aircraft f15e`.
- A tap of Space in flight starts a training pass and requests one shot through lock and bay opening.
- Guided bomb training with marked targets, bay release, individual rack depletion and hit feedback.
  A spoken release call and white tracking ring distinguish a drop from a powered missile launch.
- Air combat training for all five jets with missile selection, lock and release cues, and live stores counts.
- The F-35A Lightning II can be flown. Its model is made in code (`tools/make_f35a.py`). Its cockpit has one 20 x 8 in touch display with
  four pages, few switches and no head-up display: the symbols are in the visor of the helmet and turn with the head. Its bays open on
  `O`, and it carries up to six 2,000 lb bombs. Choose it on the launch screen or with `--aircraft f35a`.
- The F/A-18C Hornet can be flown. Its model is made in code (`tools/make_f18c.py`). Its cockpit has three colour displays, the up-front
  control with its keypad, digits for engines and fuel, round standby instruments and a stick between the knees that moves. Nine
  stations take, among others, Harpoon, Sparrow, JSOW, HARM and the ATFLIR pod. Pick it on the launch screen or with
  `--aircraft f18c`.
- The F-22A Raptor. Its model is made in code (`tools/make_f22a.py`): moving surfaces and nozzles, gear with doors, and weapon bays that
  open and shut on `O`. It has its own cockpit with five colour displays whose keys choose the page, two throttles and a wide
  head-up display, and its own stores: AIM-120C, AIM-9, GBU-32 and GBU-39 inside, tanks and rails outside. Pick it on the
  launch screen or with `--aircraft f22a`.
- Help to find the runway. The head-up display shows a diamond on the touchdown point, a caret towards the runway, its distance
  and the bars of an instrument landing system. The tower says in the air where the runway is.
- Approach lights before every runway, and edge lights that can be seen from the side. By day the lights are ten times as bright.
- Fields and hedges on farmland, mown grass around airfields (gravel in the desert), and taxiways and aprons of concrete.
- A visor on the pilot's helmet. `V` in the cockpit moves it; down, as at the start, it takes the reflections and the tint of the
  canopy out of the view. Under Setup it can be clear or tinted, which darkens the view too.
- In the cockpit view the aircraft sounds as under a helmet with earphones: quieter, with hardly any hiss. The radio opens with
  a short hiss when the tower answers.
- On a Mac with macOS 14 or later the pilot's head can follow the player's, by the motion sensors in AirPods Pro, AirPods Max,
  AirPods 3 and later and some Beats. Switch it on under Setup, "Headphones turn head"; 1 to 4 says how much farther the
  pilot turns. `R` in the cockpit makes the present direction ahead. `tools/dev run` without options now
  starts Circuit as the Finder does, because macOS keeps the sensors back from a program started in a terminal. The log and a
  message in flight say what head tracking is waiting for, and a stuck connection is begun again after 30 seconds.
- A new launch screen over the whole window: a map of all airfields with a picture and the data of the chosen one; the
  F-16C as a 3D model that turns under the mouse, with eight mission loads and a choice for each station; the pilot's page
  with sorties, flight time, landings and a grade from Q-1 to Q-3; and the settings. It still loads no world. An aircraft
  that is too heavy cannot take off.
- A logbook, `logbook.cfg` beside the settings, that every flight is written into.
- A map tablet on the left side, on key M: an area chart with relief, airfields of both sides and the own aircraft, a
  diagram of each airfield with its runway, taxiways, stands and hangars, and its data. Drag it, zoom with the wheel, click an
  airfield for bearing, range and time to go; Shift+M turns the pages. Zeros have a stroke, as on military displays. Other
  players will appear on it once the game has a multiplayer mode.
- F-16C loadouts: missiles, laser and satellite-guided bombs, Maverick, HARM, external and conformal tanks and pods on eleven
  stations. `--loadout` takes a preset or a list of stations. Weight, drag, fuel and the CAT III limits change how it flies,
  and the left display in the cockpit lists what hangs where. Nothing can be released yet.
- F-16C: gear bays cut into the fuselage, doors that open first and close flush, new legs that disappear completely, a nose
  wheel that turns flat, and tail surfaces, ventral fins and pylons with a real section instead of boards.
- A solid F-16C cockpit, built in code from published sizes and a drawing of the Block 50/52: 943 plates, switches, knobs and
  legends, working round instruments, displays and a head-up display that lies on the world. Stick, throttle, pedals, toe
  brakes and gear handle move with the controls. Click a switch to work it, or the gear handle to move the gear.
- The pilot's head turns with the mouse, leans with W A S D Q E, looks closer with the wheel and recentres with R.
- The canopy no longer throws a shadow like a solid body.
- A launch screen of its own: choose one of 22 airports, the aircraft, the start, the time of day, graphics and sound, and
  only Fly loads the airport and the world. Graphics now apply to the next flight, not the next launch. Esc in a flight
  offers to start again or to leave the flight for the launch screen. `--airport IDENT` chooses an airport too.
- C172S and DA40 NG thrust now uses advance ratio with separate climb and cruise efficiency.
- A movable flight display shows attitude, true heading, ground speed, altitude, vertical speed, throttle, gear and fuel.
- Back stick raises the nose at takeoff speed while the main wheels still support the aircraft.
- Deployed wheels support taxi, pedal steering, independent main brakes and rolling touchdown.
- Three-wheel suspension solver with separate contact heights and normal loads for headless tests.
- A tire-force solver limits steering and differential braking by wheel load and grip.
- Headless ground response combines suspension and tire forces in ECEF using a caller-supplied rig.
- Dry standard atmosphere for geopotential heights from sea level through 20 km. The game uses it at the aircraft's height.
- Air-relative lift, drag, stall, flap scheduling and sideslip forces for configured wings.
- Jet and piston thrust, fuel consumption and payload-dependent acceleration. Wet TSFC applies to incremental thrust (P03).
- Keys for throttle, flaps, gear and wheel brakes, listed by `--help`. The throttle moves with simulated time, not with frames.
- `--record` and `--replay` save and repeat the flight controls of every simulation step.
- Chase, cockpit and fly-by cameras on 8, 9 and 0, and as `--view` names. The inspection camera follows the aircraft.
- The generated world is drawn: terrain, sea, beaches, forests, snow and the pavement of 22 airports, to the horizon.
  Flights start at Halden Air Base (BHAL), runway 09. Recordings made before cannot be replayed.
- `--start air` begins in trimmed level flight towards the runway, so the F-16C can be flown before it can take off.
- Landing gear, gear doors and flaps of the F-16C move with the simulation.
- Gamepads and joysticks, with a dead zone and a softer response around the middle. No device has been tried by a person yet.
- `--time HH:MM` sets the time of day, with dawn, dusk and night. Away from airports nights are very dark.
- Engine, wind and wheels can be heard, computed from the flight. `sound.volume` in the settings file sets the loudness.
- A tower on T: taxi, takeoff, landing and the way back to a stand, turn by turn. `--start stand` begins on the apron.
- The F-16C is drawn with fewer triangles when it is small on the screen, without a visible change.
- The stencils and the star on the right side of the F-16C's fuselage are the right way up, and "NO STEP" on its wings is
  no longer mirrored.
- A menu at the start and on Esc, for keyboard and mouse: where and when to fly, the keys, sound, graphics and fullscreen.
  Changes are saved. Esc no longer quits. Options that choose a flight, such as `--start`, skip the menu.
- Airports have hangars and a control tower.
- Airports have taxi lines, holding positions, stand numbers and signs that are lit at night.
- Airports have lights: runway edges, thresholds and centrelines, taxiways, and a PAPI that shows the glide path.
- Text on the screen: speed, height and heading, and with F3 the frame times.
- Warnings and the next step of a circuit, at the top of the screen.
- Landings are scored and bad ones are crashes, with the reason on the screen. Backspace starts again.
- Body rate response, angle and load limiters, and a clean level flight trim solver.
- F-16C, F/A-18C, C172S and DA40NG physics profiles, with 22 legacy replay tests. Only the F-16C has a visual model.
- Taxiways, an apron and 16 stands beside the runway, with paved grip. No lines or signs yet.

Version 0.0.1 is not tagged or released. It waits for validation on Windows.

### Changed

- The nose wheel of every jet turns with the pedals (Z and X), also for friends to see. It turns less the faster the jet rolls, and from about 63 to
  73 knots, depending on the jet, it stays straight: then the rudder steers. Flights recorded before must be recorded again, and everybody in
  a multiplayer game needs the same version.
- The cone of mist flashes up as a jet passes the speed of sound and is gone a few seconds later.
- The flame and the glow of the F-22A turn with its nozzles.
- Thrust vectoring of the F-22A acts on the flight. Slow and with the throttle forward, pull the stick all the way back: the nose comes up to 60
  degrees of angle of attack and stays under control, while the speed falls. It also pitches faster. Flights recorded before must be recorded again.
- A new look for the launch screen, the pause menu, the map tablet and the messages in flight: a real typeface (Barlow) in place of letters
  made of lines, symbols on the pages and buttons, switches, and fewer colours, each with one meaning. The displays in the cockpits
  keep their letters.

### Changed

- The cockpit of the F-16C looks more like the real one: black instrument and gear panels, a rounded hood, dark canopy beams with bolts,
  grab rails, a socket for the stick, and handles for canopy and parachute. The throttle no longer touches the rail beside it at full power.
- The front cockpit of the F-15E is built anew after the official manual of a simulator: a wide hood, the up-front control with six lines,
  round instruments that work (angle of attack, cabin height, clock and fuel among them), an engine monitor, blue-grey consoles with every
  panel in its place, handles in yellow and black, and a seat with a handle at each side.
- The cockpit of the F/A-18C is built anew after the official guide of a simulator: arched hood, up-front control with its option windows,
  grey-blue consoles with every panel in its place, metal throttles, a HOOK handle, five round standby instruments, mirrors on the bow, and
  its own ejection seat.
- The cockpit of the F-22A is built anew after pictures of the real layout: nearly black, a wide control panel under an arched glass frame,
  two square throttles beside the seat with fuel and light switches outside them, a striped frame around the gear handle, radios and
  oxygen beside the stick, and beams with large holes along the sides.
- The cockpit of the F-35A is built anew after photographs of the real one: light grey panels, one wide display with a strip along its
  top, four pages and eight small ones, backup instrument and radios between the knees, sloping panels with gear handle, hook
  button and jettison selector, a sliding throttle, its own stick, open pedals and the US16E seat. Red covers lift when clicked.
- The landing gear of the F/A-18C takes a sink of 1,440 ft/min instead of 900. A hook may catch a cable just before the wheels touch.
- The cockpits of all five jets look like real ones from close up: new stick and throttle grips with their hats, knobs, trigger and
  lettering; an ejection seat with fleece cushions, harness, pull handle and striped safety lever; rails, bolts, ribs and wires at the
  sides; rounded and worn edges; the grain of paint, plastic, rubber, metal, cloth and fleece; shadows inside, and dark foot wells.
- The guide leaves 20 seconds of level flight on the runway's line before the glide path, and names headings to 5 degrees, on
  final to 1.
- Head tracking holds back small trembling of the head and follows one to one around the middle. The chosen gain applies in full
  from 20 degrees on, so that 2 X reaches the throttle without shaking the instruments.
- The F-16C carries four AIM-120C and two AIM-9X unless told otherwise. Recordings of it have to be made again.
- `tools/dev run` starts the optimized release build unless another preset is named. Debug reached a sixth of its frame
  rate.
- Simulation contract v3 adds wheel profiles and telemetry. Re-record v2 control logs before replaying.
- Ground contact checks the path within each tick and resolves the first sampled crossing (N08).

- Key presses act in the simulation step in which they happened, so handling no longer depends on the frame rate (N01).
- Simulation contract v2 requires flight parameters in aircraft files and exposes flap angles, angle of attack, sideslip and load factor in snapshots.
- Circuit has a licence: all rights reserved. It is in `LICENSE` and in every package.

### Fixed

- Looking up the edge of the carrier's deck read one place before a list. Only debug builds on Windows noticed, and their tests then waited
  for a click for hours. Every test now has a time limit, and on Windows such a stop goes to the log.
- The throttle of the F-16C went through the edge of the cockpit at every setting. Its arm now bends inwards, and a gloved finger
  fits between the grip and the rail. The levers of the other jets have that room too.
- Shapes of the jets: smooth canopy rims instead of a few straight bars, smoky instead of brown glass on the F-22A and the F-35A, inlet bumps of the
  F-35A that grow out of the nose, nozzles that one can look into, no gap before the nozzles of the F-22A, a plate beside the inlets of the
  F/A-18C, and letters made of lines instead of squares.
- The pylons of the F-16C no longer stick out ahead of the wing.
- The launch screen shows seat and panels under the canopy instead of an empty tub.
- A touch of the pedals under full brakes no longer spins a jet around on the runway. Full brakes leave the wheels some grip to steer
  with, and the fin keeps the nose straight at speed.
- The guide gave every jet one approach speed, however heavy. Now it follows the weight: with full bombs the F-35A was sent
  down final below its stall speed. Its approach speed is the published 152 knots now, not 136, and that of the F-22A 146.
- The guide gave heights above the airfield, while the altimeter shows them above the sea. Whoever followed it came in low: by 150 ft
  at Halden, by 2,950 ft at Kamen.
- The guide said "lined up" up to 40 m beside the runway's line, also over the threshold. It turned onto final too late for the
  speed flown.
- The canopy of the F-16C drew a ragged bright line along the top of the picture in the cockpit, best seen at dusk.

## 0.0.1 (in validation)

### Added

- Native application for macOS with a resizable, high-DPI, fullscreen-capable window. The Windows build is prepared but
  is compiled by CI but has never drawn a picture.
- Physically based scene through Filament: computed clear sky and matching sunlight, haze, shadows, a marked 3,000 m
  runway and grass.
- The F-16C model, parked on its wheels, with stabilators, flaperons and rudder that follow the controls.
- Inspection camera with seven fixed views, orbit, zoom and pan; screenshots; three graphics presets.
- Versioned simulation contracts, WGS84 geodesy, a deterministic 60 Hz step with actuators, gravity and ground contact.
  There are no aerodynamics yet: the aircraft cannot fly.
- Checksum-verified data files, settings, log file, and a relocatable macOS package.
- Reference for porting flight dynamics: the old equations, aircraft data and 22 scenarios.
- Unit, rendering, window and damaged-installation tests; sanitizer presets; CI.
- Linux: simulation, logic and tests build without graphics libraries; `tools/setup_cloud.sh` prepares a fresh machine.
- `docs/reference/`: performance, world generation, networking, gameplay and defects of the Rust simulator, with runnable reference
  calculations in `tools/reference/`.
- Backlog to v0.1.0, module ownership, cloud development guide and a stricter pull request template.
- `tools/check_package.sh` checks a finished package; `tools/fetch_aircraft_sources.cmake` fetches the original model files.

### Fixed

- The cockpit view on a Mac with an Apple processor showed nothing but sky.
- The application links on Apple Silicon, where the OpenGL and Vulkan helper libraries were missing.
- Data files are found on Windows, where the manifest was written with other line endings.
- Catch2 files already in `.deps/` are verified again each time instead of being trusted.

- The lettering on the right side of the F-16C's tail is no longer mirrored as it was in the original model.

### Known limitations

- Drawing has never been tried on Windows, with Vulkan, or on Apple Silicon.
- The macOS package is signed ad hoc and not notarized.
- Small stencils on the right side of the fuselage are upside down; gear and canopy do not move.
- Neither the code nor the F-16C model has a licence yet.
