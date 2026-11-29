//! The hub: one task that owns every player, the queues and the races.
//! Connections send it what their players say; it answers through each
//! player's outbox, and on every tick starts races, ends them and sends out
//! everyone's cars.

use crate::config::Config;
use crate::matchmaker::Matchmaker;
use crate::mode::Mode;
use crate::protocol::{ClientMessage, MatchId, PlayerId, ServerMessage};
use crate::race::{Race, RaceEvent, RaceSetup};
use rand::Rng;
use std::collections::HashMap;
use std::time::Instant;
use tokio::sync::mpsc;
use tracing::{debug, info, warn};

/// Messages waiting to go out to one player.
pub type Outbox = mpsc::UnboundedSender<ServerMessage>;

#[derive(Debug)]
pub enum HubEvent {
    Connected { id: PlayerId, outbox: Outbox },
    Message { id: PlayerId, message: ClientMessage },
    Disconnected { id: PlayerId },
}

#[derive(Clone, Copy, Debug, PartialEq)]
enum Status {
    Idle,
    Queued(Mode),
    Racing(MatchId),
}

struct Player {
    name: String,
    car: u8,
    outbox: Outbox,
    status: Status,
}

const MAX_NAME: usize = 16;

/// A name fit to show over a car: printable, trimmed, at most 16 characters.
pub fn clean_name(name: &str, id: PlayerId) -> String {
    let cleaned: String = name
        .chars()
        .filter(|c| !c.is_control())
        .collect::<String>()
        .trim()
        .chars()
        .take(MAX_NAME)
        .collect();
    if cleaned.is_empty() {
        format!("PLAYER {id}")
    } else {
        cleaned
    }
}

pub struct Hub {
    config: Config,
    players: HashMap<PlayerId, Player>,
    matchmaker: Matchmaker,
    races: HashMap<MatchId, Race>,
    next_match: MatchId,
}

impl Hub {
    pub fn new(config: Config) -> Self {
        Hub { config, players: HashMap::new(), matchmaker: Matchmaker::new(), races: HashMap::new(), next_match: 1 }
    }

