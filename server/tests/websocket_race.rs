//! Runs the real server on a local port and plays races through it over
//! WebSockets, as the game would.

use futures_util::{SinkExt, StreamExt};
use hillclimb_server::config::Config;
use serde_json::{json, Value};
use std::time::Duration;
use tokio::net::{TcpListener, TcpStream};
use tokio_tungstenite::tungstenite::Message;
use tokio_tungstenite::{MaybeTlsStream, WebSocketStream};

type Socket = WebSocketStream<MaybeTlsStream<TcpStream>>;

async fn start(config: Config) -> String {
    let listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
    let addr = listener.local_addr().unwrap();
    tokio::spawn(hillclimb_server::serve(listener, config));
    format!("ws://{addr}")
}

struct Player {
    socket: Socket,
    id: u64,
}

impl Player {
    async fn join(url: &str, name: &str) -> Player {
        let (socket, _) = tokio_tungstenite::connect_async(url).await.unwrap();
        let mut p = Player { socket, id: 0 };
        p.send(json!({"type": "hello", "name": name})).await;
        // The first welcome comes on connecting, the second after hello.
        let named = p.expect("welcome", |m| m["name"] == name).await;
        p.id = named["id"].as_u64().unwrap();
        p
    }

    async fn send(&mut self, value: Value) {
        self.socket.send(Message::text(value.to_string())).await.unwrap();
    }

    /// Waits (up to 5 s) for a message of this type that passes `check`,
    /// skipping others.
    async fn expect(&mut self, kind: &str, check: impl Fn(&Value) -> bool) -> Value {
        let wait = async {
            loop {
                let frame = self.socket.next().await.expect("socket closed").unwrap();
                if let Message::Text(text) = frame {
                    let value: Value = serde_json::from_str(&text).unwrap();
                    if value["type"] == kind && check(&value) {
                        return value;
                    }
                }
            }
        };
        tokio::time::timeout(Duration::from_secs(5), wait)
            .await
            .unwrap_or_else(|_| panic!("no {kind} message"))
    }

    /// Whether a message of this type arrives within `within`.
    async fn hears(&mut self, kind: &str, within: Duration) -> bool {
        let wait = async {
            while let Some(Ok(frame)) = self.socket.next().await {
                if let Message::Text(text) = frame {
                    let value: Value = serde_json::from_str(&text).unwrap();
                    if value["type"] == kind {
                        return true;
                    }
                }
            }
            false
        };
        tokio::time::timeout(within, wait).await.unwrap_or(false)
    }

    async fn drive_to(&mut self, distance: f64) {
        self.send(json!({
            "type": "state", "x": distance * 80.0, "y": 300.0, "angle": 0.0,
            "rear_x": 0.0, "rear_y": 0.0, "rear_angle": 0.0,
            "front_x": 0.0, "front_y": 0.0, "front_angle": 0.0,
            "distance": distance,
        }))
        .await;
    }
}

fn quick() -> Config {
    Config {
        countdown: Duration::from_millis(200),
        finish_grace: Duration::from_secs(30),
        race_length: Some(500.0),
        lengths: vec![0.0, 500.0, 1000.0],
        maps: vec![2, 4],
        ..Config::default()
    }
}

