//! The queues: one per mode, first come first served. As soon as a mode's
//! queue holds enough players for a race, the ones who have waited longest
//! are taken out together.

use crate::mode::Mode;
use crate::protocol::PlayerId;
use std::collections::{HashMap, VecDeque};

#[derive(Debug, Default)]
pub struct Matchmaker {
    queues: HashMap<Mode, VecDeque<PlayerId>>,
}

impl Matchmaker {
    pub fn new() -> Self {
        Self::default()
    }

    /// Puts a player at the back of a mode's queue, leaving any queue it was
    /// in. Joining the same queue again keeps its place.
    pub fn join(&mut self, player: PlayerId, mode: Mode) {
        if self.mode_of(player) == Some(mode) {
            return;
        }
        self.leave(player);
        self.queues.entry(mode).or_default().push_back(player);
    }

    /// Takes a player out of whichever queue it is in. Returns the mode it
    /// was waiting for, if any.
    pub fn leave(&mut self, player: PlayerId) -> Option<Mode> {
        for (mode, queue) in self.queues.iter_mut() {
            if let Some(at) = queue.iter().position(|&p| p == player) {
                queue.remove(at);
                return Some(*mode);
            }
        }
        None
    }

    pub fn mode_of(&self, player: PlayerId) -> Option<Mode> {
        self.queues
            .iter()
            .find(|(_, queue)| queue.contains(&player))
            .map(|(mode, _)| *mode)
    }

    /// Where a player stands in its queue: 1 is next.
    pub fn position(&self, player: PlayerId) -> Option<usize> {
        self.queues
            .values()
            .find_map(|queue| queue.iter().position(|&p| p == player))
            .map(|at| at + 1)
    }

    pub fn len(&self, mode: Mode) -> usize {
        self.queues.get(&mode).map_or(0, VecDeque::len)
    }

    /// Takes every full group off the front of a mode's queue, oldest first,
    /// each in the order its players joined.
    pub fn take_groups(&mut self, mode: Mode) -> Vec<Vec<PlayerId>> {
        let needed = mode.players();
        let Some(queue) = self.queues.get_mut(&mode) else {
            return Vec::new();
        };
        let mut groups = Vec::new();
        while queue.len() >= needed {
            groups.push(queue.drain(..needed).collect());
        }
        groups
    }

    /// Puts players back at the very front of a mode's queue, in the order
    /// given: a race that fell through before it started gives them back
    /// their places.
    pub fn put_back(&mut self, mode: Mode, players: &[PlayerId]) {
        for &p in players {
            self.leave(p);
        }
        let queue = self.queues.entry(mode).or_default();
        for &p in players.iter().rev() {
            queue.push_front(p);
        }
    }

    /// The players in a mode's queue, front first.
    pub fn queue(&self, mode: Mode) -> Vec<PlayerId> {
        self.queues.get(&mode).map(|q| q.iter().copied().collect()).unwrap_or_default()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_first_players_in_line_get_the_race() {
        let mut m = Matchmaker::new();
        for p in 1..=4 {
            m.join(p, Mode::Three);
        }
        assert_eq!(m.take_groups(Mode::Three), vec![vec![1, 2, 3]]);
        // The fourth keeps waiting, now at the front.
        assert_eq!(m.queue(Mode::Three), vec![4]);
        assert_eq!(m.position(4), Some(1));
    }

    #[test]
    fn modes_are_matched_separately() {
        let mut m = Matchmaker::new();
        m.join(1, Mode::Three);
        m.join(2, Mode::Four);
        m.join(3, Mode::Three);
        m.join(4, Mode::Four);
        m.join(5, Mode::Five);
        assert!(m.take_groups(Mode::Three).is_empty());
        assert!(m.take_groups(Mode::Four).is_empty());
        m.join(6, Mode::Three);
        assert_eq!(m.take_groups(Mode::Three), vec![vec![1, 3, 6]]);
        assert_eq!(m.queue(Mode::Four), vec![2, 4]);
        assert_eq!(m.queue(Mode::Five), vec![5]);
    }

    #[test]
    fn several_groups_come_out_oldest_first() {
        let mut m = Matchmaker::new();
        for p in 1..=10 {
            m.join(p, Mode::Four);
        }
        assert_eq!(m.take_groups(Mode::Four), vec![vec![1, 2, 3, 4], vec![5, 6, 7, 8]]);
        assert_eq!(m.queue(Mode::Four), vec![9, 10]);
    }

    #[test]
    fn switching_mode_moves_to_the_back_of_the_new_queue() {
        let mut m = Matchmaker::new();
        m.join(1, Mode::Five);
        m.join(2, Mode::Three);
        m.join(1, Mode::Three);
        assert_eq!(m.queue(Mode::Five), Vec::<PlayerId>::new());
        assert_eq!(m.queue(Mode::Three), vec![2, 1]);
        // Rejoining the same queue keeps the place.
        m.join(2, Mode::Three);
        assert_eq!(m.queue(Mode::Three), vec![2, 1]);
    }

    #[test]
    fn players_put_back_go_to_the_front_in_order() {
        let mut m = Matchmaker::new();
        m.join(9, Mode::Three);
        m.put_back(Mode::Three, &[1, 2]);
        assert_eq!(m.queue(Mode::Three), vec![1, 2, 9]);
    }

    #[test]
    fn leaving_closes_the_gap() {
        let mut m = Matchmaker::new();
        for p in 1..=3 {
            m.join(p, Mode::Three);
        }
        // Not a full group any more once the second one leaves.
        assert_eq!(m.leave(2), Some(Mode::Three));
        assert_eq!(m.leave(2), None);
        assert!(m.take_groups(Mode::Three).is_empty());
        assert_eq!(m.position(3), Some(2));
        assert_eq!(m.mode_of(3), Some(Mode::Three));
    }
}
