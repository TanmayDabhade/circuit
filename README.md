# Circuit

A native flight simulator for macOS and Windows, written in C++20. The goal of the first full release is one complete
circuit: start, taxi, take off, fly the pattern and land.

The launch screen has five pages, on the keys `1` to `5`: **Mission** with a map to pick the airfield from and a picture of
it, **Aircraft** with the 3D model and what hangs on its stations, **Pilot** with your grade and logbook, **Setup**, and
**Online** for flying with friends. **Fly**, or Enter, loads the airport and the world. The aircraft starts on the runway in chase view. Hold `=` to
reach full throttle, then hold **Down Arrow** to pull back. The nose rises as airspeed builds. Ease off after liftoff.
Press `8` to return to chase view. `Circuit --airport BSTR --start air` skips the launch screen and begins in level
flight, `--start stand` on the apron, and `--aircraft f18c --start carrier` on the catapult of the ship: hold `=` until it fires, then Down.
`--loadout lgb` hangs laser-guided bombs under the F-16C and `--loadout dogfight` eight Sidewinders and two tanks;
`--aircraft f22a` takes the F-22A, whose weapon bays open on `O`, `--aircraft f18c` the F/A-18C, `--aircraft f35a` the F-35A, which has weapon bays too, and `--aircraft f15e` the F-15E. `--help` lists the others. Missiles and guided bombs can be released in training.

### Airbases

Fields with runways of 2,400 m or longer have two parallel runways. The tower, taxi guidance and approach
aids use the one nearest the apron. Use the end links to taxi manually to the other. Green lights mark
taxiway A and blue lights mark the edges. The striped MX areas at each end of the apron have stationary
support vehicles. These are scenery and do not perform repairs or refuelling.

### Flying with friends

One of you opens the **Online** page (`5`), chooses a team and clicks **Host a game**, then **Copy invitation**, and sends the code.
The others paste it on the same page with Cmd+V or Ctrl+V and click **Join**. Games in the same network are also listed there, without a
code. Then everybody picks an aircraft and a field and presses Fly. Up to 16 can fly together, on two teams.

In flight, `Enter` writes to all, `Y` to your team, `F5` to `F8` send a quick call, and `Tab` shows who is there. The names of the others
stand over their aircraft and on the map (`M`) in the colour of their team. Players cannot collide with or hit each other.

Hold `C` to talk on the radio. You begin on the **squad** channel, which only your team hears. `L`, or a click on the panel at the left
edge, changes to one of four **private** channels or switches the radio off; the panel shows who is on which channel and who speaks. The
first time, macOS asks whether Circuit may use the microphone: allow it. Another one can be chosen under Setup. If AirPods sound dull
while you fly, choose the computer's own microphone there.

Over the internet, Circuit asks the host's router to open a port; the page says whether it did. If not, forward UDP port 47800 to the
host's computer in the settings of the router, and start the host's game with `Circuit --host --public-address ADDRESS`, the address of
your connection on the internet. Where the provider shares one address among its customers, let somebody else host. The first time,
macOS or Windows may ask whether Circuit may accept connections: allow it.

### Flight audio

Press **T** to hear tower clearance. The text includes runway and route details. A spoken
“Pull up” takes priority when the terrain warning activates. All cues use the game volume.
A steady high tone means you have lock. A simulated opposing lock four seconds into a training
pass sounds two lower pulses and a “Radar lock” call. It stops when the pass ends or the threat clears.

### Guided bomb training

Start airborne with a strike preset, for example `--aircraft f16c --loadout lgb --start air`.
Tap **Space** once for a marked training drop, or arm with **U** and cycle loaded stations with **I**.
A mixed load starts on a GBU. **A/G** shows the selected bomb and count. Look for the orange and
white square, the HUD cross and **RANGE** on the map. Bay doors open automatically when needed.
“Bombs away” confirms release. A white ring follows the bomb to impact.

For GBU-12 and GBU-24 keep the marker ahead through **HOLD MARK**. Turning away loses the mark.
GBU-31, -32, -38, -39 and -54 finish the animation independently. The game supplies a virtual
designator. The marker and results are local training effects. They do not damage other players or scenery.

### Air combat