#[tokio::test]
async fn the_first_three_in_line_race_and_the_fourth_waits() {
    let url = start(quick()).await;
    let mut players = Vec::new();
    for name in ["ANN", "BEN", "CAT", "DAN"] {
        let mut p = Player::join(&url, name).await;
        p.send(json!({"type": "join_queue", "mode": 3})).await;
        players.push(p);
    }

    // ANN waited longest, so ANN picks the race; the others are told.
    let ann = players[0].id;
    for p in &mut players[..3] {
        let setup = p.expect("match_setup", |_| true).await;
        assert_eq!(setup["host"], ann);
        assert_eq!(setup["maps"], json!([2, 4]));
        assert_eq!(setup["lengths"], json!([0.0, 500.0, 1000.0]));
    }
    players[1].send(json!({"type": "choose_race", "map": 2, "length": 1000})).await;
    players[1].expect("error", |_| true).await;
    players[0].send(json!({"type": "choose_race", "map": 4, "length": 500})).await;

    let mut match_id = None;
    for p in &mut players[..3] {
        let found = p.expect("match_found", |_| true).await;
        assert_eq!(found["you"], p.id);
        assert_eq!(found["map"], 4);
        assert_eq!(found["race_length"], 500.0);
        assert_eq!(found["checkpoint_every"], 250.0);
        let names: Vec<_> = found["players"].as_array().unwrap().iter().map(|p| p["name"].clone()).collect();
        assert_eq!(names, ["ANN", "BEN", "CAT"]);
        assert!(match_id.is_none() || match_id == Some(found["match_id"].clone()));
        match_id = Some(found["match_id"].clone());
    }
    // DAN is now first in line, waiting for two more.
    players[3].expect("queued", |m| m["position"] == 1 && m["waiting"] == 1 && m["needed"] == 3).await;
    assert!(!players[3].hears("match_found", Duration::from_millis(300)).await);

    for p in &mut players[..3] {
        p.expect("go", |_| true).await;
    }

    // Each sees all three cars.
    for (i, p) in players[..3].iter_mut().enumerate() {
        p.drive_to(100.0 + i as f64).await;
    }
    for p in &mut players[..3] {
        p.expect("states", |m| m["players"].as_array().unwrap().len() == 3).await;
    }

    // BEN wins, ANN second, CAT quits.
    players[1].drive_to(500.0).await;
    players[0].drive_to(499.0).await;
    tokio::time::sleep(Duration::from_millis(100)).await;
    players[1].send(json!({"type": "finished", "time": 1.0})).await;
    players[0].expect("player_finished", |m| m["place"] == 1).await;
    players[0].send(json!({"type": "finished", "time": 2.0})).await;
    players[2].send(json!({"type": "leave_match"})).await;

    let over = players[0].expect("race_over", |_| true).await;
    let results = over["results"].as_array().unwrap();
    let summary: Vec<_> = results.iter().map(|r| (r["name"].clone(), r["place"].clone(), r["left"].clone())).collect();
    assert_eq!(
        summary,
        vec![
            (json!("BEN"), json!(1), json!(false)),
            (json!("ANN"), json!(2), json!(false)),
            (json!("CAT"), Value::Null, json!(true)),
        ]
    );
}

#[tokio::test]
async fn each_mode_fills_on_its_own() {
    let url = start(quick()).await;
    // Four players for the 4-player mode, with a 5-player hopeful mixed in.
    let mut fives = Player::join(&url, "FIVE").await;
    fives.send(json!({"type": "join_queue", "mode": 5})).await;
    let mut fours = Vec::new();
    for i in 0..4 {
        let mut p = Player::join(&url, &format!("F{i}")).await;
        p.send(json!({"type": "join_queue", "mode": 4})).await;
        fours.push(p);
    }
    for p in &mut fours {
        let setup = p.expect("match_setup", |_| true).await;
        assert_eq!(setup["mode"], 4);
        assert_eq!(setup["players"].as_array().unwrap().len(), 4);
    }
    assert!(!fives.hears("match_setup", Duration::from_millis(300)).await);
}

#[tokio::test]
async fn the_server_picks_if_the_host_does_not() {
    let url = start(Config { choose_time: Duration::from_millis(300), ..quick() }).await;
    let mut players = Vec::new();
    for name in ["ANN", "BEN", "CAT"] {
        let mut p = Player::join(&url, name).await;
        p.send(json!({"type": "join_queue", "mode": 3})).await;
        players.push(p);
    }
    for p in &mut players {
        let found = p.expect("match_found", |_| true).await;
        assert_eq!(found["race_length"], 500.0, "the server's usual length");
    }
}

#[tokio::test]
async fn bad_input_gets_an_error_not_a_crash() {
    let url = start(quick()).await;
    let mut p = Player::join(&url, "ODD").await;
    p.send(json!({"type": "join_queue", "mode": 7})).await;
    p.expect("error", |_| true).await;
    p.send(json!({"type": "teleport"})).await;
    p.expect("error", |_| true).await;
    // Still connected and able to queue.
    p.send(json!({"type": "join_queue", "mode": 3})).await;
    p.expect("queued", |m| m["position"] == 1).await;
}
