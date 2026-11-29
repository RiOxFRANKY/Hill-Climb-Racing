//! One race: who is in it, where their cars are, who has finished, and when
//! it is over. It knows nothing about sockets; the hub feeds it messages and
//! the time, and sends out whatever it returns.

use crate::mode::Mode;
use crate::protocol::{CarState, MatchId, PlayerId, PlayerInfo, PlayerPose, RaceResult, ServerMessage};
use std::time::{Duration, Instant};

/// A player may only claim the finish once its own reports have it at least
/// this share of the way there (its last report can lag a little behind).
const FINISH_CHECK: f64 = 0.9;
/// The course lengths a player may report for a whole-course race.
const COURSE_LENGTHS: std::ops::RangeInclusive<f64> = 100.0..=100_000.0;

#[derive(Debug)]
struct Racer {
    info: PlayerInfo,
    state: Option<CarState>,
    /// The furthest it has reported being, in metres.
    best_distance: f64,
    finish: Option<(usize, f64)>,
    left: bool,
}

#[derive(Clone, Copy, Debug, PartialEq)]
enum Phase {
    Countdown { go_at: Instant },
    Racing { started: Instant, first_finish: Option<Instant> },
    Over,
}

#[derive(Debug)]
pub struct Race {
    pub id: MatchId,
    pub mode: Mode,
    pub map: u8,
    pub seed: u32,
    /// Start to finish in metres; `None` for the whole course until the
    /// players say how long it is (see `set_course_length`).
    pub length: Option<f64>,
    pub checkpoint_every: f64,
    countdown: Duration,
    finish_grace: Duration,
    racers: Vec<Racer>,
    phase: Phase,
}

/// What a race has to tell its players after time passes.
#[derive(Debug, PartialEq)]
pub enum RaceEvent {
    Go,
    Over(Vec<RaceResult>),
}

pub struct RaceSetup {
    pub id: MatchId,
    pub mode: Mode,
    pub map: u8,
    pub seed: u32,
    /// `None` races the whole course, to the map's own finish line.
    pub length: Option<f64>,
    pub checkpoint_every: f64,
    pub countdown: Duration,
    /// How long the others have to finish once someone has won.
    pub finish_grace: Duration,
}

impl Race {
    pub fn new(setup: RaceSetup, players: Vec<(PlayerId, String, u8)>, now: Instant) -> Self {
        let racers = players
            .into_iter()
            .enumerate()
            .map(|(slot, (id, name, car))| Racer {
                info: PlayerInfo { id, name, slot, car },
                state: None,
                best_distance: 0.0,
                finish: None,
                left: false,
            })
            .collect();
        Race {
            id: setup.id,
            mode: setup.mode,
            map: setup.map,
            seed: setup.seed,
            length: setup.length,
            checkpoint_every: setup.checkpoint_every,
            countdown: setup.countdown,
            finish_grace: setup.finish_grace,
            racers,
            phase: Phase::Countdown { go_at: now + setup.countdown },
        }
    }

    pub fn players(&self) -> Vec<PlayerInfo> {
        self.racers.iter().map(|r| r.info.clone()).collect()
    }

    /// The players still in the race (not gone), who get its messages.
    pub fn present(&self) -> Vec<PlayerId> {
        self.racers.iter().filter(|r| !r.left).map(|r| r.info.id).collect()
    }

    pub fn is_racing(&self) -> bool {
        matches!(self.phase, Phase::Racing { .. })
    }

    pub fn is_over(&self) -> bool {
        self.phase == Phase::Over
    }

    pub fn match_found(&self, you: PlayerId) -> ServerMessage {
        ServerMessage::MatchFound {
            match_id: self.id,
            mode: self.mode,
            map: self.map,
            seed: self.seed,
            race_length: self.length.unwrap_or(0.0),
            checkpoint_every: self.checkpoint_every,
            countdown: self.countdown.as_secs_f64(),
            you,
            players: self.players(),
        }
    }

    /// For a whole-course race, a player says how long the course is. The
    /// first sensible report is kept; every game builds the same course
    /// from the map and seed, so the others should agree.
    pub fn set_course_length(&mut self, player: PlayerId, metres: f64) {
        if self.length.is_some() || !COURSE_LENGTHS.contains(&metres) {
            return;
        }
        if self.racers.iter().any(|r| r.info.id == player && !r.left) {
            self.length = Some(metres);
        }
    }

    fn racer_mut(&mut self, player: PlayerId) -> Option<&mut Racer> {
        self.racers.iter_mut().find(|r| r.info.id == player && !r.left)
    }

    /// A player's car moved. Ignored before the start, after it finished,
    /// or if the numbers are not real numbers.
    pub fn update_state(&mut self, player: PlayerId, state: CarState) {
        if !self.is_racing() || !state.is_finite() {
            return;
        }
        let length = self.length.unwrap_or(f64::MAX);
        if let Some(racer) = self.racer_mut(player) {
            if racer.finish.is_some() {
                return;
            }
            let state = CarState { distance: state.distance.clamp(0.0, length), ..state };
            racer.best_distance = racer.best_distance.max(state.distance);
            racer.state = Some(state);
        }
    }

