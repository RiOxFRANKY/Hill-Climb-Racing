//! Test players for the race server: each joins a mode's queue, drives
//! along at a steady speed once the race starts, and finishes. Handy for
//! filling a race to try the game against.
//!
//!     cargo run --example bots -- --mode 3 --count 2 --speed 12
//!
//! In a race over the whole course they take it to be --course metres long
//! (default 9990, the game's courses). A bot that hosts its race (the first
//! in line) picks --map and --length (metres, or full; default the first
//! map and length on offer), after --pick-after seconds (default 0).
//!
//! They do not know the course's shape, so their cars are kept far below
//! the ground, out of sight: in the game they show in the standings and,
//! when ahead or behind, as arrows at the edge of the screen.

use futures_util::{SinkExt, StreamExt};
use serde_json::{json, Value};
use std::time::Duration;
use tokio_tungstenite::tungstenite::Message;

/// World height (px) the bots drive at: far below any course.
const BELOW: f64 = -100_000.0;

struct Options {
    url: String,
    mode: u8,
    count: usize,
    speed: f64,
    /// For a race over the whole course: how long the bots take it to be.
    course: f64,
    /// What a bot that hosts picks: a map, and a length (0 the whole course).
    map: Option<u8>,
    length: Option<f64>,
    pick_after: f64,
}

fn options() -> Result<Options, String> {
    let mut o = Options {
        url: "ws://127.0.0.1:9001".into(),
        mode: 3,
        count: 2,
        speed: 12.0,
        course: 9990.0,
        map: None,
        length: None,
        pick_after: 0.0,
    };
    let mut args = std::env::args().skip(1);
    while let Some(arg) = args.next() {
        let mut value = || args.next().ok_or(format!("{arg} needs a value"));
        match arg.as_str() {
            "--url" => o.url = value()?,
            "--mode" => o.mode = value()?.parse().map_err(|_| "bad --mode")?,
            "--count" => o.count = value()?.parse().map_err(|_| "bad --count")?,
            "--speed" => o.speed = value()?.parse().map_err(|_| "bad --speed")?,
            "--course" => o.course = value()?.parse().map_err(|_| "bad --course")?,
            "--map" => o.map = Some(value()?.parse().map_err(|_| "bad --map")?),
            "--pick-after" => o.pick_after = value()?.parse().map_err(|_| "bad --pick-after")?,
            "--length" => {
                let v = value()?;
                o.length = Some(if v.eq_ignore_ascii_case("full") { 0.0 } else { v.parse().map_err(|_| "bad --length")? });
            }
            other => {
                return Err(format!(
                    "unknown option {other:?} (--url, --mode, --count, --speed, --course, --map, --length, --pick-after)"
                ))
            }
        }
    }
    Ok(o)
}

async fn bot(
    url: String,
    name: String,
    mode: u8,
    speed: f64,
    course: f64,
    pick: (Option<u8>, Option<f64>, f64),
) -> Result<(), Box<dyn std::error::Error + Send + Sync>> {
    let (socket, _) = tokio_tungstenite::connect_async(&url).await?;
    let (mut tx, mut rx) = socket.split();
    tx.send(Message::text(json!({"type": "hello", "name": name}).to_string())).await?;
    tx.send(Message::text(json!({"type": "join_queue", "mode": mode}).to_string())).await?;

    let mut length = 0.0;
    let mut racing = false;
    let mut distance = 0.0;
    let mut finished = false;
    let mut tick = tokio::time::interval(Duration::from_millis(50));
    loop {
        tokio::select! {
            frame = rx.next() => {
                let Some(frame) = frame else { break };
                let Message::Text(text) = frame? else { continue };
                let m: Value = serde_json::from_str(&text)?;
                match m["type"].as_str() {
                    Some("queued") => println!("{name}: #{} in line, {}/{}", m["position"], m["waiting"], m["needed"]),
                    Some("match_setup") if m["host"] == m["you"] => {
                        let map = pick.0.or(m["maps"][0].as_u64().map(|v| v as u8)).unwrap_or(0);
                        let length = pick.1.or(m["lengths"][0].as_f64()).unwrap_or(0.0);
                        println!("{name}: hosting; picking map {map}, length {length}");
                        tokio::time::sleep(Duration::from_secs_f64(pick.2)).await;
                        tx.send(Message::text(json!({"type": "choose_race", "map": map, "length": length}).to_string()))
                            .await?;
                    }
                    Some("match_setup") => println!("{name}: waiting for the host to pick"),
                    Some("match_found") => {
                        length = m["race_length"].as_f64().unwrap_or(0.0);
                        if length <= 0.0 {
                            // The whole course: say how long it is, as the game does.
                            length = course;
                            tx.send(Message::text(json!({"type": "course", "length": course}).to_string())).await?;
                        }
                        println!("{name}: match {} on map {}", m["match_id"], m["map"]);
                    }
                    Some("go") => racing = true,
                    Some("race_over") => {
                        println!("{name}: race over");
                        break;
                    }
                    _ => {}
                }
            }
            _ = tick.tick(), if racing && !finished => {
                distance = f64::min(distance + speed * 0.05, length);
                let x = distance * 80.0;
                tx.send(Message::text(json!({
                    "type": "state", "x": x, "y": BELOW, "angle": 0.0,
                    "rear_x": x - 100.0, "rear_y": BELOW - 40.0, "rear_angle": -distance * 2.0,
                    "front_x": x + 100.0, "front_y": BELOW - 40.0, "front_angle": -distance * 2.0,
                    "distance": distance,
                }).to_string())).await?;
                if distance >= length {
                    finished = true;
                    tx.send(Message::text(json!({"type": "finished", "time": 0.0}).to_string())).await?;
                    println!("{name}: finished");
                }
            }
        }
    }
    Ok(())
}

#[tokio::main]
async fn main() {
    let o = match options() {
        Ok(o) => o,
        Err(e) => {
            eprintln!("{e}");
            std::process::exit(2);
        }
    };
    let bots: Vec<_> = (1..=o.count)
        .map(|i| tokio::spawn(bot(o.url.clone(), format!("BOT {i}"), o.mode, o.speed, o.course, (o.map, o.length, o.pick_after))))
        .collect();
    for b in bots {
        if let Ok(Err(e)) = b.await {
            eprintln!("bot failed: {e}");
        }
    }
}
