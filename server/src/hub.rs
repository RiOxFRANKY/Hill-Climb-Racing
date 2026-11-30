//! The hub: one task that owns every player, the queues and the races.
//! Connections send it what their players say; it answers through each
//! player's outbox, and on every tick starts races, ends them and sends out
//! everyone's cars.
//!
//! A full group out of a queue first goes through a setup: the player who
//! waited longest hosts, and picks the map and race length (or the server
//! picks once `choose_time` is up). If anyone drops out meanwhile, the rest
//! go back to the front of the queue, in their order.

use crate::config::Config;
use crate::matchmaker::Matchmaker;
use crate::mode::Mode;
use crate::protocol::{ClientMessage, MatchId, PlayerId, PlayerInfo, ServerMessage};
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
    /// In a race's setup, waiting for its host to pick the map and length.
    Choosing(MatchId),
    Racing(MatchId),
}

/// A race whose players are found, waiting for its host to choose.
struct Setup {
    mode: Mode,
    /// In the order they joined the queue; the first is the host.
    players: Vec<PlayerId>,
    deadline: Instant,
}

impl Setup {
    fn host(&self) -> PlayerId {
        self.players[0]
    }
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
    setups: HashMap<MatchId, Setup>,
    races: HashMap<MatchId, Race>,
    next_match: MatchId,
}

