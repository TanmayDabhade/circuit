# Multiplayer

How games talk to each other. The old simulator's way, which this follows, is in [NETWORKING.md](NETWORKING.md). The code is in
`engine/net/`; it knows nothing about drawing, and aircraft are only names to it.

## Model

Everybody flies their own aircraft with their own simulation, so nobody feels a delay in their own controls. About 20 times a second
a game sends where its aircraft is. A **relay** passes that on to the others. It runs inside the game of whoever hosts, and it judges
nothing: it trusts each player about their own aircraft and their own landings, and about nothing else.

| Part | Does |
| --- | --- |
| `net::Relay` | Who is in the game, on which team, and what goes to whom |
| `net::Client` | One player's end: joins, stays in touch, reconnects, keeps the others |
| `net::Track` | One other aircraft, drawn smoothly from states that come late or never |
| `net::Invitation` | The code that a friend types or pastes |

| `net::UdpSocket` | Datagrams of the operating system |
| `net::RelayHost` | A relay with a socket, on its own thread ([0010](../decisions/0010-multiplayer.md)) |
| `net::PortMapping` | Asks the router to let friends in from the internet, on its own thread |
| `net::NearbyGames` | Games that announce themselves in the local network, on port 47801 |
| `game::VoiceSender`, `game::VoiceReceiver` | Between sound and datagrams of the radio |
| `game::Multiplayer` | All of it for the game: host, join, leave, who is where |

The first four open no socket and read no clock. Datagrams and times go in, datagrams come out, so tests play whole games through a
network that loses, delays, doubles and reorders them.

## Teams

Blue or red, as the airfields are. A player can change sides at any time. The roster shows everybody's team, and a message can go to
all or only to the own team; the relay does not send a team's messages to the other side.

The relay gives each player a **slot**, the lowest number that nobody else has. Starting places follow from it, so that no two players
start in the same place (known defect N10).

## In the game

- The ONLINE page of the launch screen has callsign, team, hosting, invitation and roster. Joining leads to the airfield of the first friend
  on the same side, or away from the other side's fields. Any field can be chosen afterwards.
- Two players with the same callsign become `VIPER 1` and `VIPER 1 (2)`.
- Time of day and clouds are the host's. The carrier is in the same place for everybody: the game's clock says how far it has sailed. A
  player who is near it keeps the ship they see, so after a long pause in loading it can be some metres off.
- The flight goes on behind the menu.
- The tower knows the others: it holds a takeoff while somebody is on the runway or on final, and does not give away a taken stand.
- Traffic is called out when another aircraft will pass within 300 m and 150 m of height in the next 25 s.
- Names show up to 40 km away.

Options: `--host`, `--join INVITATION`, `--team blue|red`.

## Invitations

A code of 20 letters and digits, or 29 if the host can be reached from the internet, in groups of five. It holds a random number of
32 bits without which the relay lets nobody in, the host's addresses, and a checksum that catches mistakes. The digits are Crockford's
base 32, without I, L, O and U.

`net::PortMapping` asks the host's router to pass port 47800 on, when a game is hosted and never before:

1. UPnP: a search by multicast, the router's description over HTTP, then `AddPortMapping` on its WANIPConnection or WANPPPConnection
   service and `GetExternalIPAddress`. Up to four ports are tried. Answers count only if they come from, and lead to, the same address
   at home.
2. Else NAT-PMP (RFC 6886), at the first and the last address of the network.

The port is asked for one hour, renewed after half of it, and closed when the game ends. An address that is not public means that there
is a second router or a provider's before it: the port is closed again and the page says that the game stays in its own network. With
`--public-address` nobody is asked and the address is put into the invitation.

The code contains the host's internet address. It is for friends, not for a public page. Messages are not encrypted.

## Protocol version 4

UDP over IPv4, least significant byte first, at most 1,200 bytes, port 47800. Every datagram begins with `CI`, the version, and a type.
Text is a length and printable ASCII.

