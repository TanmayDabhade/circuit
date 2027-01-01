# Performance

## Budget

Target: 60 fps at 1920x1200 on the development Mac with the balanced preset, 16.7 ms per frame. A simulation step should
stay under 10 µs once the flight model exists.

## Measured in v0.0.1

Intel i9-9880H, Radeon Pro 5500M, macOS 26.6.2, release build, 1280x800-point window on a Retina display. These are averages
over a short run **including startup**, so they understate the steady rate. They are a baseline, not a benchmark.

| Preset | Frame rate without the cap |
| --- | --- |
| low | 101 fps |
| balanced | 87 fps |
| high | 79 fps |

With the cap: 57.6 fps on the 60 Hz display including warm-up, about 54% of one CPU core, 187 MB resident memory. Startup took
1 to 2.7 s.

Not measured: Windows, Apple Silicon, the integrated GPU, long sessions, per-pass GPU time.

## Clouds

On a cloud machine with four cores and a software Vulkan driver, 1280x800, balanced: 1,080 to 1,260 ms per frame with scattered
clouds, 910 to 1,130 ms without. Only the ratio means anything, and a real graphics processor may weigh it differently. Not
measured on one yet.

## Scenery

On the same machine, in five views from 60 to 600 m above the ground, trees and houses made a frame longer by 5 to 21% at balanced,
2 to 28% at low and 15 to 40% at high, where they throw shadows. The largest share is in the view along a wood. Building a tile
takes 6.1 ms instead of 2.4 ms on a worker thread. A tile of the finest level has 26,000 triangles on average around the first
airport and 59,000 at most. Not measured on a real graphics processor yet.

## Ship

The aircraft carrier has 5,600 triangles in three meshes with its wake and lights, and is always loaded. Its course is computed once per
step and once per picture. Its four escorts have 7,800 more in twelve meshes. Not measured on a real graphics processor.

## Frame pacing

Windowed Metal presentation did not wait for the display here (90 to 110 fps on 60 Hz). The cause was not found. The main
loop therefore sleeps so that frames are never closer than 0.95 of a refresh interval. Nothing is drawn while hidden.

## Measuring

- F3 shows the frame rate, mean and worst frame time on the screen.
- Profile the `macos-relwithdebinfo` preset with Instruments (Time Profiler, Metal System Trace).
- Report machine, GPU, window size, preset, duration and whether startup is included. Compare before and after on the same
  machine, plugged in.

## Rules

- Measure first. An optimization comes with numbers.
- No allocation in a simulation step.
- Upload GPU data at load time, not per frame.