impl Hub {
    pub fn new(config: Config) -> Self {
        Hub {
            config,
            players: HashMap::new(),
            matchmaker: Matchmaker::new(),
            setups: HashMap::new(),
            races: HashMap::new(),
            next_match: 1,
        }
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
                self.leave_setup(id, now);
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
                if let Status::Racing(_) | Status::Choosing(_) = status {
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
            ClientMessage::ChooseRace { map, length } => self.choose(id, status, map, length, now),
            ClientMessage::LeaveQueue => {
                if self.leave_queue(id) || self.leave_setup(id, now) {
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
                if self.leave_setup(id, now) || self.leave_race(id) {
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

    /// The host's pick of map and length, which starts its race.
    fn choose(&mut self, id: PlayerId, status: Status, map: u8, length: f64, now: Instant) {
        let refuse = |hub: &Self, why: &str| hub.send(id, ServerMessage::Error { message: why.into() });
        let Status::Choosing(match_id) = status else {
            return refuse(self, "not in a race being set up");
        };
        let Some(setup) = self.setups.get(&match_id) else { return };
        if setup.host() != id {
            return refuse(self, "only the host picks the race");
        }
        if !self.config.maps.contains(&map) {
            return refuse(self, "that map is not raced on here");
        }
        let Some(&length) = self.config.lengths.iter().find(|&&l| (l - length).abs() < 0.5) else {
            return refuse(self, "that race length is not on offer");
        };
        let setup = self.setups.remove(&match_id).expect("looked up above");
        info!(match_id, host = id, map, length, "race chosen");
        self.start_race(match_id, setup.mode, setup.players, map, (length > 0.0).then_some(length), now);
    }

    /// Takes a player out of a race being set up. The others go back to
    /// the front of the queue, in their order, and may make a new race at
    /// once with whoever is waiting behind them.
    fn leave_setup(&mut self, id: PlayerId, now: Instant) -> bool {
        let Some(Status::Choosing(match_id)) = self.players.get(&id).map(|p| p.status) else {
            return false;
        };
        let Some(setup) = self.setups.remove(&match_id) else { return false };
        info!(id, match_id, "left before the race was chosen");
        self.set_status(id, Status::Idle);
        let rest: Vec<PlayerId> = setup.players.iter().copied().filter(|&p| p != id).collect();
        self.matchmaker.put_back(setup.mode, &rest);
        for &p in &rest {
            self.set_status(p, Status::Queued(setup.mode));
        }
        self.make_matches(setup.mode, now);
        self.announce_queue(setup.mode);
        true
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

    /// Sets up a race for every full group at the front of a mode's queue,
    /// for its host to choose (or starts it at once, on a map of the
    /// server's choosing, if hosts get no time to choose).
    fn make_matches(&mut self, mode: Mode, now: Instant) {
        for group in self.matchmaker.take_groups(mode) {
            let id = self.next_match;
            self.next_match += 1;
            if self.config.choose_time.is_zero() {
                let map = self.random_map();
                self.start_race(id, mode, group, map, self.config.race_length, now);
                continue;
            }
            let setup = Setup { mode, players: group, deadline: now + self.config.choose_time };
            info!(match_id = id, %mode, host = setup.host(), players = ?setup.players, "race found; host choosing");
            let players = self.player_infos(&setup.players);
            for &p in &setup.players {
                self.set_status(p, Status::Choosing(id));
                self.send(
                    p,
                    ServerMessage::MatchSetup {
                        match_id: id,
                        mode,
                        host: setup.host(),
                        you: p,
                        players: players.clone(),
                        maps: self.config.maps.clone(),
                        lengths: self.config.lengths.clone(),
                        seconds: self.config.choose_time.as_secs_f64(),
                    },
                );
            }
            self.setups.insert(id, setup);
        }
    }

    fn random_map(&self) -> u8 {
        self.config.maps[rand::rng().random_range(0..self.config.maps.len())]
    }

    fn player_infos(&self, group: &[PlayerId]) -> Vec<PlayerInfo> {
        group
            .iter()
            .enumerate()
            .map(|(slot, &p)| {
                let player = self.players.get(&p);
                PlayerInfo {
                    id: p,
                    name: player.map(|pl| pl.name.clone()).unwrap_or_default(),
                    slot,
                    car: player.map_or(0, |pl| pl.car),
                }
            })
            .collect()
    }

    /// Starts a race: the countdown runs from now.
    fn start_race(&mut self, id: MatchId, mode: Mode, group: Vec<PlayerId>, map: u8, length: Option<f64>, now: Instant) {
        let seed = rand::rng().random_range(1..=1_000_000u32);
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
                length,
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

    pub fn tick(&mut self, now: Instant) {
        // Hosts out of time: the server picks the map, at the usual length.
        let late: Vec<MatchId> = self.setups.iter().filter(|(_, s)| now >= s.deadline).map(|(&id, _)| id).collect();
        for match_id in late {
            if let Some(setup) = self.setups.remove(&match_id) {
                let map = self.random_map();
                info!(match_id, map, "host did not choose in time");
                self.start_race(match_id, setup.mode, setup.players, map, self.config.race_length, now);
            }
        }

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

    /// Races start as soon as the queue fills (hosts get no time to choose).
    fn config() -> Config {
        Config {
            countdown: Duration::from_secs(3),
            maps: vec![3],
            race_length: Some(1000.0),
            choose_time: Duration::ZERO,
            ..Config::default()
        }
    }

    /// The host has 20 s to pick from maps 1 and 3, the whole course or 2 km.
    fn hosted() -> Config {
        Config {
            choose_time: Duration::from_secs(20),
            maps: vec![1, 3],
            lengths: vec![0.0, 2000.0],
            ..config()
        }
    }

    fn queue_three(hub: &mut Hub, now: Instant) -> Vec<Client> {
        let clients: Vec<Client> = (1..=3).map(|id| connect(hub, id, now)).collect();
        for c in &clients {
            say(hub, c, ClientMessage::JoinQueue { mode: Mode::Three }, now);
        }
        clients
    }

    fn found(c: &mut Client) -> Option<(u8, f64)> {
        c.drain().into_iter().find_map(|m| match m {
            ServerMessage::MatchFound { map, race_length, .. } => Some((map, race_length)),
            _ => None,
        })
    }

    #[test]
    fn the_first_in_line_hosts_and_picks_the_race() {
        let t0 = Instant::now();
        let mut hub = Hub::new(hosted());
        let mut clients = queue_three(&mut hub, t0);
        for c in &mut clients {
            let setup = c.drain().into_iter().find_map(|m| match m {
                ServerMessage::MatchSetup { host, you, players, maps, lengths, seconds, .. } => {
                    Some((host, you, players.len(), maps, lengths, seconds))
                }
                _ => None,
            });
            assert_eq!(setup, Some((1, c.id, 3, vec![1, 3], vec![0.0, 2000.0], 20.0)));
        }
        // Only the host picks, and only from what is on offer.
        say(&mut hub, &clients[1], ClientMessage::ChooseRace { map: 1, length: 2000.0 }, t0);
        assert!(matches!(clients[1].drain().pop(), Some(ServerMessage::Error { .. })));
        say(&mut hub, &clients[0], ClientMessage::ChooseRace { map: 0, length: 2000.0 }, t0);
        assert!(matches!(clients[0].drain().pop(), Some(ServerMessage::Error { .. })));
        say(&mut hub, &clients[0], ClientMessage::ChooseRace { map: 1, length: 1234.0 }, t0);
        assert!(matches!(clients[0].drain().pop(), Some(ServerMessage::Error { .. })));
        // A real pick starts the race for everyone.
        say(&mut hub, &clients[0], ClientMessage::ChooseRace { map: 1, length: 2000.0 }, t0);
        for c in &mut clients {
            assert_eq!(found(c), Some((1, 2000.0)));
        }
    }

    #[test]
    fn the_whole_course_is_a_length_of_zero() {
        let t0 = Instant::now();
        let mut hub = Hub::new(hosted());
        let mut clients = queue_three(&mut hub, t0);
        say(&mut hub, &clients[0], ClientMessage::ChooseRace { map: 3, length: 0.0 }, t0);
        assert_eq!(found(&mut clients[2]), Some((3, 0.0)));
    }

    #[test]
    fn a_host_out_of_time_gets_the_servers_pick() {
        let t0 = Instant::now();
        let mut hub = Hub::new(hosted());
        let mut clients = queue_three(&mut hub, t0);
        hub.tick(t0 + Duration::from_secs(19));
        assert_eq!(found(&mut clients[0]), None);
        hub.tick(t0 + Duration::from_secs(20));
        let (map, length) = found(&mut clients[0]).expect("race started");
        assert!(map == 1 || map == 3);
        assert_eq!(length, 1000.0, "the configured length");
    }

    #[test]
    fn leaving_the_setup_puts_the_rest_back_at_the_front() {
        let t0 = Instant::now();
        let mut hub = Hub::new(hosted());
        let mut clients = queue_three(&mut hub, t0);
        let mut late = connect(&mut hub, 9, t0);
        say(&mut hub, &late, ClientMessage::JoinQueue { mode: Mode::Three }, t0);
        // The host leaves: 2 and 3 go back ahead of 9, which makes three
        // again, so a new race is set up at once with 2 as its host.
        say(&mut hub, &clients[0], ClientMessage::LeaveQueue, t0);
        assert_eq!(clients[0].drain().pop(), Some(ServerMessage::QueueLeft));
        for c in clients[1..].iter_mut().chain(std::iter::once(&mut late)) {
            // The latest setup (2 and 3 also had the first one).
            let setup = c.drain().into_iter().rev().find_map(|m| match m {
                ServerMessage::MatchSetup { host, players, .. } => {
                    Some((host, players.iter().map(|p| p.id).collect::<Vec<_>>()))
                }
                _ => None,
            });
            assert_eq!(setup, Some((2, vec![2, 3, 9])));
        }
        // Someone who drops out now leaves the other two waiting, in order.
        hub.handle(HubEvent::Disconnected { id: 9 }, t0);
        assert_eq!(
            clients[2].drain().pop(),
            Some(ServerMessage::Queued { mode: Mode::Three, position: 2, waiting: 2, needed: 3 })
        );
        // And the old host can queue again.
        say(&mut hub, &clients[0], ClientMessage::JoinQueue { mode: Mode::Three }, t0);
        assert!(matches!(clients[0].drain().pop(), Some(ServerMessage::MatchSetup { host: 2, .. })));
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