Start in the air with `--aircraft f16c --loadout dca --start air` or take off with missiles fitted.
Tap **Space** once for a training pass with automatic arming, bay opening and a single shot at lock.
For manual selection, click **MASTER ARM** or press **U** first. The opposing jet weaves ahead. Find it on the map as
BANDIT or follow the amber brackets. **I** cycles stations. Open internal bays with **O**.
Keep the target ahead. Tap **Space** during acquisition or at the green lock circle.
A queued shot expires after two seconds. Cycling, losing track or switching to safe cancels it.
Keep tracking for radar shots. Infrared shots are autonomous after launch. A flash confirms a hit.
The next opponent arrives after a short delay. **U** ends the encounter. Restart to reload.

Gamepad D-pad left arms, D-pad right cycles and Back fires. On a joystick use buttons 5, 6 and 7.
The game uses fictional lock windows, scripted targets and animated missile flight. One weapon can
be in flight at a time. Unguided bombs and air-to-ground missiles remain captive. Recording and replay disable combat.

| Platform | Status |
| --- | --- |
| macOS 13.3+, Intel | Builds, tested, packaged and run |
| macOS 13.3+, Apple Silicon | Built by CI, never run on a real machine |
| Windows 10+ x64 | Built by CI, never run on a real machine |
| Linux | Simulation and tests only; no application |

## Build and run

You need Xcode's command line tools, CMake 3.25+ and Ninja. Everything else is downloaded into `.deps/` and verified.

```sh
tools/dev setup      # once; on an Intel Mac this compiles Filament and can take 30 minutes
tools/dev run
tools/dev test
tools/dev package    # dist/Circuit-0.0.1-macos-<arch>.zip
```

On Windows use `tools\dev.cmd` in the Visual Studio x64 command prompt. Details and troubleshooting are in the
[build guide](docs/engineering/BUILD_GUIDE.md). Simulation code can be built and tested without any graphics library:
`tools/dev test headless-debug`.

Packages need no installed runtime, developer tools or network. The macOS package is signed ad hoc and not notarized, so
Gatekeeper blocks a downloaded copy on other Macs until its user allows it in System Settings, Privacy & Security.