| Type | Message | Body | Sent |
| --- | --- | --- | --- |
| 0 | Hello | token u32, name (24), team u8, aircraft (8), airport (8), radio channel u8, time of day u16 min, clouds u8 | each second |
| 1 | Welcome | id u16, slot u8 | answer |
| 2 | Reject | reason u8: 0 invitation, 1 full, 2 version | answer |
| 3 | State | below | 20 a second in flight |
| 4 | Roster | game clock u32 ms, time of day, clouds, count u8, then id, name, team, aircraft, airport, channel, best score u16 of each | each second, and on a change |
| 5 | Say | serial u16, kind u8, score u16, text (120) | until Heard |
| 6 | Heard | serial u16 | answer |
| 7 | Event | number u32, kind u8, player u16, team u8, score u16, name, text | until acknowledged |
| 8 | Acknowledge | number u32 | answer |
| 9 | Bye | nothing | once |
| 10 | Beacon | token, port u16, players u8, name | each second, in the local network |
| 11 | Voice | player u16, channel u8, burst u16, sequence u16, last u8, predictor i16, step index u8, 160 bytes of sound | 25 a second while the talk key is held |

**State, 74 bytes with the header:** player u16, step u32, ECEF position 3 x f64, ECEF velocity 3 x f32, body to ECEF quaternion
**w x y z** 4 x f32, eleven levers u8 (elevator, aileron, rudder, nose wheel, trailing and leading flaps, gear, hook, speed brake, throttle, bays),
flags u8 (1 on the ground, 2 crashed). A lever has 254 steps over its range, so that the middle is exact. A position outside 6,300 to 6,600 km from the Earth's
centre, a speed above 2,000 m/s, a quaternion that is not of unit length and anything not finite are refused (N09).

- Reject keeps its type and layout in all versions, so that old and new games can tell each other why it does not work.
- The conditions, time of day and clouds, are those of the player who has been in the game longest.
- A Hello also says that the player is still there. Silence for 20 s means gone: a slow computer needs that long to load a flight.
- At most 16 players. Each may say five things at once, then one every two seconds.
- The host sends `N (N - 1) * 20 * 74` bytes a second (derived): 18 kB/s for 4 players, 83 kB/s for 8, 355 kB/s for 16.

## Voice radio

Hold `C` to talk. Channel 0 is the squad: one's own team. Channels 1 to 4 are private ones, which pilots of both teams can use, and 5 is
off. `L` takes the next one, as does a click on the panel at the left edge, which shows who is on which channel. **A private channel is
not secret:** everybody can switch to it, but the panel then shows them there.

| | |
| --- | --- |
| Sound | 8,000 samples a second, one channel, IMA ADPCM with 4 bits for each. Below 300 Hz nothing is sent |
| Datagram | 40 ms, 175 bytes with the header. It carries the decoder's state, so a lost one does not harm the next |
| To whom | The relay looks at the channel in the datagram, which is the one that was chosen when the key went down, and at who is tuned to it now |
| Limit | 30 datagrams a second for each player, after 30 at once |
| Delay | 40 ms to fill a datagram, 80 ms before it is played, in case the next comes late, and 60 to 250 ms in the loudspeaker's queue, more if frames take long (derived) |
| Loss | Up to three lost in a row are covered by the last one, fainter each time. More than eight waiting: the oldest are left out |

While somebody speaks, the host sends `25 * 203` bytes a second to each listener, headers of UDP and IP included: 5 kB/s (derived).

The microphone opens when the key is first pressed in a flight, never before, and closes when the flight ends. What it hears goes out
only while the key is held. Like everything else here it is not encrypted, and it passes through the host's computer. Nothing is stored.
Why it is built this way: [0012](../decisions/0012-voice-radio.md).

## Smoothing

Transcribed from the old simulator, with steps of the simulation as the clock. An aircraft is drawn 0.12 s in the past, by cubic
Hermite interpolation of position and velocity. Without news it flies straight on for 0.5 s and then stops. Farther apart than speed
explains by 50 m, two states are a new start and are not joined.

## What it does not do

- **Aircraft of different players do not collide.** Each sees the other a little late, so the two would not agree (N07).
- Nobody can hit another player. That would need a server that decides, and players whom it does not have to trust.
- IPv6.
