# Architecture

```mermaid
flowchart TD
    game["game<br>main loop, camera, settings, scene assembly"]
    rendering["engine/rendering<br>renderer, sky"]
    platform["engine/platform<br>window, events, user folders"]
    core["engine/core, engine/input, engine/net<br>errors, log, files, resources, scheduler, messages between games"]
    aircraft["aircraft<br>data files, model pose"]
    world["world<br>airfield geometry and surface"]
    simulation["simulation<br>contracts, geodesy, 60 Hz step"]
    game --> rendering & platform & aircraft & world
    rendering --> core
    platform --> core
    aircraft --> core & simulation
    world --> core & simulation
```

An arrow means "may include". Filament appears only inside `engine/rendering`, SDL only inside `engine/platform` (and at the
entry point). `simulation` includes nothing above it, which a test checks.

## One frame

`game/application.cpp`, on the main thread:

1. `Window::poll` drains operating-system events into `InputState`. Losing focus releases every key. `StepInput` queues the key
   changes with the times the operating system gave them.
2. `FixedStepScheduler::advance` turns the elapsed time into zero or more steps of exactly 1/60 s. After a stall it runs
   at most eight and reports the time it dropped, so slow frames cannot snowball.
3. Each step sees the key changes that happened before its end, whichever frame delivered them. `ControlSource` turns them into
   commands through the levers in `FlightControls`, or takes the commands from a recording. The step calls `AircraftSimulation::step(controls, environment, surface)` with standard air at the aircraft's height.
4. `AirfieldScene::present` interpolates between the last two states and gives the renderer transforms.
   `FlightCameras` places the camera from the same interpolated pose, so the aircraft does not shake in the picture.
5. `Renderer::draw` records the frame. Filament's own thread submits it. If the GPU is behind, the frame is skipped.
6. The loop waits so that it never runs much faster than the display. While the window is hidden nothing is drawn.

Drawing is therefore up to one step (17 ms) behind the simulation, in exchange for smooth motion at any refresh rate.

`--record` writes the commands of every step to a text file; `--replay` flies them again. The file names the contract version,
the checksum of the aircraft file and the start, and is refused if any differs. The same build repeats a flight bit for bit.

`--headless` replaces the clock with one step per frame, which makes its pictures repeatable.

## Startup and failure

`game/main.cpp` parses options, opens the log, reads settings, and verifies every data file against `manifest.txt` before a
window opens. Each failure ends with a message naming the cause: in a dialog for a player, on stderr and as a non-zero
exit code for automated runs. A damaged settings file is reported and defaults are used; the file is left alone.

## Rendering

- **Light** is photometric. `SkyModel` integrates scattering through the atmosphere for the sun's position. The same model
  gives the sky picture, the ambient light and reflections, the colour and strength of sunlight and the colour of haze,
  so they always agree. Exposure is that of a camera in daylight and grows as the light on the ground fades, slower than
  the light does. The time of day comes from `--time`; the sun's place follows from it in `world/sun_position` and stays
  for the whole flight, because filtering a new sky for reflections takes too long for one frame.
- **Precision:** transforms and the camera are double precision and Filament subtracts the camera position before
  converting to float. The render frame is a tangent plane at sea level below the aircraft. `RenderAnchor` moves it after
  every 200 m, so level is level everywhere. Whatever stands on the Earth is kept in ECEF and placed again after a move;
  cameras are carried over with `carry()`. Never keep render coordinates across `AirfieldScene::present()`.
- **Terrain** is drawn from the tiles `TerrainStreamer` delivers and the pavement of all airports, both owned by
  `game/landscape`. Vertex colours say what covers the ground; `shaders/terrain.mat` turns that into colour. Runways and
  wheels use the same heights: `world/field_frame` turns runway axes to the Earth, `TerrainSurface` answers the wheels.
- **Scenery** (`world/scenery`) is one mesh for each tile of the three finest levels, made with the tile on its worker thread and drawn
  with `shaders/scenery.mat`. Low shows the finest level (to about 2 km), balanced two (4 km), high three (7 km) and shadows. Nothing
  in `simulation/` knows of it.
- **Effects** of the air (`game/air_effects`) are meshes that the game makes anew for each frame and `Renderer::set_effect()` shows. They
  have no depth, so the renderer draws what one sees through in a fixed order: see `docs/reference/AIR_EFFECTS.md`.
- **The map tablet** (`game/map_tablet`, `game/chart`) is painted on the processor too. The relief is computed for 3 ms per
  frame until the fine picture is ready, with a coarse one of the whole world in the meantime. The case, the lines of text
  and each aircraft are pictures of their own, so in steady flight only the small ones are painted, five times a second.
  `MapContact` is where other players come in.
- **Text** is painted on the processor into small pictures (`game/text_canvas`, `game/hud`), only when it changes. The
  renderer lays them over the finished frame in a second view, pixel for pixel and with their colours unchanged.
- **Shadows** use four cascades (two on the low preset) up to 500 m. Known defect: a thing outside the picture casts no
  shadow into it. Seen on Linux with narrow views of the ground beside a plate and beside the aircraft; the cause is not known.
- **Presets** (`low`, `balanced`, `high`) set shadow size, multisampling, ambient occlusion, bloom and dynamic resolution
  in `renderer.cpp`.

## Lifetime

`Renderer` owns every GPU object and hands out indices. Its members are declared in dependency order, so destruction needs
no code. The window outlives the renderer, and the video session outlives the window.

`WindowedGame` in `application.cpp` alternates between two loops, the launch screen and a flight. Each creates its own
renderer and destroys it at its end, because a renderer never unloads anything and keeps one graphics quality. The launch
screen loads no world. `game/launch_screen` describes it as panels, lists of lines, text and pictures, in every frame;
`game/panel_layer` paints only panels that differ from the last frame. The chart and the picture of the airfield
(`game/airfield_photo`) are painted on the processor, a few milliseconds per frame. `game/hangar_scene` loads the 3D model
when its page is first opened. `game/logbook` keeps the pilot's record.

`engine/platform/head_tracker` reads the motion sensors of headphones through Apple's CoreMotion and is a stub elsewhere. There
is no thread of ours: samples arrive on the main queue while the window handles events. Apple's headphone axes are x right, y
ahead, z up, which Apple shows only in a picture; the MIT-licensed [HeadOrbit](https://github.com/Cogria-AI/HeadOrbit)
measured them, and no code was taken from it. `game/head_tracking` turns the attitude into angles from the direction that was
ahead, so it is tested without headphones, and `PilotHead` adds them to those of the mouse.

## Deliberately absent

An entity-component system, a scene graph beyond Filament's, a job system, an event bus, plug-ins, scripting and hot reload.
None has a user yet.
