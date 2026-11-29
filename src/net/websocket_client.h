#pragma once

#include <QByteArray>
#include <QObject>
#include <QTcpSocket>
#include <QUrl>

namespace Net {

// A small WebSocket client (RFC 6455) on a plain TCP socket, enough for the
// race server: ws:// only, text messages, ping/pong and close. Built on
// Qt Network, so the game needs no extra Qt module for online races.
class WebSocketClient : public QObject
{
    Q_OBJECT

public:
    explicit WebSocketClient(QObject *parent = nullptr);

    // Connects to a ws://host:port/path URL. Emits connected() once the
    // handshake is done, or errorOccurred() and disconnected().
    void open(const QUrl &url);
    void close();
    [[nodiscard]] bool isOpen() const { return m_state == State::Open; }
    void sendText(const QString &text);

signals:
    void connected();
    void disconnected();
    void textMessageReceived(const QString &message);
    void errorOccurred(const QString &error);

private:
    enum class State { Closed, Connecting, Handshake, Open, Closing };

    void onSocketConnected();
    void onReadyRead();
    void onSocketDisconnected();
    void fail(const QString &error);
    bool readHandshake();
    void readFrames();
    void sendFrame(quint8 opcode, const QByteArray &payload);

    QTcpSocket m_socket;
    QUrl m_url;
    QByteArray m_key;
    QByteArray m_buffer;
    QByteArray m_message;  // a fragmented message so far
    quint8 m_messageOpcode = 0;
    State m_state = State::Closed;
};

} // namespace Net
