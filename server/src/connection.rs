//! One player's WebSocket: reads its JSON messages and hands them to the
//! hub, and writes out whatever the hub puts in its outbox.

use crate::hub::HubEvent;
use crate::protocol::{ClientMessage, PlayerId, ServerMessage};
use futures_util::{SinkExt, StreamExt};
use tokio::net::TcpStream;
use tokio::sync::mpsc;
use tokio_tungstenite::tungstenite::protocol::WebSocketConfig;
use tokio_tungstenite::tungstenite::Message;
use tracing::{debug, warn};

/// Bigger messages are refused: a player only ever sends small ones.
const MAX_MESSAGE: usize = 16 * 1024;

pub async fn serve(stream: TcpStream, id: PlayerId, hub: mpsc::UnboundedSender<HubEvent>) {
    let peer = stream.peer_addr().ok();
    let _ = stream.set_nodelay(true);
    let config = WebSocketConfig::default().max_message_size(Some(MAX_MESSAGE)).max_frame_size(Some(MAX_MESSAGE));
    let socket = match tokio_tungstenite::accept_async_with_config(stream, Some(config)).await {
        Ok(socket) => socket,
        Err(error) => {
            debug!(?peer, %error, "handshake failed");
            return;
        }
    };
    let (mut writer, mut reader) = socket.split();
    let (outbox, mut out) = mpsc::unbounded_channel::<ServerMessage>();
    let errors = outbox.clone();
    if hub.send(HubEvent::Connected { id, outbox }).is_err() {
        return;
    }

    let writing = tokio::spawn(async move {
        while let Some(message) = out.recv().await {
            let text = match serde_json::to_string(&message) {
                Ok(text) => text,
                Err(error) => {
                    warn!(%error, "could not encode a message");
                    continue;
                }
            };
            if writer.send(Message::text(text)).await.is_err() {
                break;
            }
        }
        let _ = writer.close().await;
    });

    while let Some(frame) = reader.next().await {
        let text = match frame {
            Ok(Message::Text(text)) => text,
            Ok(Message::Close(_)) | Err(_) => break,
            // Pings are answered by tungstenite; binary frames are not used.
            Ok(_) => continue,
        };
        match serde_json::from_str::<ClientMessage>(&text) {
            Ok(message) => {
                if hub.send(HubEvent::Message { id, message }).is_err() {
                    break;
                }
            }
            Err(error) => {
                debug!(id, %error, "bad message");
                let _ = errors.send(ServerMessage::Error { message: format!("bad message: {error}") });
            }
        }
    }

    let _ = hub.send(HubEvent::Disconnected { id });
    writing.abort();
}
