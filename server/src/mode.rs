//! The kinds of race a player can queue for: three, four or five players.

use serde::{Deserialize, Serialize};
use std::fmt;

/// How many players race together. On the wire it is just the number:
/// `3`, `4` or `5`.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash, PartialOrd, Ord, Serialize, Deserialize)]
#[serde(try_from = "u8", into = "u8")]
pub enum Mode {
    Three,
    Four,
    Five,
}

impl Mode {
    pub const ALL: [Mode; 3] = [Mode::Three, Mode::Four, Mode::Five];

    /// Players needed to start a race of this mode.
    pub fn players(self) -> usize {
        match self {
            Mode::Three => 3,
            Mode::Four => 4,
            Mode::Five => 5,
        }
    }
}

impl TryFrom<u8> for Mode {
    type Error = String;

    fn try_from(players: u8) -> Result<Self, Self::Error> {
        match players {
            3 => Ok(Mode::Three),
            4 => Ok(Mode::Four),
            5 => Ok(Mode::Five),
            other => Err(format!("there is no {other}-player mode (choose 3, 4 or 5)")),
        }
    }
}

impl From<Mode> for u8 {
    fn from(mode: Mode) -> u8 {
        mode.players() as u8
    }
}

impl fmt::Display for Mode {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "{}-player", self.players())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn modes_round_trip_as_numbers() {
        for mode in Mode::ALL {
            let json = serde_json::to_string(&mode).unwrap();
            assert_eq!(json, mode.players().to_string());
            assert_eq!(serde_json::from_str::<Mode>(&json).unwrap(), mode);
        }
    }

    #[test]
    fn other_numbers_are_rejected() {
        for bad in ["0", "2", "6", "\"3\""] {
            assert!(serde_json::from_str::<Mode>(bad).is_err(), "{bad} should not parse");
        }
    }
}
