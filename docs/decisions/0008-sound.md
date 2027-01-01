# 0008 Sound is computed on SDL's audio thread

**Status:** accepted, December 2026, under the owner's request to carry on with the backlog

**Context.** The old simulator computed its sounds from the flight, without recordings. Sound cards ask for samples every few
milliseconds. Handing them over from the main thread would crack whenever a frame takes long. The engineering agreement allows a new
thread only with this record.

**Decision.** SDL calls back on its audio thread for more samples. `platform::AudioOutput` owns the device and hides SDL;
`game::FlightSound` computes the samples.

| Question | Answer |
| --- | --- |
| What does the thread do | `FlightSound::fill()` only: arithmetic on its own members. No allocation, lock, file or log |
| What is shared | Six atomic numbers in `FlightSound`: the main thread writes them, the audio thread reads them |
| Must they belong together | No. Each is smoothed by itself, so a mixture of two moments cannot be heard |
| Who owns what | The caller owns `FlightSound` and must destroy `AudioOutput` first; declare it later |
| How does it stop | `AudioOutput`'s destructor closes the device. SDL returns when no callback runs any more |
| Failure | Without a device the game logs a warning and is silent |

SDL copies the samples into its own queue inside the callback and may allocate there; that is outside our control.

**The simulation never hears it.** Sound reads the flight and writes nothing back. Engine speed that rises gradually is part of the
sound only; the simulation's thrust follows the throttle at once.

**Alternatives.** Recordings: licences, size, and audible loops. Pushing from the main thread with a long queue: late by the queue's
length, and still cracks in long frames.

## Flight callouts

The main thread decodes the bundled speech before opening the device. The audio callback reads
immutable samples and atomic volume, warning, target and radio inputs. It mixes one voice at a time
after engine synthesis, giving the terrain warning priority. The device closes before either mixer
is destroyed. The synthetic opposing lock is a timed training cue without an enemy sensor simulation.
