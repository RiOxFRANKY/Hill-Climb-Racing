//! The messages players and the server send each other over the WebSocket,
//! as JSON text frames tagged by `"type"`.
//!
//! A player says hello, joins the queue for a mode, and once enough players
//! are waiting gets `match_setup`: the player who waited longest is the
//! race's host and picks its map and length (`choose_race`), the others
//! wait. Then everyone gets `match_found` with the course to drive. After the
//! countdown (`go`) each player streams its car's pose (`state`) about 20
//! times a second; the server sends everyone everyone else's poses
//! (`states`) at the same rate. A race over the whole course (`race_length`
//! 0) has each player say how long its course is (`course`), which the
//! server needs to check finishes. Crossing the finish, a player sends
//! `finished`; when all have finished, left, or run out of time after the
//! winner, everyone gets `race_over` with the results.

use crate::mode::Mode;
use serde::{Deserialize, Serialize};

pub type PlayerId = u64;
pub type MatchId = u64;

/// Where a car is: its body and both wheels, in the game's world pixels
/// (80 px to the metre, y up), and how far along the course it is.
#[derive(Clone, Copy, Debug, Default, PartialEq, Serialize, Deserialize)]
pub struct CarState {
    pub x: f64,
    pub y: f64,
    pub angle: f64,
    pub rear_x: f64,
    pub rear_y: f64,
    pub rear_angle: f64,
    pub front_x: f64,
    pub front_y: f64,
    pub front_angle: f64,
    /// Metres along the course.
    pub distance: f64,
    /// True while the car is being put back at its checkpoint after a crash.
    #[serde(default)]
    pub respawning: bool,
}

impl CarState {
    /// Whether every number is a real number (not NaN or infinite).
    pub fn is_finite(&self) -> bool {
        [
            self.x,
            self.y,
            self.angle,
            self.rear_x,
            self.rear_y,
            self.rear_angle,
            self.front_x,
            self.front_y,
            self.front_angle,
            self.distance,
        ]
        .iter()
        .all(|v| v.is_finite())
    }
}

#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(tag = "type", rename_all = "snake_case")]
pub enum ClientMessage {
    /// The name to show over the player's car, and which car from the
    /// game's garage it drives (0, the jeep, if not given).
    Hello {
        name: String,
        #[serde(default)]
        car: u8,
    },
    /// How long the course is, in metres from the start to its finish line,
    /// for a race over the whole course.
    Course { length: f64 },
    JoinQueue { mode: Mode },
    /// The host's pick for its race: a map (0-4) and a length in metres
    /// from the ones offered, 0 for the whole course.
    ChooseRace { map: u8, length: f64 },
    LeaveQueue,
    State(CarState),
    /// Crossed the finish line, `time` seconds after the start.
    Finished { time: f64 },
    LeaveMatch,
}

#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct PlayerInfo {
    pub id: PlayerId,
    pub name: String,
    /// Starting order, from 0.
    pub slot: usize,
    /// The car it drives, from the game's garage.
    pub car: u8,
}

#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct PlayerPose {
    pub id: PlayerId,
    #[serde(flatten)]
    pub state: CarState,
}

#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct RaceResult {
    pub id: PlayerId,
    pub name: String,
    /// 1 for the winner; `None` for a player who did not finish.
    pub place: Option<usize>,
    pub time: Option<f64>,
    /// Metres covered (the course length for those who finished).
    pub distance: f64,
    pub left: bool,
}

#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(tag = "type", rename_all = "snake_case")]
pub enum ServerMessage {
    Welcome {
        id: PlayerId,
        name: String,
    },
    /// Where the player stands in its mode's queue (1 is next), how many
    /// are waiting in all, and how many a race needs.
    Queued {
        mode: Mode,
        position: usize,
        waiting: usize,
        needed: usize,
    },
    QueueLeft,
    /// A race has its players; its host (the one who waited longest) now
    /// picks the map and length, from these, within `seconds`, or the
    /// server picks. Sent again if the host changes. Leaving now puts the
    /// others back at the front of the queue.
    MatchSetup {
        match_id: MatchId,
        mode: Mode,
        host: PlayerId,
        you: PlayerId,
        players: Vec<PlayerInfo>,
        /// The game's map numbers to choose from.
        maps: Vec<u8>,
        /// Race lengths in metres to choose from; 0 is the whole course.
        lengths: Vec<f64>,
        seconds: f64,
    },
    MatchFound {
        match_id: MatchId,
        mode: Mode,
        /// The game's map number, 0-4.
        map: u8,
        seed: u32,
        /// Metres from the start to the finish line; 0 means the whole
        /// course, to the map's own finish line.
        race_length: f64,
        /// Metres between checkpoints. A player who crashes goes back to
        /// the last one it passed.
        checkpoint_every: f64,
        /// Seconds until `go`.
        countdown: f64,
        you: PlayerId,
        players: Vec<PlayerInfo>,
    },
    Go,
    States {
        players: Vec<PlayerPose>,
    },
    PlayerFinished {
        id: PlayerId,
        place: usize,
        time: f64,
    },
    PlayerLeft {
        id: PlayerId,
    },
    RaceOver {
        results: Vec<RaceResult>,
    },
    Error {
        message: String,
    },
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn client_messages_parse_from_the_games_json() {
        let hello: ClientMessage = serde_json::from_str(r#"{"type":"hello","name":"Ann"}"#).unwrap();
        assert_eq!(hello, ClientMessage::Hello { name: "Ann".into(), car: 0 });
        let hello: ClientMessage = serde_json::from_str(r#"{"type":"hello","name":"Bo","car":1}"#).unwrap();
        assert_eq!(hello, ClientMessage::Hello { name: "Bo".into(), car: 1 });

        let join: ClientMessage = serde_json::from_str(r#"{"type":"join_queue","mode":4}"#).unwrap();
        assert_eq!(join, ClientMessage::JoinQueue { mode: Mode::Four });

        let state: ClientMessage = serde_json::from_str(
            r#"{"type":"state","x":1,"y":2,"angle":0.1,"rear_x":3,"rear_y":4,"rear_angle":5,
                "front_x":6,"front_y":7,"front_angle":8,"distance":9}"#,
        )
        .unwrap();
        match state {
            ClientMessage::State(s) => {
                assert_eq!((s.x, s.front_angle, s.distance), (1.0, 8.0, 9.0));
                assert!(!s.respawning);
            }
            other => panic!("parsed as {other:?}"),
        }

        let choose: ClientMessage = serde_json::from_str(r#"{"type":"choose_race","map":3,"length":2000}"#).unwrap();
        assert_eq!(choose, ClientMessage::ChooseRace { map: 3, length: 2000.0 });

        let leave: ClientMessage = serde_json::from_str(r#"{"type":"leave_queue"}"#).unwrap();
        assert_eq!(leave, ClientMessage::LeaveQueue);
    }

    #[test]
    fn poses_are_flat_objects() {
        let message = ServerMessage::States {
            players: vec![PlayerPose { id: 7, state: CarState { x: 12.0, ..Default::default() } }],
        };
        let json: serde_json::Value = serde_json::to_value(&message).unwrap();
        assert_eq!(json["type"], "states");
        assert_eq!(json["players"][0]["id"], 7);
        assert_eq!(json["players"][0]["x"], 12.0);
    }

    #[test]
    fn non_finite_states_are_caught() {
        let mut state = CarState::default();
        assert!(state.is_finite());
        state.y = f64::NAN;
        assert!(!state.is_finite());
    }
}
