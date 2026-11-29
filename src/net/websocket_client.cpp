#include "websocket_client.h"

#include <QCryptographicHash>
#include <QRandomGenerator>

namespace Net {

namespace {
constexpr quint8 Continuation = 0x0;
constexpr quint8 Text = 0x1;
constexpr quint8 Binary = 0x2;
constexpr quint8 Close = 0x8;
constexpr quint8 Ping = 0x9;
constexpr quint8 Pong = 0xA;
// The server only sends small messages; anything bigger is a broken stream.
constexpr quint64 MaxMessage = 1 << 20;
const QByteArray Guid = QByteArrayLiteral("258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
} // namespace

WebSocketClient::WebSocketClient(QObject *parent)
    : QObject(parent)
{
    connect(&m_socket, &QTcpSocket::connected, this, &WebSocketClient::onSocketConnected);
    connect(&m_socket, &QTcpSocket::readyRead, this, &WebSocketClient::onReadyRead);
    connect(&m_socket, &QTcpSocket::disconnected, this, &WebSocketClient::onSocketDisconnected);
    connect(&m_socket, &QTcpSocket::errorOccurred, this, [this] {
        if (m_state != State::Closed)
            fail(m_socket.errorString());
    });
}

void WebSocketClient::open(const QUrl &url)
{
    if (m_state != State::Closed)
        m_socket.abort();
    if (url.scheme() != QLatin1String("ws") || url.host().isEmpty()) {
        m_state = State::Closed;
        emit errorOccurred(tr("Only ws:// server addresses are supported, not \"%1\".").arg(url.toString()));
        emit disconnected();
        return;
    }
    m_url = url;
    m_buffer.clear();
    m_message.clear();
    m_state = State::Connecting;
    m_socket.connectToHost(url.host(), static_cast<quint16>(url.port(80)));
}

void WebSocketClient::close()
{
    if (m_state == State::Open) {
        m_state = State::Closing;
        sendFrame(Close, QByteArray::fromHex("03e8"));  // 1000: normal closure
        m_socket.disconnectFromHost();
    } else if (m_state != State::Closed) {
        m_state = State::Closed;
        m_socket.abort();
        emit disconnected();
    }
}

void WebSocketClient::sendText(const QString &text)
{
    if (m_state == State::Open)
        sendFrame(Text, text.toUtf8());
}

void WebSocketClient::onSocketConnected()
{
    m_socket.setSocketOption(QAbstractSocket::LowDelayOption, 1);
    QByteArray nonce(16, Qt::Uninitialized);
    for (char &c : nonce)
        c = static_cast<char>(QRandomGenerator::global()->bounded(256));
    m_key = nonce.toBase64();
    QByteArray path = m_url.path(QUrl::FullyEncoded).toUtf8();
    if (path.isEmpty())
        path = "/";
    if (m_url.hasQuery())
        path += '?' + m_url.query(QUrl::FullyEncoded).toUtf8();
    QByteArray host = m_url.host(QUrl::FullyEncoded).toUtf8();
    if (m_url.port() != -1)
        host += ':' + QByteArray::number(m_url.port());
    const QByteArray request = "GET " + path + " HTTP/1.1\r\n"
                               "Host: " + host + "\r\n"
                               "Upgrade: websocket\r\n"
                               "Connection: Upgrade\r\n"
                               "Sec-WebSocket-Key: " + m_key + "\r\n"
                               "Sec-WebSocket-Version: 13\r\n"
                               "\r\n";
    m_state = State::Handshake;
    m_socket.write(request);
}

void WebSocketClient::onReadyRead()
{
    m_buffer += m_socket.readAll();
    if (m_state == State::Handshake && !readHandshake())
        return;
    if (m_state == State::Open || m_state == State::Closing)
        readFrames();
}

bool WebSocketClient::readHandshake()
{
    const qsizetype end = m_buffer.indexOf("\r\n\r\n");
    if (end < 0) {
        if (m_buffer.size() > 16 * 1024)
            fail(tr("The server's reply was not a WebSocket handshake."));
        return false;
    }
    const QList<QByteArray> lines = m_buffer.left(end).split('\n');
    m_buffer.remove(0, end + 4);
    if (lines.isEmpty() || !lines.first().contains(" 101")) {
        fail(tr("The server refused the connection (%1).").arg(QString::fromLatin1(lines.value(0).trimmed())));
        return false;
    }
    QByteArray accept;
    for (const QByteArray &line : lines) {
        const qsizetype colon = line.indexOf(':');
        if (colon > 0 && line.left(colon).trimmed().toLower() == "sec-websocket-accept")
            accept = line.mid(colon + 1).trimmed();
    }
    const QByteArray expected = QCryptographicHash::hash(m_key + Guid, QCryptographicHash::Sha1).toBase64();
    if (accept != expected) {
        fail(tr("The server's WebSocket handshake did not check out."));
        return false;
    }
    m_state = State::Open;
    emit connected();
    return true;
}

void WebSocketClient::readFrames()
{
    for (;;) {
        if (m_buffer.size() < 2)
            return;
        const auto byte = [this](qsizetype i) { return static_cast<quint8>(m_buffer.at(i)); };
        const bool fin = byte(0) & 0x80;
        const quint8 opcode = byte(0) & 0x0F;
        const bool masked = byte(1) & 0x80;
        quint64 length = byte(1) & 0x7F;
        qsizetype at = 2;
        if (length == 126) {
            if (m_buffer.size() < 4)
                return;
            length = (quint64(byte(2)) << 8) | byte(3);
            at = 4;
        } else if (length == 127) {
            if (m_buffer.size() < 10)
                return;
            length = 0;
            for (int i = 0; i < 8; ++i)
                length = (length << 8) | byte(2 + i);
            at = 10;
        }
        if (length > MaxMessage) {
            fail(tr("The server sent a message that was far too big."));
            return;
        }
        QByteArray mask;
        if (masked) {
            if (m_buffer.size() < at + 4)
                return;
            mask = m_buffer.mid(at, 4);
            at += 4;
        }
        if (static_cast<quint64>(m_buffer.size() - at) < length)
            return;
        QByteArray payload = m_buffer.mid(at, static_cast<qsizetype>(length));
        m_buffer.remove(0, at + static_cast<qsizetype>(length));
        if (masked) {
            for (qsizetype i = 0; i < payload.size(); ++i)
                payload[i] = static_cast<char>(payload[i] ^ mask[i % 4]);
        }

        switch (opcode) {
        case Text:
        case Binary:
        case Continuation:
            if (opcode != Continuation) {
                m_message = payload;
                m_messageOpcode = opcode;
            } else {
                m_message += payload;
            }
            if (static_cast<quint64>(m_message.size()) > MaxMessage) {
                fail(tr("The server sent a message that was far too big."));
                return;
            }
            if (fin) {
                if (m_messageOpcode == Text)
                    emit textMessageReceived(QString::fromUtf8(m_message));
                m_message.clear();
            }
            break;
        case Ping:
            sendFrame(Pong, payload);
            break;
        case Pong:
            break;
        case Close:
            if (m_state == State::Open) {
                m_state = State::Closing;
                sendFrame(Close, payload.left(2));
            }
            m_socket.disconnectFromHost();
            return;
        default:
            fail(tr("The server sent an unknown kind of WebSocket frame."));
            return;
        }
    }
}

void WebSocketClient::sendFrame(quint8 opcode, const QByteArray &payload)
{
    // A client must mask every frame it sends.
    QByteArray frame;
    frame.reserve(payload.size() + 14);
    frame.append(static_cast<char>(0x80 | opcode));
    const quint64 length = static_cast<quint64>(payload.size());
    if (length < 126) {
        frame.append(static_cast<char>(0x80 | length));
    } else if (length <= 0xFFFF) {
        frame.append(static_cast<char>(0x80 | 126));
        frame.append(static_cast<char>((length >> 8) & 0xFF));
        frame.append(static_cast<char>(length & 0xFF));
    } else {
        frame.append(static_cast<char>(0x80 | 127));
        for (int i = 7; i >= 0; --i)
            frame.append(static_cast<char>((length >> (8 * i)) & 0xFF));
    }
    const quint32 maskValue = QRandomGenerator::global()->generate();
    char mask[4];
    for (int i = 0; i < 4; ++i)
        mask[i] = static_cast<char>((maskValue >> (8 * i)) & 0xFF);
    frame.append(mask, 4);
    for (qsizetype i = 0; i < payload.size(); ++i)
        frame.append(static_cast<char>(payload[i] ^ mask[i % 4]));
    m_socket.write(frame);
}

void WebSocketClient::onSocketDisconnected()
{
    if (m_state == State::Closed)
        return;
    m_state = State::Closed;
    emit disconnected();
}

void WebSocketClient::fail(const QString &error)
{
    if (m_state == State::Closed)
        return;
    m_state = State::Closed;
    m_socket.abort();
    emit errorOccurred(error);
    emit disconnected();
}

} // namespace Net
