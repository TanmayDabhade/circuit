# 0010 Multiplayer: a relay in the host's game, on a thread of its own

**Status:** accepted, January 2027, under the owner's request for multiplayer with teams and invitations

**Context.** The old simulator had multiplayer: everybody flew their own aircraft, and one game or a small server passed the positions
on. The owner wants the same here, with a choice of team and a way to invite friends. The engineering agreement asks for a record
before there is another thread, and forbids that players need a network connection.

**Decision.** `engine/net` has the protocol, the relay and the sockets. `game::Multiplayer` connects them to the game. Without a click on
HOST or JOIN nothing is sent. Opening the ONLINE page begins to listen for games in the same network.

| Question | Answer |
| --- | --- |
| Who decides where an aircraft is | Its player. The relay passes on and judges nothing |
| What does the thread do | `RelayHost::serve()`: waits for datagrams, hands them to `Relay`, sends what it returns |
| Why a thread | A host whose game loads, is minimized or draws slowly must not stop the others |
| What is shared | An atomic flag to stop. Its socket, its `Relay` and its clock belong to the thread alone |
| Who owns what | `Multiplayer` owns `RelayHost`, which owns the thread. The host's own game is a client like any other |
| How does it stop | The destructor sets the flag and joins. The thread wakes at least every 20 ms, says goodbye to everybody and ends |
| Failure | No socket: the page says why, and the game goes on alone |

**The router.** A second thread, `net::PortMapping`, asks it for a port, because routers take seconds to answer and the picture must not
wait for them.

| Question | Answer |
| --- | --- |
| What does it do | UPnP, else NAT-PMP; renews the port every half hour |
| What is shared | An atomic state, an atomic flag to stop, and the address behind a mutex |
| Who owns it | `Multiplayer`, while it hosts |
| How does it stop | The destructor sets the flag and joins. It ends within 0.1 s, or up to 1 s later if the router is slow to close the port |
| Failure | The page says that the game works in its own network only |

Nothing outside the home is asked. Asking a server on the internet for our address, or a relay of our own, would cost money or depend on
others; the router knows it.

Players cannot collide with or hit each other: nobody in this design could decide it fairly. See "What it does not do" in
[MULTIPLAYER.md](../reference/MULTIPLAYER.md).

**No new dependency.** Sockets of the operating system, about 200 lines. A library such as ENet or GameNetworkingSockets would add reliable
streams and encryption; the few messages that must arrive are repeated until they are confirmed.

**Alternatives.** A server of our own, so that friends need no address: costs money every month, and the game would stop working when it
is switched off. A service such as Steam: accounts and its own SDK. Everybody simulating everybody: needs the same bits on all
platforms, which we do not promise.