    /// A player says it crossed the finish. The time is the server's, from
    /// the start. Returns the message for everyone, or why it was refused.
    pub fn finish(&mut self, player: PlayerId, now: Instant) -> Result<ServerMessage, String> {
        let Phase::Racing { started, first_finish } = self.phase else {
            return Err("the race is not running".into());
        };
        let place = self.racers.iter().filter(|r| r.finish.is_some()).count() + 1;
        let length = self.length;
        let racer = self.racer_mut(player).ok_or("not in this race")?;
        if racer.finish.is_some() {
            return Err("already finished".into());
        }
        let length = length.ok_or("the course length is not known yet")?;
        if racer.best_distance < FINISH_CHECK * length {
            return Err(format!(
                "only {:.0} m of {:.0} m covered",
                racer.best_distance, length
            ));
        }
        let time = now.duration_since(started).as_secs_f64();
        racer.finish = Some((place, time));
        racer.best_distance = length;
        if let Some(state) = racer.state.as_mut() {
            state.distance = length;
        }
        self.phase = Phase::Racing { started, first_finish: first_finish.or(Some(now)) };
        Ok(ServerMessage::PlayerFinished { id: player, place, time })
    }

    /// A player quit or dropped out. Returns whether it was racing here.
    pub fn leave(&mut self, player: PlayerId) -> bool {
        match self.racer_mut(player) {
            Some(racer) => {
                racer.left = true;
                true
            }
            None => false,
        }
    }

    /// Moves the race on: the start once the countdown is up, and the end
    /// once everyone still here has finished, or the winner has been home
    /// long enough, or nobody is left.
    pub fn tick(&mut self, now: Instant) -> Option<RaceEvent> {
        match self.phase {
            Phase::Countdown { go_at } => {
                if self.present().is_empty() {
                    self.phase = Phase::Over;
                    return Some(RaceEvent::Over(self.results()));
                }
                if now >= go_at {
                    self.phase = Phase::Racing { started: now, first_finish: None };
                    return Some(RaceEvent::Go);
                }
                None
            }
            Phase::Racing { first_finish, .. } => {
                let all_done = self.racers.iter().all(|r| r.left || r.finish.is_some());
                let grace_up = first_finish.is_some_and(|t| now.duration_since(t) >= self.finish_grace);
                if all_done || grace_up {
                    self.phase = Phase::Over;
                    return Some(RaceEvent::Over(self.results()));
                }
                None
            }
            Phase::Over => None,
        }
    }

    /// Everyone's latest pose, for the 20-a-second update.
    pub fn states(&self) -> ServerMessage {
        ServerMessage::States {
            players: self
                .racers
                .iter()
                .filter(|r| !r.left)
                .filter_map(|r| r.state.map(|state| PlayerPose { id: r.info.id, state }))
                .collect(),
        }
    }

