# Multiplayer in the old simulator

**Transcribed** from `net/proto.rs`, `net/relay.rs`, `net/interp.rs` and `net/mod.rs`. This records what
worked. Traffic figures are arithmetic, not measurements.

## Model

Each player simulates their own aircraft and sends its pose. A relay forwards it to everybody else; nobody has authority over the whole
session. The relay did no I/O itself: datagrams in, datagrams out, so it could be tested without sockets and ran either inside a
hosting game or as a server without a window.

## Protocol version 1

UDP, little-endian, port 47800. LAN announcements on 47801 once a second. Every datagram starts with `"CI"`, version `1`, a type byte.
Strings are a length byte and UTF-8, cut at a character boundary, control characters removed. Limit 1,200 bytes.

| Type | Body | Sent |
| --- | --- | --- |
| 1 Hello | name (at most 24 bytes), aircraft u8 | every second until answered |
| 2 Welcome | id u16 | answer |
| 3 Reject | reason (at most 120 bytes) | answer |
| 4 State | below | 20 Hz |
| 5 Roster | count u8, then id u16, name, aircraft u8 for each | 1 Hz |
| 6 Chat | id u16, text (at most 120 bytes) | on demand |
| 7 Bye | id u16 | once |
| 8 Score | id u16, airport (at most 8 bytes), score i32, sink rate i32 ft/min | per landing |

**State, 80 bytes with the 4-byte header:**

| Offset | Field | Type |
| --- | --- | --- |
| 4 | id | u16 |
| 6 | sequence | u32 |
| 10 | sender's clock, s | f64 |
| 18 | ECEF position, m | 3 x f64 |
| 42 | ECEF velocity, m/s | 3 x f32 |
| 54 | body to ECEF quaternion, **x y z w** | 4 x f32 |
| 70 | elevator, aileron, rudder | u8 each, -1 to 1 |
| 73 | flaps | u8, 0 to 60° |
| 74 | gear, hook, thrust, afterburner | u8 each, 0 to 1 |
| 78 | aircraft: 0 F/A-18C, 1 F-16C, 2 C172S, 3 DA40NG | u8 |
| 79 | flags: 1 crashed, 2 on ground, 4 idle | u8 |

A byte holds `round(255 (v - lo) / (hi - lo))`. The decoder refuses other versions, truncated data, numbers that are not finite and
quaternions with squared length below 0.5.

## Relay

- Ids start at 1; 0 is the hosting player. A repeated Hello from the same address gets the same id. At most 32 players.
- It overwrites the id in every message, so a player speaks only for themselves.
- A state is dropped if its sequence is not newer, unless it is at least 1,000 behind, which means the sender restarted.
- Chat: 5 lines at once, then one every 2 s. Scores are limited to 0 to 1000. Silence for 6 s means gone.
- Output is `N (N - 1) * 20 * 80` bytes/s: 19 kB/s for 4 players, 90 kB/s for 8, 1.59 MB/s for 32.

## Smoothing

Remote aircraft are drawn 0.12 s in the past, between the two states around that moment:

- position by cubic Hermite interpolation of positions and velocities, attitude by slerp, the rest linearly
- beyond the newest state: straight on at its velocity for at most 0.5 s, then hold
- a jump longer than `50 m + (|va| + |vb|) dt` is a teleport: switch halfway instead of sweeping across
- clock offset: the lowest `arrival - sent` seen, drifting up by 2% of the difference per datagram
- a sender clock that falls back by more than 5 s starts a new track; 32 states are kept, sorted, duplicates dropped

## What version 2 should change

It does, except that collisions are left out: see [MULTIPLAYER.md](MULTIPLAYER.md).

| Problem | Change |
| --- | --- |
| Aircraft are numbered by position in a list, so adding one renumbers others | Stable ids, such as `f16c` |
| Chat, Bye and Score are sent once and can be lost | Acknowledge and resend them |
| Joining and leaving were recognised by the text of a chat line | A typed message |
| Anybody can join a known address, and addresses can be forged | A join token before public servers |
| Collisions compared a delayed picture with the present (N07) | Same tick for both, or no collisions |
| Finite but absurd positions were accepted (N09) | Limit position, speed and time |
| Two players could start in the same place (N10) | Reserve starting places |
| Clocks in seconds | Simulation ticks; Circuit's state already carries them |

If computer-controlled opponents or weapons arrive, a server must own them. Do not extend trust in the client to that.

Tests worth repeating: every message round-trips; each truncation is refused; reordered, duplicated and lost states; 0, 2 and 10% loss with
0 to 150 ms jitter; 32 players starting at once; a sender that restarts.