No version is published yet. How the owner publishes one, with a download page for players, is in the
[build guide](docs/engineering/BUILD_GUIDE.md#publishing-a-version).

## Weather

Under **Setup**, choose the clouds (clear, few, scattered, broken, overcast or rain) and the wind (calm, light, moderate or strong) of the
next flight. The wind blows from 30 degrees to the right of the runway where the flight starts, at 7, 15 or 25 knots, and stronger higher
up. Gusts come with it, mostly below 10,000 ft, and rain brings rough air of its own. Clouds drift with the wind.

Point the nose a little into the wind to fly straight over the ground: the headings at the top reckon with it, and so do the flight path
marker in the head-up display and the speed at the left, which is the one through the air. The tower says the wind with each clearance to
take off or land. Calm is the easiest for learning.

## Controls

| Input | Action |
| --- | --- |
| Up, Down | Stick forward, back |
| Left, Right | Roll |
| Z, X | Rudder left, right |
| =, - | Throttle up, down while held |
| ], [ | Flaps down, up by one setting; automatic on the F-16C |
| G | Gear handle up or down |
| K | Speed brake open or shut |
| J | Arresting hook down or up. Military runways have a cable near both ends, marked by yellow discs. In the F/A-18C, 20 km south-east of Sterling Naval Air Station, a ship with four wires waits: see it on the map |
| B; comma, period | Both wheel brakes; left, right brake |
| Gamepad | Left stick pitch and roll, right stick yaw, RT/LT throttle up/down, north gear, south brakes, D-pad up/down flaps |
| Gamepad views | West chase, east cockpit, right stick click fly-by. Left/right shoulder brake the corresponding wheel |
| Joystick | Stick, twist for the rudder, lever for the throttle; buttons 1 brakes, 2 gear, 3 and 4 flaps |
| T | Call the tower: taxi, takeoff, landing. In the air it says where the runway is |
| M | Map on and off. Shift+M turns its pages; drag it, zoom with the wheel, click an airfield to choose it, then **SET DEST** to fly there by the suggested route |
| C, L | With others: hold C to talk on the radio; L changes the channel |
| N | Range of the round map at the upper left: 5, 10, 20, 40 or 80 miles, or off |
| V | In the cockpit: visor of the helmet up or down. Down, it takes the reflections and the tint of the canopy away; choose a clear or tinted one under Setup, where the clouds and the wind of the next flight are chosen too |
| Backspace | Start again, also after a crash |
| Drag, wheel | Orbit, zoom. In the cockpit: turn the head, look closer |
| W A S D, Q E | Move the point you look at; Shift moves faster. In the cockpit: lean the head |
| Click in the cockpit | Work a switch, a key or a knob; the gear handle moves the gear |
| 1 to 7 | Quarter, left, right, front, rear, top, runway view |
| 8, 9, 0 | Chase (default), cockpit, fly-by view |
| O | Open or shut the weapon bays, on aircraft that have them |
| H or left stick click | Toggle the movable instrument panel |
| R | Reset the camera, or the head in the cockpit |
| F, F3, F12 | Fullscreen, frame times on the screen, screenshot |
| Esc | Pause and open the menu, or continue. From there "Leave the flight" leads back to the launch screen |

### Looking around with AirPods

On macOS 14 or later the pilot's head follows yours, by the sensors that AirPods Pro, AirPods Max, AirPods 3 and later
and some Beats have for spatial audio. Start with `tools/dev run` without options, or from the Finder; with options it
runs inside the terminal, where macOS keeps the sensors back. Under **Setup** set "Headphones turn head" to 2 X and
allow it when macOS asks. In the cockpit (`9`) look at the middle of the screen and press `R`. Around the middle the
view follows one to one; farther out it turns the number of times that you chose, because the screen does not move with
you. Small trembling is held back. Leaning stays on the keys, as the headphones do not measure position. After a
rebuild macOS may ask again.

**Finding the runway.** In the air the head-up display (`9`) marks the place to touch down with a diamond. The caret on the
heading tape points to the runway, and the number on the right is its distance in nautical miles. On the way in, two bars
show the runway's line and the glide path: fly towards them until they cross in the flight path marker. The four lights
beside the runway say the same: two white and two red are right, more red is too low.

`Circuit --help` lists command-line options, including off-screen screenshots. Settings, logbook, log and screenshots are kept in
`~/Library/Application Support/Circuit Simulator` on macOS.

## How it is built

CMake, SDL3 for windows and input, Google Filament for rendering (Metal on macOS, Vulkan on Windows), glm in double
precision, Catch2 for tests. The simulation runs at a fixed 60 Hz and does not know that graphics exist.

- [Architecture](docs/architecture/OVERVIEW.md) and [decision records](docs/decisions)
- [Simulation contracts](docs/specifications/SIMULATION_CONTRACTS.md): frames, signs, units
- [Roadmap](ROADMAP.md) and [migration from the Rust simulator](docs/migration/MIGRATION_TRACKER.md)
- [Reference from the Rust simulator](docs/reference/README.md): equations, performance, world, networking, defects
- [Backlog](docs/engineering/BACKLOG.md) and [cloud development](docs/engineering/CLOUD_DEVELOPMENT.md)
- [Contributing](CONTRIBUTING.md), starting with the [engineering agreement](AGENTS.md)

## Known limitations

- Takeoff distance and rotation speed still need comparison with published performance.
- The F-16C, the F-22A, the F/A-18C, the F-35A and the F-15E can be flown; the other two aircraft have flight data but no 3D model. Nobody has tried whether
  they can take off from the 1,200 m and 1,500 m strips.
- The generated world is bare: no towns, trees or roads yet.
- With the gear up, a bar of each main leg still shows below the fuselage. The defect is in the model.
- The canopy does not move.
- No rolling wheels. Nobody has judged the sound by ear yet; `sound.volume = 0` in the settings turns it off.
- The weather does not change during a flight, and the sun does not move. Rain wets neither the runway nor the canopy. After dark only airports have lights; there are no moon or stars.
- Nobody has seen the application run on Windows, with Vulkan, or on Apple Silicon. CI only compiles it and runs tests
  that need no graphics.

## Licence

Copyright (c) 2026 Tanmay Dabhade. All rights reserved. Circuit is private intellectual property and not open source: its code,
models, maps and documents may not be used, copied, changed, passed on or presented as one's own without written permission. The
terms are in [LICENSE](LICENSE). Third-party parts keep their own licences, which ship in the package; asset origins are in [assets/CREDITS.md](assets/CREDITS.md).
