# 0012 Voice radio: our own small codec, no new library and no new thread

**Status:** accepted, January 2027, under the owner's request to talk to friends inside the game, on a squad channel or private ones

**Context.** Voice needs a microphone, a codec, a way to the others and somebody who mixes them. Players must not need accounts or
servers ([0010](0010-multiplayer.md)). Threads and dependencies need a record.

**Decision.**

| Question | Answer |
| --- | --- |
| How does sound get in and out | SDL, which is there already. `platform::Microphone` and `platform::Loudspeaker` use its queues |
| Which thread does what | Ours: the main thread only. Once per frame it reads the microphone's queue, sends, receives, mixes, and fills the loudspeaker's queue. SDL moves samples between its queues and the devices on its own threads and locks them itself |
| Why not the audio thread of [0008](0008-sound.md) | Voices arrive on the main thread, so a long frame delays them in any case. The queue is as long as two and a half frames, so it lasts |
| Codec | IMA ADPCM: published in 1992, 90 lines, 32 kbit/s at 8,000 samples a second |
| The way | The relay, as for everything else. It passes a datagram on to those who are tuned to its channel |
| When does the microphone record | From the first press of the key until the end of the flight. Only what is said while the key is held is sent |
| Failure | No microphone, or one that stays silent: a line says so and the flight goes on |

**Alternatives.** Opus sounds better at half the rate, but would be a dependency of its own on three platforms. A radio between aircraft
carries 300 to 3,400 Hz anyway, and 5 kB/s for each listener is little. If groups grow or the sound is not good enough, Opus is the way to
go; only `game/voice_codec` and the datagram would change. An open microphone instead of a key: everybody would hear everybody's
room. Encryption: the rest of the protocol has none, and a voice alone would promise more than it keeps.

**Consequences.** Version 4 of the protocol: everybody in a game needs the same version. Headphones with their own microphone, such as
AirPods, play everything duller while it is in use. That is how Bluetooth works; choosing another microphone under Setup avoids it.