    /// Runs until every sender of events is gone.
    pub async fn run(mut self, mut events: mpsc::UnboundedReceiver<HubEvent>) {
        let mut tick = tokio::time::interval(self.config.tick);
        tick.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Skip);
        loop {
            tokio::select! {
                event = events.recv() => match event {
                    Some(event) => self.handle(event, Instant::now()),
                    None => break,
                },
                _ = tick.tick() => self.tick(Instant::now()),
            }
        }
    }

    fn send(&self, to: PlayerId, message: ServerMessage) {
        if let Some(player) = self.players.get(&to) {
            // A closed outbox just means the player is on its way out.
            let _ = player.outbox.send(message);
        }
    }

    fn send_all(&self, to: &[PlayerId], message: &ServerMessage) {
        for &id in to {
            self.send(id, message.clone());
        }
    }

    pub fn handle(&mut self, event: HubEvent, now: Instant) {
        match event {
            HubEvent::Connected { id, outbox } => {
                let name = clean_name("", id);
                info!(id, "player connected");
                self.players.insert(id, Player { name: name.clone(), car: 0, outbox, status: Status::Idle });
                self.send(id, ServerMessage::Welcome { id, name });
            }
            HubEvent::Message { id, message } => self.message(id, message, now),
            HubEvent::Disconnected { id } => {
                info!(id, "player disconnected");
                self.leave_queue(id);
                self.leave_race(id);
                self.players.remove(&id);
            }
        }
    }

    fn message(&mut self, id: PlayerId, message: ClientMessage, now: Instant) {
        let Some(status) = self.players.get(&id).map(|p| p.status) else {
            return;
        };
        match message {
            ClientMessage::Hello { name, car } => {
                let name = clean_name(&name, id);
                if let Some(player) = self.players.get_mut(&id) {
                    player.name = name.clone();
                    player.car = car;
                }
                self.send(id, ServerMessage::Welcome { id, name });
            }
            ClientMessage::Course { length } => {
                if let Status::Racing(match_id) = status {
                    if let Some(race) = self.races.get_mut(&match_id) {
                        race.set_course_length(id, length);
                    }
                }
            }
            ClientMessage::JoinQueue { mode } => {
                if let Status::Racing(_) = status {
                    self.send(id, ServerMessage::Error { message: "already in a race".into() });
                    return;
                }
                let previous = self.matchmaker.mode_of(id);
                self.matchmaker.join(id, mode);
                self.set_status(id, Status::Queued(mode));
                debug!(id, %mode, "joined queue");
                if let Some(previous) = previous.filter(|&p| p != mode) {
                    self.announce_queue(previous);
                }
                self.make_matches(mode, now);
                self.announce_queue(mode);
            }
            ClientMessage::LeaveQueue => {
                if self.leave_queue(id) {
                    self.set_status(id, Status::Idle);
                    self.send(id, ServerMessage::QueueLeft);
                }
            }
            ClientMessage::State(state) => {
                if let Status::Racing(match_id) = status {
                    if let Some(race) = self.races.get_mut(&match_id) {
                        race.update_state(id, state);
                    }
                }
            }
            ClientMessage::Finished { .. } => {
                let Status::Racing(match_id) = status else { return };
                let Some(race) = self.races.get_mut(&match_id) else { return };
                match race.finish(id, now) {
                    Ok(message) => {
                        let present = race.present();
                        info!(id, match_id, "finished");
                        self.send_all(&present, &message);
                    }
                    Err(why) => {
                        warn!(id, match_id, why, "finish refused");
                        self.send(id, ServerMessage::Error { message: format!("finish refused: {why}") });
                    }
                }
            }
            ClientMessage::LeaveMatch => {
                if self.leave_race(id) {
                    self.set_status(id, Status::Idle);
                }
            }
        }
    }

    fn set_status(&mut self, id: PlayerId, status: Status) {
        if let Some(player) = self.players.get_mut(&id) {
            player.status = status;
        }
    }

    /// Takes a player out of its queue, telling the rest of that queue.
    fn leave_queue(&mut self, id: PlayerId) -> bool {
        match self.matchmaker.leave(id) {
            Some(mode) => {
                self.announce_queue(mode);
                true
            }
            None => false,
        }
    }

    /// Takes a player out of its race, telling the others.
    fn leave_race(&mut self, id: PlayerId) -> bool {
        let Some(Status::Racing(match_id)) = self.players.get(&id).map(|p| p.status) else {
            return false;
        };
        let Some(race) = self.races.get_mut(&match_id) else { return false };
        if !race.leave(id) {
            return false;
        }
        let present = race.present();
        info!(id, match_id, "left the race");
        self.send_all(&present, &ServerMessage::PlayerLeft { id });
        true
    }

    /// Tells everyone in a mode's queue where they stand.
    fn announce_queue(&self, mode: Mode) {
        let queue = self.matchmaker.queue(mode);
        for (at, &id) in queue.iter().enumerate() {
            self.send(
                id,
                ServerMessage::Queued { mode, position: at + 1, waiting: queue.len(), needed: mode.players() },
            );
        }
    }

    /// Starts a race for every full group at the front of a mode's queue.
    fn make_matches(&mut self, mode: Mode, now: Instant) {
        for group in self.matchmaker.take_groups(mode) {
            let id = self.next_match;
            self.next_match += 1;
            let mut rng = rand::rng();
            let map = self.config.maps[rng.random_range(0..self.config.maps.len())];
            let seed = rng.random_range(1..=1_000_000u32);
            let players: Vec<(PlayerId, String, u8)> = group
                .iter()
                .map(|&p| {
                    let player = self.players.get(&p);
                    (p, player.map(|pl| pl.name.clone()).unwrap_or_default(), player.map_or(0, |pl| pl.car))
                })
                .collect();
            let race = Race::new(
                RaceSetup {
                    id,
                    mode,
                    map,
                    seed,
                    length: self.config.race_length,
                    checkpoint_every: self.config.checkpoint_every,
                    countdown: self.config.countdown,
                    finish_grace: self.config.finish_grace,
                },
                players,
                now,
            );
            info!(match_id = id, %mode, map, seed, players = ?group, "match found");
            for &p in &group {
                self.set_status(p, Status::Racing(id));
                self.send(p, race.match_found(p));
            }
            self.races.insert(id, race);
        }
    }

    pub fn tick(&mut self, now: Instant) {
        let mut over = Vec::new();
        for (&match_id, race) in self.races.iter_mut() {
            let present = race.present();
            match race.tick(now) {
                Some(RaceEvent::Go) => {
                    info!(match_id, "go");
                    for &id in &present {
                        if let Some(p) = self.players.get(&id) {
                            let _ = p.outbox.send(ServerMessage::Go);
                        }
                    }
                }
                Some(RaceEvent::Over(results)) => {
                    info!(match_id, "race over");
                    let message = ServerMessage::RaceOver { results };
                    for &id in &present {
                        if let Some(p) = self.players.get(&id) {
                            let _ = p.outbox.send(message.clone());
                        }
                    }
                    over.push(match_id);
                    continue;
                }
                None => {}
            }
            if race.is_racing() {
                let states = race.states();
                for &id in &present {
                    if let Some(p) = self.players.get(&id) {
                        let _ = p.outbox.send(states.clone());
                    }
                }
            }
        }
        for match_id in over {
            self.races.remove(&match_id);
            for player in self.players.values_mut() {
                if player.status == Status::Racing(match_id) {
                    player.status = Status::Idle;
                }
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::protocol::CarState;
    use std::time::Duration;

    struct Client {
        id: PlayerId,
        inbox: mpsc::UnboundedReceiver<ServerMessage>,
    }

    impl Client {
        fn drain(&mut self) -> Vec<ServerMessage> {
            let mut out = Vec::new();
            while let Ok(m) = self.inbox.try_recv() {
                out.push(m);
            }
            out
        }
    }

    fn connect(hub: &mut Hub, id: PlayerId, now: Instant) -> Client {
        let (outbox, inbox) = mpsc::unbounded_channel();
        hub.handle(HubEvent::Connected { id, outbox }, now);
        hub.handle(HubEvent::Message { id, message: ClientMessage::Hello { name: format!("P{id}"), car: (id % 2) as u8 } }, now);
        let mut c = Client { id, inbox };
        c.drain();
        c
    }

    fn say(hub: &mut Hub, c: &Client, message: ClientMessage, now: Instant) {
        hub.handle(HubEvent::Message { id: c.id, message }, now);
    }

    fn config() -> Config {
        Config { countdown: Duration::from_secs(3), maps: vec![3], race_length: Some(1000.0), ..Config::default() }
    }

    #[test]
    fn names_are_cleaned() {
        assert_eq!(clean_name("  Ann\n ", 1), "Ann");
        assert_eq!(clean_name("", 7), "PLAYER 7");
        assert_eq!(clean_name("ABCDEFGHIJKLMNOPQRSTU", 1).chars().count(), 16);
    }

    #[test]
    fn a_full_queue_becomes_a_race_and_the_next_player_waits() {
        let t0 = Instant::now();
        let mut hub = Hub::new(config());
        let mut clients: Vec<Client> = (1..=4).map(|id| connect(&mut hub, id, t0)).collect();
        for c in &clients[..2] {
            say(&mut hub, c, ClientMessage::JoinQueue { mode: Mode::Three }, t0);
        }
        // The second in line hears it is second of two, needing three.
        let last = clients[1].drain().pop().unwrap();
        assert_eq!(last, ServerMessage::Queued { mode: Mode::Three, position: 2, waiting: 2, needed: 3 });
        // Someone waiting for another mode does not count.
        say(&mut hub, &clients[3], ClientMessage::JoinQueue { mode: Mode::Four }, t0);
        say(&mut hub, &clients[2], ClientMessage::JoinQueue { mode: Mode::Three }, t0);
        for c in &mut clients[..3] {
            let found = c.drain().into_iter().find(|m| matches!(m, ServerMessage::MatchFound { .. }));
            match found {
                Some(ServerMessage::MatchFound { you, players, map, mode, .. }) => {
                    assert_eq!(you, c.id);
                    assert_eq!(map, 3);
                    assert_eq!(mode, Mode::Three);
                    let names: Vec<_> = players.iter().map(|p| p.name.as_str()).collect();
                    assert_eq!(names, ["P1", "P2", "P3"]);
                    // Each with the car it said it drives.
                    let cars: Vec<_> = players.iter().map(|p| p.car).collect();
                    assert_eq!(cars, [1, 0, 1]);
                }
                other => panic!("player {} got {other:?}", c.id),
            }
        }
        assert!(clients[3].drain().iter().all(|m| !matches!(m, ServerMessage::MatchFound { .. })));
    }

    #[test]
    fn a_race_runs_from_go_to_results() {
        let t0 = Instant::now();
        let mut hub = Hub::new(config());
        let mut clients: Vec<Client> = (1..=3).map(|id| connect(&mut hub, id, t0)).collect();
        for c in &clients {
            say(&mut hub, c, ClientMessage::JoinQueue { mode: Mode::Three }, t0);
        }
        let go = t0 + Duration::from_secs(3);
        hub.tick(go);
        for c in &mut clients {
            assert!(c.drain().contains(&ServerMessage::Go));
        }
        // Everyone sees everyone's car.
        for (i, c) in clients.iter().enumerate() {
            let state = CarState { x: 100.0 * i as f64, distance: 990.0, ..Default::default() };
            say(&mut hub, c, ClientMessage::State(state), go);
        }
        hub.tick(go + Duration::from_millis(50));
        for c in &mut clients {
            let states = c.drain().into_iter().find_map(|m| match m {
                ServerMessage::States { players } => Some(players),
                _ => None,
            });
            assert_eq!(states.map(|p| p.len()), Some(3));
        }
        // The third leaves; the other two finish.
        say(&mut hub, &clients[2], ClientMessage::LeaveMatch, go);
        assert!(clients[0].drain().contains(&ServerMessage::PlayerLeft { id: 3 }));
        say(&mut hub, &clients[1], ClientMessage::Finished { time: 0.0 }, go + Duration::from_secs(40));
        say(&mut hub, &clients[0], ClientMessage::Finished { time: 0.0 }, go + Duration::from_secs(41));
        hub.tick(go + Duration::from_secs(42));
        let results = clients[0].drain().into_iter().find_map(|m| match m {
            ServerMessage::RaceOver { results } => Some(results),
            _ => None,
        });
        let results = results.expect("race over");
        let order: Vec<_> = results.iter().map(|r| (r.id, r.place, r.left)).collect();
        assert_eq!(order, vec![(2, Some(1), false), (1, Some(2), false), (3, None, true)]);
        // Free to queue again.
        say(&mut hub, &clients[0], ClientMessage::JoinQueue { mode: Mode::Five }, go + Duration::from_secs(43));
        assert!(matches!(clients[0].drain().last(), Some(ServerMessage::Queued { mode: Mode::Five, .. })));
    }

    #[test]
    fn dropping_out_of_the_queue_updates_the_others() {
        let t0 = Instant::now();
        let mut hub = Hub::new(config());
        let mut a = connect(&mut hub, 1, t0);
        let mut b = connect(&mut hub, 2, t0);
        say(&mut hub, &a, ClientMessage::JoinQueue { mode: Mode::Five }, t0);
        say(&mut hub, &b, ClientMessage::JoinQueue { mode: Mode::Five }, t0);
        b.drain();
        hub.handle(HubEvent::Disconnected { id: 1 }, t0);
        assert_eq!(
            b.drain().pop(),
            Some(ServerMessage::Queued { mode: Mode::Five, position: 1, waiting: 1, needed: 5 })
        );
        a.drain();
        say(&mut hub, &b, ClientMessage::LeaveQueue, t0);
        assert_eq!(b.drain().pop(), Some(ServerMessage::QueueLeft));
    }
}
