//! Matchmaking and race relay for the hill-climb game's online races.
//!
//! - [`mode`]: the three kinds of race, for 3, 4 or 5 players.
//! - [`protocol`]: the JSON messages sent over the WebSocket.
//! - [`matchmaker`]: a first-come-first-served queue per mode.
//! - [`race`]: one race's players, cars, finishers and results.
//! - [`hub`]: the task that owns players, queues and races.
//! - [`connection`]: one player's socket.
//! - [`config`]: command-line settings.

pub mod config;
pub mod connection;
pub mod hub;
pub mod matchmaker;
pub mod mode;
pub mod protocol;
pub mod race;

use config::Config;
use hub::Hub;
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::Arc;
use tokio::net::TcpListener;
use tokio::sync::mpsc;
use tracing::info;

/// Accepts players on `listener` until the task is dropped.
pub async fn serve(listener: TcpListener, config: Config) -> std::io::Result<()> {
    let (events, inbox) = mpsc::unbounded_channel();
    tokio::spawn(Hub::new(config).run(inbox));
    let next_id = Arc::new(AtomicU64::new(1));
    info!(addr = %listener.local_addr()?, "listening for players");
    loop {
        let (stream, _) = listener.accept().await?;
        let id = next_id.fetch_add(1, Ordering::Relaxed);
        tokio::spawn(connection::serve(stream, id, events.clone()));
    }
}
