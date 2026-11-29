# TrueP2P

![Unreal Engine](https://img.shields.io/badge/Unreal%20Engine-5.7-0e1128?logo=unrealengine&logoColor=white)
![Platform](https://img.shields.io/badge/Platform-Win64-blue)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

[日本語](README.md) | English

TrueP2P is a peer-to-peer networking plugin for Unreal Engine 5 that runs multiplayer games without a dedicated server or a listen server.

It was built for [The Suitcase Agents](https://store.steampowered.com/app/4665640/), a casual third-person party shooter, and is used in that game.
The game needed two things: every player competes under the same conditions, and a match keeps going when someone leaves midway.
A dedicated server costs money to run.
A listen server with host migration still leaves the host as the only player without latency.
It also interrupts the match when the host leaves.
TrueP2P connects all peers as equals and delivers both without server costs.

All peers connect to each other, and the plugin is intended for sessions of up to about 10 players.
The engine is not modified, and you write standard UE replication and RPC code.
The game does have to be designed around each Actor having an owner with authority, so the plugin is meant to be adopted from the start of a project.

The current version is 0.1.0-alpha. The API may change.

Documentation written for AI to read is also included.
When you have an AI write code that uses the plugin, give it the [AI guide](docs/spec/ai-guide.md).

## Features

- Runs without a server. Every peer connects to every other peer in a full mesh
- `Replicated` properties, `Multicast`, `Run on Server` and `HasAuthority` are used the same way as in standard UE code
- Each peer has authority over its own Actors, so your own input never waits for a round trip
- The session continues with the remaining peers even when the peer that created it leaves
- Peers can join a running session, and the session can change maps with `TravelToMap`
- When only some links between peers break, the group with the majority keeps the session. On a tie, the side with the oldest peer continues
- The plugin tallies violations reported by your game across all peers, and a majority vote kicks a cheating peer
- Connection methods are separated from the core as connectors. IP and Steam Datagram Relay are available
- Latency measurement for comparing against a listen server is built in

## Comparison

| | Dedicated Server | Listen Server | TrueP2P |
|---|---|---|---|
| Server cost | Required | None | None |
| Round trip needed to update your own Actor | Yes | No for the host only | No for everyone |
| Path to other players | 2 hops | 2 hops | 1 hop |
| When one player leaves | Continues | Ends if the host leaves | Continues. Conditions apply to an unannounced disconnect |
| Cheat resistance | High | Depends on the host | Low. Mitigated by majority vote |

Hops count whether traffic goes through a game host. Relays such as Steam Datagram Relay are not counted.

## How It Works

In standard UE networking, the server has authority over every Actor.
TrueP2P picks exactly one peer to have authority over each Actor, and calls that peer the owner.
The owner acts as the server for that Actor.

You are the owner of your Pawn, your PlayerState and the Actors you spawned.
Actors shared by the session, such as GameState and Actors placed in the level, are under the authority of the representative peer.
When the representative peer leaves, the remaining peers select the next one automatically and it takes over authority.

![Authority over each Actor in a listen server and in TrueP2P](docs/diagrams/01-server-role.svg)

With a listen server, a client's action reaches the other clients through the host.
With TrueP2P, the owner updates its own Actor locally and replicates it directly to the other peers.

![Latency in a listen server and in TrueP2P](docs/diagrams/06-latency.svg)

In UE, the Net Mode of an Actor is decided by the NetDriver the Actor belongs to, not by the World.
So each peer gets one listening NetDriver and one NetDriver per connection to another peer.
Your own Actors are registered with the former, and replicas of other peers' Actors with the latter.
The plugin only overrides virtual functions that the engine exposes, so the engine source is not changed.

See [Architecture](docs/02-architecture.md) and [Engine Integration](docs/03-engine-integration.md) for details.

## Requirements

- Unreal Engine 5.7.4, launcher build
- Windows 64-bit
- Visual Studio 2022
- C++ project
- Targets the legacy replication system. Iris is not supported

## Installation

1. Clone this repository or download it as a ZIP.
2. Create a `Plugins` folder in the root of your project.
3. Copy the `Plugins/TrueP2P` folder into your project's `Plugins` folder.
4. To connect through Steam, also copy `Plugins/TrueP2PSteam` and enable it under **Edit > Plugins**. It is disabled by default.
5. Open your `.uproject` and build the plugin.
6. Check that `TrueP2P` is enabled under **Edit > Plugins**.

A Blueprint-only project must be converted to a C++ project by adding one C++ class.

## Quick Start

You can try a two-player connection in PIE.

1. Open the menu next to the Play button and select `Play As Client to Client` under **Net Mode**. Keep **Run Under One Process** enabled.
2. Set **Number of Players** to 2.
3. Press Play.
4. The connection is established when two lines appear in the `LogTrueP2P` category of the Output Log: `TRUEP2P_READY peer=1` with `peers=2` from the joining window, and `TRUEP2P_MEMBERS peer=0` with `members=0,1` from the starting window.

In PIE the map opens before the peers connect, so `BeginPlay` of Actors placed in the level runs with authority on every peer.
In a real game, open the gameplay map after joining the session.

The sample map `/TrueP2P/Example/ExampleMap` contains a small versus game written only in Blueprint.

## Usage

### Starting and Joining a Session

The API is gathered in `UTrueP2PSubsystem`, a GameInstance Subsystem.
You can call it from both Blueprint and C++.

| Operation | Function | Completion event |
|---|---|---|
| Start a session | `StartSession(Mode, Connector)` | `OnSessionReady` |
| Join a session | `JoinSession(Mode, Connector, Address)` | `OnSessionReady` |
| Leave the session | `LeaveSession()` | `OnSessionEnded` |
| Travel to a map | `TravelToMap(Map, Options)` | `OnSessionReady` |

Errors are reported through `OnError`.

Creating, searching and inviting to lobbies is out of scope for the plugin.
Have your game obtain the address to connect to from a lobby service such as Steam, and pass it to `JoinSession`.

### Replication Semantics

Standard UE replication code behaves as follows in TrueP2P.

| Code | Behavior in TrueP2P |
|---|---|
| `Replicated` property | The owner's value is replicated to all peers the Actor is relevant to |
| `Multicast` RPC | When called by the owner, runs on all peers the Actor is relevant to |
| `Run on Server` RPC | Runs on the owner's peer. Any peer can call it |
| `HasAuthority` | Returns `true` on the owner's peer |
| `Is Server` | Returns `true` on every peer. Do not use it |

### Things to Keep in Mind

- Unlike standard UE, `Run on Server` can be called by peers that do not own the Actor. Check in your game whether a call should be accepted
- Relevancy is decided by standard UE rules. `bAlwaysRelevant` and `NetCullDistanceSquared` work as usual
- Each peer has its own GameMode, and it is not replicated. Implement match flow in GameState
- RPCs sent by different peers do not arrive in the same order on every peer. Put order-sensitive logic under a single owner
- A peer that joins late receives only the current values of `Replicated` properties. It does not receive past RPCs
- Actors of a peer that left are destroyed by default. `Departed Actor Policy` in Project Settings can hand them over to the representative peer instead

See the [Reference](docs/spec/reference.md) for the full API and [Usage](docs/spec/usage.md) for step-by-step instructions.

## Connectors

A connection method is a connector that implements the `ITrueP2PConnector` interface.
Because of this, the core plugin does not depend on the Steam or EOS SDK.

| Connector | Plugin | Use | Status |
|---|---|---|---|
| `UTrueP2PIpConnector` | TrueP2P | LAN and testing on one machine | Supported. Not verified on a LAN between separate machines |
| `UTrueP2PSteamConnector` | TrueP2PSteam | NAT traversal through Steam Datagram Relay | Supported. `GetRpcSender` is invalid in sessions of three or more peers |
| EOS | TrueP2PEOS | Epic Online Services | Not supported. NetDriver skeleton only |

The Steam connector works only in packaged builds.
See [Usage](docs/spec/usage.md) for the setup steps.

## Suitable Genres

There is no server, so cheat resistance is not high.
The table below shows how well each genre fits.

| Genre | Fit | Reason |
|---|---|---|
| Party games | Good | Mostly played among friends, so cheating has little impact |
| Co-op action, co-op shooters | Good | There is no opposing team, so cheating has little impact |
| Co-op horror, escape games | Good | A small session among friends is all they need |
| Co-op survival, crafting | Good | Fits sessions of up to about 10 players. Saving the world is left to the game |
| Casual competitive shooters and action games | Conditional | Aimbots and wallhacks cannot be prevented. Suited to unranked matches |
| Racing | Conditional | You control your own car with no latency, but contact between cars cannot be resolved accurately |
| Turn-based strategy, card games, board games | Conditional | They work, but gain little from low latency. Turn order must be handled by a single owner |
| Asymmetric multiplayer, hide-and-seek | Conditional | Every peer receives the position of every other peer, so rules that hide positions are weak against cheating |
| Ranked PvP, esports | Poor | No server guarantees the result, and collusion by a majority of peers cannot be prevented |
| Fighting games | Poor | Fighting games usually rely on rollback netcode, which is a different synchronization model |
| RTS | Poor | RTS games usually rely on deterministic lockstep, which is a different synchronization model |
| MOBA | Poor | The genre assumes ranked play, and fog of war cannot be enforced without a server |
| Sports, physics-based brawlers | Poor | An Actor that everyone touches at once, such as a ball, is owned by one peer, so the other peers see it with latency |
| Battle royale, large-scale matches | Poor | Intended for up to about 10 players. Nothing is guaranteed beyond that |
| MMO, persistent worlds | Poor | A session lasts only while players are in it, and no server keeps the data |
| Games with item or currency trading | Poor | An owner can rewrite its own values, so the correctness of assets cannot be guaranteed |

The plugin does include a mechanism that kicks a cheating peer by majority vote.
See [Anti-Cheat](docs/04-integrity.md) for details.

## Limitations

- The plugin is intended for up to about 10 players. Nothing is guaranteed beyond 10 players. Every peer connects to every other peer, so the number of connections grows with the square of the player count
- The maximum player count you can configure is 12. Twelve peers have been verified with 12 processes on one machine, not over real networks
- To raise the maximum, change `TrueP2P::MaxPeers` in `TrueP2PMessages.h`, `MaxPeers` in `TrueP2PMembership.h`, and the range of `MaxPlayers` in `UTrueP2PSettings`. A raised limit is untested and not guaranteed. At 15 or more players a control message exceeds the 1000-byte limit per message, so changing the constants alone is not enough
- When a peer disconnects without notice, only the side that still has a majority of the peers continues. On an exact half, only the side with the oldest peer continues. So in a two-player session, if the older peer disconnects without notice, the session also ends for the remaining player
- Windows is the only supported platform
- The EOS connector is incomplete
- With the Steam connector, `GetRpcSender` returns an invalid ID in sessions of three or more peers
- No measurements over the internet have been taken yet. The current numbers come from simulated latency on one machine

## Performance

The numbers below were measured with multiple processes on one machine, using the engine network emulation.
What was measured is the time from requesting a change to a measurement Actor until the result appears on your own peer.
On a listen server client with a 50 ms round trip to the host, the median was 58 to 66 ms.
With TrueP2P, in a separate run, the maximum was 0.003 ms.
An Actor you have authority over is updated in the same frame without waiting for a round trip.

With 12 peers, the plugin's processing time per frame was 0.42 to 0.46 ms at the median and 0.69 to 0.82 ms at the 95th percentile.

There is room for improvement in performance, and work on it is in progress.

See [Performance](docs/05-measurement.md) for the method.

## Repository Layout

```
Plugins/TrueP2P/        The plugin
Plugins/TrueP2PSteam/   Steam connector
Plugins/TrueP2PEOS/     EOS connector. Incomplete
docs/                   Documentation
```

## Documentation

The detailed documents and the source comments are written in Japanese.

- [Overview](docs/01-overview.md): Background, design goals, suitable genres
- [Architecture](docs/02-architecture.md): Modules and dependencies
- [Engine Integration](docs/03-engine-integration.md): NetDriver overrides, authority handover, partition handling, time sync
- [Anti-Cheat](docs/04-integrity.md): How violations are reported and peers are kicked
- [Performance](docs/05-measurement.md): Measurement method and results
- [FAQ](docs/06-faq.md): Frequently asked questions and where the answers are documented

## License

[MIT License](LICENSE)

## Author

[EXPEVODEV](https://github.com/EXPEVODEV)