    /// Finishers by place, then the rest by how far they got; those who
    /// left come last.
    pub fn results(&self) -> Vec<RaceResult> {
        let mut results: Vec<RaceResult> = self
            .racers
            .iter()
            .map(|r| RaceResult {
                id: r.info.id,
                name: r.info.name.clone(),
                place: r.finish.map(|(place, _)| place),
                time: r.finish.map(|(_, time)| time),
                distance: r.best_distance,
                left: r.left,
            })
            .collect();
        results.sort_by(|a, b| {
            let rank = |r: &RaceResult| (r.place.is_none(), r.left, r.place.unwrap_or(usize::MAX));
            rank(a)
                .cmp(&rank(b))
                .then(b.distance.partial_cmp(&a.distance).unwrap_or(std::cmp::Ordering::Equal))
        });
        results
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn race(now: Instant) -> Race {
        Race::new(
            RaceSetup {
                id: 1,
                mode: Mode::Three,
                map: 2,
                seed: 99,
                length: Some(1000.0),
                checkpoint_every: 250.0,
                countdown: Duration::from_secs(3),
                finish_grace: Duration::from_secs(30),
            },
            vec![(10, "A".into(), 0), (11, "B".into(), 1), (12, "C".into(), 0)],
            now,
        )
    }

    fn at(distance: f64) -> CarState {
        CarState { x: distance * 80.0, distance, ..Default::default() }
    }

    #[test]
    fn counts_down_then_goes() {
        let t0 = Instant::now();
        let mut r = race(t0);
        assert_eq!(r.tick(t0 + Duration::from_secs(1)), None);
        // Poses before the start are ignored.
        r.update_state(10, at(5.0));
        assert_eq!(r.states(), ServerMessage::States { players: vec![] });
        assert_eq!(r.tick(t0 + Duration::from_secs(3)), Some(RaceEvent::Go));
        assert!(r.is_racing());
        r.update_state(10, at(5.0));
        match r.states() {
            ServerMessage::States { players } => assert_eq!(players.len(), 1),
            other => panic!("{other:?}"),
        }
    }

    #[test]
    fn places_go_in_finishing_order_and_the_race_ends_when_all_are_home() {
        let t0 = Instant::now();
        let mut r = race(t0);
        let go = t0 + Duration::from_secs(3);
        r.tick(go);
        for id in [10, 11, 12] {
            r.update_state(id, at(995.0));
        }
        let first = r.finish(11, go + Duration::from_secs(60)).unwrap();
        assert_eq!(first, ServerMessage::PlayerFinished { id: 11, place: 1, time: 60.0 });
        assert!(r.finish(11, go + Duration::from_secs(61)).is_err(), "only once");
        r.finish(10, go + Duration::from_secs(62)).unwrap();
        assert_eq!(r.tick(go + Duration::from_secs(63)), None);
        r.finish(12, go + Duration::from_secs(64)).unwrap();
        match r.tick(go + Duration::from_secs(64)) {
            Some(RaceEvent::Over(results)) => {
                let order: Vec<_> = results.iter().map(|r| (r.id, r.place)).collect();
                assert_eq!(order, vec![(11, Some(1)), (10, Some(2)), (12, Some(3))]);
            }
            other => panic!("{other:?}"),
        }
        assert!(r.is_over());
    }

    #[test]
    fn a_finish_from_far_back_is_refused() {
        let t0 = Instant::now();
        let mut r = race(t0);
        r.tick(t0 + Duration::from_secs(3));
        r.update_state(10, at(400.0));
        assert!(r.finish(10, t0 + Duration::from_secs(20)).is_err());
    }

    #[test]
    fn the_others_get_a_grace_period_after_the_winner() {
        let t0 = Instant::now();
        let mut r = race(t0);
        let go = t0 + Duration::from_secs(3);
        r.tick(go);
        r.update_state(10, at(1000.0));
        r.update_state(11, at(700.0));
        r.update_state(12, at(300.0));
        r.finish(10, go + Duration::from_secs(50)).unwrap();
        assert_eq!(r.tick(go + Duration::from_secs(79)), None);
        match r.tick(go + Duration::from_secs(80)) {
            Some(RaceEvent::Over(results)) => {
                assert_eq!(results[0].place, Some(1));
                // The rest by distance.
                assert_eq!((results[1].id, results[1].place), (11, None));
                assert_eq!(results[2].id, 12);
            }
            other => panic!("{other:?}"),
        }
    }

    #[test]
    fn leavers_drop_out_and_an_empty_race_ends() {
        let t0 = Instant::now();
        let mut r = race(t0);
        let go = t0 + Duration::from_secs(3);
        r.tick(go);
        r.update_state(10, at(100.0));
        assert!(r.leave(10));
        assert!(!r.leave(10));
        assert_eq!(r.present(), vec![11, 12]);
        // Its car is no longer sent.
        r.update_state(11, at(50.0));
        match r.states() {
            ServerMessage::States { players } => assert_eq!(players.iter().map(|p| p.id).collect::<Vec<_>>(), vec![11]),
            other => panic!("{other:?}"),
        }
        r.leave(11);
        r.leave(12);
        assert!(matches!(r.tick(go + Duration::from_secs(1)), Some(RaceEvent::Over(_))));
    }

    #[test]
    fn a_whole_course_race_learns_its_length_from_the_players() {
        let t0 = Instant::now();
        let mut r = race(t0);
        r.length = None;
        assert!(matches!(r.match_found(10), ServerMessage::MatchFound { race_length, .. } if race_length == 0.0));
        let go = t0 + Duration::from_secs(3);
        r.tick(go);
        r.update_state(10, at(9500.0));
        // No finish can be checked until the length is known.
        assert!(r.finish(10, go + Duration::from_secs(600)).is_err());
        // Nonsense and outsiders are ignored; the first real report counts.
        r.set_course_length(10, f64::NAN);
        r.set_course_length(99, 5000.0);
        r.set_course_length(11, 10_000.0);
        r.set_course_length(12, 2000.0);
        assert_eq!(r.length, Some(10_000.0));
        r.update_state(10, at(9990.0));
        assert!(r.finish(10, go + Duration::from_secs(601)).is_ok());
        r.update_state(11, at(3000.0));
        assert!(r.finish(11, go + Duration::from_secs(602)).is_err(), "only 30% of the way");
    }

    #[test]
    fn distances_are_kept_within_the_course() {
        let t0 = Instant::now();
        let mut r = race(t0);
        r.tick(t0 + Duration::from_secs(3));
        r.update_state(10, at(5000.0));
        r.update_state(11, CarState { x: f64::INFINITY, ..at(10.0) });
        let results = r.results();
        let a = results.iter().find(|x| x.id == 10).unwrap();
        assert_eq!(a.distance, 1000.0);
        let b = results.iter().find(|x| x.id == 11).unwrap();
        assert_eq!(b.distance, 0.0, "a non-finite pose is ignored");
    }
}
