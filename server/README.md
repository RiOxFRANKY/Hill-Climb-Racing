# Race server

Matchmaking and race relay for the game's online races, in Rust with
[Tokio](https://tokio.rs) and
[tokio-tungstenite](https://github.com/snapview/tokio-tungstenite). Players
connect over a WebSocket and queue for a 3-, 4- or 5-player race. The first
players in a mode's queue get the race. The one who waited longest hosts:
they pick the map and race length, within 30 s, or the server picks. Then
the server counts down. It then passes every car's position to everyone else 20 times a
second, records who finishes where, and sends out the results.

The server does not run any physics: each game drives its own car and
reports where it is. The server checks what it can, such as that a player
claiming the finish has covered at least 90% of the race. It keeps the
official race time itself.

## Run

```sh
cargo run --release
```

It listens on `0.0.0.0:9001`. Options:

| Option | Default | |
|---|---|---|
| `--addr <host:port>` | `0.0.0.0:9001` | where to listen |
| `--race-length <m\|full>` | `full` | start to finish, in metres, or `full` for the whole course to the map's finish line, when the host does not pick in time |
| `--lengths <list>` | `full,1000,2000,3000,5000` | race lengths a host can pick, in metres, with `full` for the whole course |
| `--choose-time <s>` | `30` | time the host has to pick; `0` skips picking (the server picks at once) |
| `--checkpoint-every <m>` | `250` | metres between checkpoints |
| `--countdown <s>` | `5` | from a match being found to the start |
| `--finish-grace <s>` | `60` | time the others get after the winner |
| `--maps <list>` | `0,1,2,3,4` | maps a host can pick, and the server picks from (0 Grazing the Grass ... 4 The Real Excursion) |

Logging goes to stderr. Set `RUST_LOG=debug` for more.

On Windows without Visual Studio's C++ tools, build with the GNU toolchain and
Qt's MinGW on the path:

```powershell
$env:Path = "C:\Qt\Tools\mingw1310_64\bin;$env:Path"
cargo +stable-x86_64-pc-windows-gnu run --release
```

### Test bots

`examples/bots.rs` connects players that queue for a mode, drive along at a
steady speed and finish. Use them to fill a race when you have only one copy
of the game:

```sh
cargo run --release --example bots -- --mode 3 --count 2 --speed 12
```

A bot that ends up hosting picks `--map` and `--length` (metres, or `full`;
by default the first on offer) after `--pick-after` seconds (default 0).

They do not know the course's shape, so their cars are kept far below the
ground. In the game they show in the standings and as arrows at the edge of
the screen.

## Modules

| File | |
|---|---|
| `src/mode.rs` | the three modes; on the wire just the number 3, 4 or 5 |
| `src/protocol.rs` | every message, as JSON tagged by `"type"` |
| `src/matchmaker.rs` | one first-come-first-served queue per mode |
| `src/race.rs` | one race: players, cars, countdown, finishers, results |
| `src/hub.rs` | the task that owns players, queues and races and sends messages |
| `src/connection.rs` | one player's socket: JSON in, JSON out |
| `src/config.rs` | command-line options |
| `src/lib.rs`, `src/main.rs` | the listener and the program |

Matchmaking and races are plain logic with no sockets in them, so they are
tested directly. `tests/websocket_race.rs` runs the real server and plays
races through it over WebSockets:

```sh
cargo test
```

## Protocol

Text frames holding JSON objects with a `"type"`. Positions are in the game's
world pixels (80 to the metre, y up). Distances are in metres along the race.

Player to server:

| `type` | fields | |
|---|---|---|
| `hello` | `name`, `car` | the name shown over the player's car (16 characters at most), and the garage car it drives (0, the jeep, if left out) |
| `course` | `length` | for a whole-course race, the course's length in metres, which the server needs to check finishes |
| `join_queue` | `mode` (3, 4 or 5) | queue for a race, leaving any other queue |
| `choose_race` | `map`, `length` | the host's pick, from those offered in `match_setup` (`length` 0 for the whole course); starts the race |
| `leave_queue` | | leave the queue, or the race being picked |
| `state` | `x`, `y`, `angle`, `rear_x`, `rear_y`, `rear_angle`, `front_x`, `front_y`, `front_angle`, `distance`, `respawning` | the car, about 20 times a second while racing |
| `finished` | `time` | crossed the finish line |
| `leave_match` | | quit the race |

Server to player:

| `type` | fields | |
|---|---|---|
| `welcome` | `id`, `name` | on connecting, and after `hello` |
| `queued` | `mode`, `position`, `waiting`, `needed` | place in line (1 is next), whenever the queue changes |
| `queue_left` | | |
| `match_setup` | `match_id`, `mode`, `host`, `you`, `players` (`id`, `name`, `slot`, `car`), `maps`, `lengths`, `seconds` | the race has its players; `host` (the one who waited longest) picks a map and length from these within `seconds`, or the server picks. If anyone leaves now, the rest go back to the front of the queue, in their order |
| `match_found` | `match_id`, `mode`, `map`, `seed`, `race_length`, `checkpoint_every`, `countdown`, `you`, `players` (`id`, `name`, `slot`, `car`) | build this course and get ready; a `race_length` of 0 means the whole course |
| `go` | | the race starts |
| `states` | `players` (`id` plus the `state` fields) | everyone's cars, 20 times a second |
| `player_finished` | `id`, `place`, `time` | |
| `player_left` | `id` | |
| `race_over` | `results` (`id`, `name`, `place`, `time`, `distance`, `left`) | finishers by place, then the rest by distance |
| `error` | `message` | a message was refused, or could not be read |

A race ends when everyone still in it has finished, when the winner has been
home for the finish grace, or when everyone has left.
