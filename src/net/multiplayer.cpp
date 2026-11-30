#include "multiplayer.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSettings>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace Net {

namespace {
// The public race server; a server of your own can be set in the menu.
QString s_defaultServer = QStringLiteral("ws://147.93.170.193:9001");
QString s_defaultName;
bool s_serverGiven = false;  // on the command line, which wins over QSettings

const QString ServerKey = QStringLiteral("online/server");
const QString NameKey = QStringLiteral("online/name");
constexpr int DefaultPort = 9001;

constexpr double SendEvery = 0.05;      // 20 updates a second
constexpr double ShowBehind = 0.1;      // other cars are drawn this far in the past
constexpr double KeepSnapshots = 1.0;   // seconds of updates kept per car
constexpr double RespawnDelay = 1.6;    // from a crash to the checkpoint
constexpr double GhostNear = 3.0;       // metres: a car this close is a faint ghost...
constexpr double GhostFar = 7.0;        // ...and solid again this far away
constexpr double GhostOpacity = 0.35;

double lerp(double a, double b, double t)
{
    return a + (b - a) * t;
}
} // namespace

Multiplayer::Multiplayer(QObject *parent)
    : QObject(parent)
    , m_serverUrl(s_defaultServer)
    , m_playerName(s_defaultName)
{
    // The address and name set in the game last time, unless the command
    // line gave them; a new player gets a random name, kept from then on.
    QSettings settings;
    if (!s_serverGiven) {
        const QString saved = normalizeServer(settings.value(ServerKey).toString());
        if (!saved.isEmpty())
            m_serverUrl = saved;
    }
    if (m_playerName.isEmpty())
        m_playerName = settings.value(NameKey).toString().trimmed().left(16);
    if (m_playerName.isEmpty()) {
        m_playerName = QStringLiteral("DRIVER %1").arg(QRandomGenerator::global()->bounded(100, 1000));
        settings.setValue(NameKey, m_playerName);
    }
    m_clock.start();
    connect(&m_socket, &WebSocketClient::connected, this, &Multiplayer::onConnected);
    connect(&m_socket, &WebSocketClient::disconnected, this, &Multiplayer::onDisconnected);
    connect(&m_socket, &WebSocketClient::textMessageReceived, this, &Multiplayer::onMessage);
    connect(&m_socket, &WebSocketClient::errorOccurred, this, [this](const QString &error) {
        m_message = error;
        emit statusChanged();
    });
}

void Multiplayer::setDefaults(const QString &serverUrl, const QString &playerName)
{
    if (!serverUrl.isEmpty()) {
        s_defaultServer = serverUrl;
        s_serverGiven = true;
    }
    s_defaultName = playerName.trimmed().left(16);
}

void Multiplayer::setGame(GameController *game)
{
    if (m_game == game)
        return;
    m_game = game;
    emit gameChanged();
}

void Multiplayer::setServerUrl(const QString &url)
{
    const QString normalized = normalizeServer(url);
    if (normalized.isEmpty() || m_serverUrl == normalized)
        return;
    m_serverUrl = normalized;
    QSettings().setValue(ServerKey, m_serverUrl);
    emit settingsChanged();
}

void Multiplayer::setPlayerName(const QString &name)
{
    const QString trimmed = name.trimmed().left(16);
    if (m_playerName == trimmed || trimmed.isEmpty())
        return;
    m_playerName = trimmed;
    QSettings().setValue(NameKey, m_playerName);
    emit settingsChanged();
}

QString Multiplayer::normalizeServer(const QString &address) const
{
    QString text = address.trimmed();
    if (text.isEmpty() || text.contains(QLatin1Char(' ')))
        return {};
    if (!text.contains(QLatin1String("://")))
        text.prepend(QLatin1String("ws://"));
    QUrl url(text, QUrl::StrictMode);
    if (!url.isValid() || url.scheme().toLower() != QLatin1String("ws") || url.host().isEmpty()
        || !url.userInfo().isEmpty() || url.port() == 0)
        return {};
    url.setScheme(QStringLiteral("ws"));
    if (url.port() == -1)
        url.setPort(DefaultPort);
    return url.toString(QUrl::FullyEncoded);
}

QString Multiplayer::shortServer() const
{
    QString text = m_serverUrl;
    if (text.startsWith(QLatin1String("ws://")))
        text.remove(0, 5);
    if (text.endsWith(QLatin1Char('/')))
        text.chop(1);
    return text;
}

bool Multiplayer::active() const
{
    static const QStringList racing = {QStringLiteral("countdown"), QStringLiteral("racing"), QStringLiteral("finished"),
                                       QStringLiteral("results"), QStringLiteral("lost")};
    return racing.contains(m_status);
}

void Multiplayer::setStatus(const QString &status, const QString &message)
{
    m_status = status;
    m_message = message;
    emit statusChanged();
}

void Multiplayer::send(const QJsonObject &message)
{
    m_socket.sendText(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
}

void Multiplayer::joinQueue(int players)
{
    if (players < 3 || players > 5 || active())
        return;
    m_mode = players;
    m_queuePosition = 0;
    m_queueWaiting = 0;
    m_queueNeeded = players;
    if (m_socket.isOpen()) {
        sendHello();  // the name or car may have changed since connecting
        send({{QStringLiteral("type"), QStringLiteral("join_queue")}, {QStringLiteral("mode"), players}});
        setStatus(QStringLiteral("queued"));
        return;
    }
    m_joinWhenConnected = true;
    setStatus(QStringLiteral("connecting"));
    m_socket.open(QUrl(m_serverUrl));
}

qreal Multiplayer::chooseTimeLeft() const
{
    return m_status == QLatin1String("choosing") ? std::max(0.0, m_chooseUntil - clockNow()) : 0.0;
}

void Multiplayer::chooseRace(int map, qreal length)
{
    if (m_status != QLatin1String("choosing") || !isHost() || m_chosen)
        return;
    send({{QStringLiteral("type"), QStringLiteral("choose_race")},
          {QStringLiteral("map"), map},
          {QStringLiteral("length"), static_cast<double>(length)}});
    m_chosen = true;
    m_message.clear();
    emit statusChanged();
}

void Multiplayer::setUpMatch(const QJsonObject &setup)
{
    m_myId = setup.value(QStringLiteral("you")).toInteger(m_myId);
    m_mode = setup.value(QStringLiteral("mode")).toInt(m_mode);
    m_hostId = setup.value(QStringLiteral("host")).toInteger();
    m_hostName.clear();
    m_setupPlayers.clear();
    for (const QJsonValue &value : setup.value(QStringLiteral("players")).toArray()) {
        const QJsonObject p = value.toObject();
        const QString name = p.value(QStringLiteral("name")).toString();
        m_setupPlayers.append(name);
        if (p.value(QStringLiteral("id")).toInteger() == m_hostId)
            m_hostName = name;
    }
    m_choiceMaps = setup.value(QStringLiteral("maps")).toArray().toVariantList();
    m_choiceLengths = setup.value(QStringLiteral("lengths")).toArray().toVariantList();
    m_chooseUntil = clockNow() + setup.value(QStringLiteral("seconds")).toDouble(30.0);
    m_chosen = false;
    setStatus(QStringLiteral("choosing"));
}

void Multiplayer::cancel()
{
    m_joinWhenConnected = false;
    if (m_socket.isOpen())
        send({{QStringLiteral("type"), QStringLiteral("leave_queue")}});
    m_socket.close();
    setStatus(QStringLiteral("offline"));
}

void Multiplayer::leaveRace()
{
    if (m_socket.isOpen() && m_status != QLatin1String("results"))
        send({{QStringLiteral("type"), QStringLiteral("leave_match")}});
    m_joinWhenConnected = false;
    m_socket.close();
    m_racers.clear();
    m_checkpointXs.clear();
    m_results.clear();
    m_crashReason.clear();
    m_respawnIn = 0.0;
    if (m_game)
        m_game->endRace();
    setStatus(QStringLiteral("offline"));
    emit frameChanged();
}

void Multiplayer::sendHello()
{
    // The name others see, and the garage car they see it in.
    send({{QStringLiteral("type"), QStringLiteral("hello")},
          {QStringLiteral("name"), m_playerName},
          {QStringLiteral("car"), m_game ? m_game->car() : 0}});
}

void Multiplayer::onConnected()
{
    sendHello();
    if (m_joinWhenConnected) {
        m_joinWhenConnected = false;
        send({{QStringLiteral("type"), QStringLiteral("join_queue")}, {QStringLiteral("mode"), m_mode}});
        setStatus(QStringLiteral("queued"));
    }
}

void Multiplayer::onDisconnected()
{
    m_joinWhenConnected = false;
    if (m_status == QLatin1String("offline"))
        return;
    if (m_status == QLatin1String("results"))
        return;  // the race is over; nothing more is needed from the server
    if (active()) {
        // The race goes on locally, without the others.
        setStatus(QStringLiteral("lost"), tr("Lost the connection to the race server."));
        return;
    }
    const QString why = m_message.isEmpty() ? tr("The race server closed the connection.") : m_message;
    setStatus(QStringLiteral("offline"), tr("Could not reach the race server at %1. %2").arg(m_serverUrl, why));
}

Multiplayer::Racer *Multiplayer::racer(qint64 id)
{
    for (Racer &r : m_racers) {
        if (r.id == id)
            return &r;
    }
    return nullptr;
}

void Multiplayer::onMessage(const QString &text)
{
    const QJsonObject message = QJsonDocument::fromJson(text.toUtf8()).object();
    const QString type = message.value(QStringLiteral("type")).toString();
    if (type == QLatin1String("welcome")) {
        m_myId = message.value(QStringLiteral("id")).toInteger();
    } else if (type == QLatin1String("queued")) {
        m_mode = message.value(QStringLiteral("mode")).toInt(m_mode);
        m_queuePosition = message.value(QStringLiteral("position")).toInt();
        m_queueWaiting = message.value(QStringLiteral("waiting")).toInt();
        m_queueNeeded = message.value(QStringLiteral("needed")).toInt(m_mode);
        setStatus(QStringLiteral("queued"));
    } else if (type == QLatin1String("match_setup")) {
        setUpMatch(message);
    } else if (type == QLatin1String("match_found")) {
        startMatch(message);
    } else if (type == QLatin1String("go")) {
        m_raceTime = 0.0;
        m_countdown = 0.0;
        setStatus(QStringLiteral("racing"));
    } else if (type == QLatin1String("states")) {
        const double now = clockNow();
        const QJsonArray players = message.value(QStringLiteral("players")).toArray();
        for (const QJsonValue &value : players) {
            const QJsonObject p = value.toObject();
            Racer *r = racer(p.value(QStringLiteral("id")).toInteger());
            if (!r || r->me)
                continue;
            Pose pose;
            pose.x = p.value(QStringLiteral("x")).toDouble();
            pose.y = p.value(QStringLiteral("y")).toDouble();
            pose.angle = p.value(QStringLiteral("angle")).toDouble();
            pose.rearX = p.value(QStringLiteral("rear_x")).toDouble();
            pose.rearY = p.value(QStringLiteral("rear_y")).toDouble();
            pose.rearAngle = p.value(QStringLiteral("rear_angle")).toDouble();
            pose.frontX = p.value(QStringLiteral("front_x")).toDouble();
            pose.frontY = p.value(QStringLiteral("front_y")).toDouble();
            pose.frontAngle = p.value(QStringLiteral("front_angle")).toDouble();
            pose.distance = p.value(QStringLiteral("distance")).toDouble();
            pose.respawning = p.value(QStringLiteral("respawning")).toBool();
            r->snapshots.push_back({now, pose});
            while (r->snapshots.size() > 2 && r->snapshots.front().time < now - KeepSnapshots)
                r->snapshots.pop_front();
        }
    } else if (type == QLatin1String("player_finished")) {
        const qint64 id = message.value(QStringLiteral("id")).toInteger();
        const int place = message.value(QStringLiteral("place")).toInt();
        if (Racer *r = racer(id))
            r->place = place;
        if (id == m_myId)
            m_finishPlace = place;
    } else if (type == QLatin1String("player_left")) {
        if (Racer *r = racer(message.value(QStringLiteral("id")).toInteger()))
            r->left = true;
    } else if (type == QLatin1String("race_over")) {
        m_results.clear();
        const QJsonArray results = message.value(QStringLiteral("results")).toArray();
        for (const QJsonValue &value : results) {
            QVariantMap row = value.toObject().toVariantMap();
            row.insert(QStringLiteral("me"), value.toObject().value(QStringLiteral("id")).toInteger() == m_myId);
            m_results.append(row);
        }
        m_socket.close();
        setStatus(QStringLiteral("results"));
    } else if (type == QLatin1String("error")) {
        m_message = message.value(QStringLiteral("message")).toString();
        // A pick the server refused: the host can pick again.
        if (m_status == QLatin1String("choosing"))
            m_chosen = false;
        emit statusChanged();
    }
}

void Multiplayer::startMatch(const QJsonObject &match)
{
    m_racers.clear();
    m_results.clear();
    const qint64 you = match.value(QStringLiteral("you")).toInteger(m_myId);
    m_myId = you;
    const QJsonArray players = match.value(QStringLiteral("players")).toArray();
    for (const QJsonValue &value : players) {
        const QJsonObject p = value.toObject();
        Racer r;
        r.id = p.value(QStringLiteral("id")).toInteger();
        r.name = p.value(QStringLiteral("name")).toString();
        r.slot = p.value(QStringLiteral("slot")).toInt();
        r.car = p.value(QStringLiteral("car")).toInt();
        r.me = r.id == you;
        m_racers.push_back(r);
    }
    m_mode = match.value(QStringLiteral("mode")).toInt(m_mode);
    // 0 (the default) races the whole course, to the map's own finish line.
    const double length = match.value(QStringLiteral("race_length")).toDouble(0.0);
    m_checkpointEvery = std::max(20.0, match.value(QStringLiteral("checkpoint_every")).toDouble(250.0));
    m_countdown = match.value(QStringLiteral("countdown")).toDouble(5.0);
    m_raceTime = 0.0;
    m_sendTimer = 0.0;
    m_respawnIn = 0.0;
    m_crashReason.clear();
    m_sentFinish = false;
    m_finishPlace = 0;
    m_checkpoint = 0;
    m_sinceCheckpoint = 99.0;

    m_raceLength = length;
    if (m_game) {
        m_game->startRace(match.value(QStringLiteral("map")).toInt(), static_cast<quint32>(match.value(QStringLiteral("seed")).toInteger(1)),
                          length);
        const Terrain::TerrainManager &terrain = m_game->core().terrain();
        m_startX = terrain.spawnX();
        if (length <= 0.0) {
            // Tell the server how long the course is, so it can check finishes.
            m_raceLength = (terrain.finishX() - m_startX) / terrain.pixelsPerMetre();
            send({{QStringLiteral("type"), QStringLiteral("course")}, {QStringLiteral("length"), m_raceLength}});
        }
    }
    m_best = m_startX;
    placeCheckpoints();
    setStatus(QStringLiteral("countdown"));
    emit raceStarting();
    emit frameChanged();
}

void Multiplayer::placeCheckpoints()
{
    m_checkpointXs.clear();
    if (!m_game)
        return;
    const Terrain::TerrainManager &terrain = m_game->core().terrain();
    const double metre = terrain.pixelsPerMetre();
    // One every checkpointEvery metres from the start; one that would fall
    // in a ravine moves back to just before it, so a car put there takes the
    // jump again.
    for (double d = 0.0; d < m_raceLength - 20.0; d += m_checkpointEvery) {
        double x = m_startX + d * metre;
        if (const Terrain::TerrainGap *gap = terrain.gapAt(x))
            x = gap->start - 8.0 * metre;
        if (!m_checkpointXs.empty() && x < m_checkpointXs.back() + 20.0 * metre)
            continue;
        m_checkpointXs.push_back(x);
    }
}

Multiplayer::Pose Multiplayer::localPose() const
{
    Pose pose;
    if (!m_game)
        return pose;
    const Core::GameCore &core = m_game->core();
    const auto &chassis = core.vehicle().chassis();
    const auto &wheels = core.vehicle().wheels();
    pose.x = chassis.position.x();
    pose.y = chassis.position.y();
    pose.angle = chassis.angle;
    pose.rearX = wheels[0].position.x();
    pose.rearY = wheels[0].position.y();
    pose.rearAngle = wheels[0].angle;
    pose.frontX = wheels[1].position.x();
    pose.frontY = wheels[1].position.y();
    pose.frontAngle = wheels[1].angle;
    pose.distance = std::clamp((pose.x - m_startX) / core.terrain().pixelsPerMetre(), 0.0, m_raceLength);
    pose.respawning = !m_crashReason.isEmpty();
    return pose;
}

qreal Multiplayer::distance() const
{
    return localPose().distance;
}

Multiplayer::Pose Multiplayer::poseAt(const Racer &racer, double time) const
{
    const auto &s = racer.snapshots;
    if (s.empty())
        return {};
    if (time <= s.front().time)
        return s.front().pose;
    if (time >= s.back().time)
        return s.back().pose;
    auto after = std::find_if(s.begin(), s.end(), [time](const Snapshot &snap) { return snap.time >= time; });
    const Snapshot &b = *after;
    const Snapshot &a = *(after - 1);
    // A car put back at a checkpoint jumps there rather than sliding.
    if (std::abs(b.pose.x - a.pose.x) > 15.0 * 80.0)
        return b.pose;
    const double t = (time - a.time) / std::max(1e-6, b.time - a.time);
    Pose p;
    p.x = lerp(a.pose.x, b.pose.x, t);
    p.y = lerp(a.pose.y, b.pose.y, t);
    p.angle = lerp(a.pose.angle, b.pose.angle, t);
    p.rearX = lerp(a.pose.rearX, b.pose.rearX, t);
    p.rearY = lerp(a.pose.rearY, b.pose.rearY, t);
    p.rearAngle = lerp(a.pose.rearAngle, b.pose.rearAngle, t);
    p.frontX = lerp(a.pose.frontX, b.pose.frontX, t);
    p.frontY = lerp(a.pose.frontY, b.pose.frontY, t);
    p.frontAngle = lerp(a.pose.frontAngle, b.pose.frontAngle, t);
    p.distance = lerp(a.pose.distance, b.pose.distance, t);
    p.respawning = b.pose.respawning;
    return p;
}

void Multiplayer::update(qreal frameTime)
{
    if (!m_game || !active())
        return;
    const double dt = std::clamp(static_cast<double>(frameTime), 0.0, 0.1);
    const Core::GameCore &core = m_game->core();

    if (m_status == QLatin1String("countdown")) {
        m_countdown = std::max(0.0, m_countdown - dt);
        emit frameChanged();
        return;
    }
    if (m_status == QLatin1String("results")) {
        emit frameChanged();
        return;
    }

    const bool racing = m_status == QLatin1String("racing") || m_status == QLatin1String("lost");
    if (racing)
        m_raceTime += dt;
    m_sinceCheckpoint += dt;

    // Checkpoints count once the car is past them with a tyre on the ground
    // (not just flying over), and never while it is crashing.
    const auto &chassis = core.vehicle().chassis();
    if (!core.isGameOver() && core.vehicle().wheelContacts() > 0)
        m_best = std::max(m_best, chassis.position.x());
    int reached = 0;
    for (int i = 0; i < static_cast<int>(m_checkpointXs.size()); ++i) {
        if (m_checkpointXs[i] <= m_best)
            reached = i;
    }
    if (reached > m_checkpoint) {
        m_checkpoint = reached;
        m_sinceCheckpoint = 0.0;
    }

    if (core.isGameOver()) {
        if (core.isFinished()) {
            if (!m_sentFinish && m_status == QLatin1String("racing")) {
                m_sentFinish = true;
                send({{QStringLiteral("type"), QStringLiteral("finished")}, {QStringLiteral("time"), m_raceTime}});
                setStatus(QStringLiteral("finished"));
            } else if (m_status == QLatin1String("lost") && !m_sentFinish) {
                m_sentFinish = true;
            }
        } else if (m_crashReason.isEmpty()) {
            // A crash: back to the last checkpoint in a moment.
            m_crashReason = core.gameOverReason();
            m_respawnIn = RespawnDelay;
        }
    }
    if (!m_crashReason.isEmpty()) {
        m_respawnIn -= dt;
        if (m_respawnIn <= 0.0) {
            m_respawnIn = 0.0;
            m_crashReason.clear();
            if (!m_checkpointXs.empty())
                m_game->respawnAt(m_checkpointXs[std::clamp(m_checkpoint, 0, static_cast<int>(m_checkpointXs.size()) - 1)]);
        }
    }

    m_sendTimer += dt;
    if (m_status == QLatin1String("racing") && m_sendTimer >= SendEvery) {
        m_sendTimer = std::fmod(m_sendTimer, SendEvery);
        const Pose p = localPose();
        send({
            {QStringLiteral("type"), QStringLiteral("state")},
            {QStringLiteral("x"), p.x},
            {QStringLiteral("y"), p.y},
            {QStringLiteral("angle"), p.angle},
            {QStringLiteral("rear_x"), p.rearX},
            {QStringLiteral("rear_y"), p.rearY},
            {QStringLiteral("rear_angle"), p.rearAngle},
            {QStringLiteral("front_x"), p.frontX},
            {QStringLiteral("front_y"), p.frontY},
            {QStringLiteral("front_angle"), p.frontAngle},
            {QStringLiteral("distance"), p.distance},
            {QStringLiteral("respawning"), p.respawning},
        });
    }
    emit frameChanged();
}

QVariantList Multiplayer::standings() const
{
    struct Row {
        QString name;
        double distance;
        int place;
        int slot;
        bool me;
        bool left;
    };
    std::vector<Row> rows;
    const double now = clockNow() - ShowBehind;
    for (const Racer &r : m_racers) {
        const double d = r.me ? distance() : poseAt(r, now).distance;
        const int place = r.me ? m_finishPlace : r.place;
        rows.push_back({r.name, place > 0 ? m_raceLength : d, place, r.slot, r.me, r.left});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
        if (a.left != b.left)
            return !a.left;
        if ((a.place > 0) != (b.place > 0))
            return a.place > 0;
        if (a.place > 0)
            return a.place < b.place;
        return a.distance > b.distance;
    });
    QVariantList list;
    for (const Row &row : rows) {
        list.append(QVariantMap{
            {QStringLiteral("name"), row.name},
            {QStringLiteral("distance"), row.distance},
            {QStringLiteral("place"), row.place},
            {QStringLiteral("slot"), row.slot},
            {QStringLiteral("me"), row.me},
            {QStringLiteral("left"), row.left},
        });
    }
    return list;
}

int Multiplayer::place() const
{
    const QVariantList rows = standings();
    for (int i = 0; i < rows.size(); ++i) {
        if (rows.at(i).toMap().value(QStringLiteral("me")).toBool())
            return i + 1;
    }
    return 0;
}

QVariantList Multiplayer::remoteCars() const
{
    QVariantList cars;
    if (!m_game || m_racers.empty())
        return cars;
    const double metre = m_game->core().terrain().pixelsPerMetre();
    const auto &mine = m_game->core().vehicle().chassis().position;
    const double now = clockNow() - ShowBehind;
    for (const Racer &r : m_racers) {
        if (r.me || r.left || r.snapshots.empty())
            continue;
        const Pose p = poseAt(r, now);
        const QPointF body = m_game->worldToScreen(QPointF(p.x, p.y));
        const QPointF rear = m_game->worldToScreen(QPointF(p.rearX, p.rearY));
        const QPointF front = m_game->worldToScreen(QPointF(p.frontX, p.frontY));
        const double apart = std::hypot(p.x - mine.x(), p.y - mine.y()) / metre;
        const double solid = std::clamp((apart - GhostNear) / (GhostFar - GhostNear), 0.0, 1.0);
        const int side = body.x() < -120.0 ? -1 : body.x() > GameController::DesignWidth + 120.0 ? 1 : 0;
        constexpr double Degrees = 180.0 / 3.14159265358979323846;
        cars.append(QVariantMap{
            {QStringLiteral("name"), r.name},
            {QStringLiteral("slot"), r.slot},
            {QStringLiteral("car"), r.car},
            {QStringLiteral("x"), body.x()},
            {QStringLiteral("y"), body.y()},
            {QStringLiteral("rotation"), -p.angle * Degrees},
            {QStringLiteral("rearX"), rear.x()},
            {QStringLiteral("rearY"), rear.y()},
            {QStringLiteral("rearRotation"), -p.rearAngle * Degrees},
            {QStringLiteral("frontX"), front.x()},
            {QStringLiteral("frontY"), front.y()},
            {QStringLiteral("frontRotation"), -p.frontAngle * Degrees},
            {QStringLiteral("opacity"), GhostOpacity + (1.0 - GhostOpacity) * solid},
            {QStringLiteral("side"), side},
            {QStringLiteral("ahead"), (p.x - mine.x()) / metre},
            {QStringLiteral("respawning"), p.respawning},
            {QStringLiteral("finished"), r.place > 0},
        });
    }
    return cars;
}

QVariantList Multiplayer::checkpoints() const
{
    QVariantList flags;
    if (!m_game)
        return flags;
    const Terrain::TerrainManager &terrain = m_game->core().terrain();
    for (int i = 1; i < static_cast<int>(m_checkpointXs.size()); ++i) {
        const double x = m_checkpointXs[i];
        const QPointF at = m_game->worldToScreen(QPointF(x, terrain.surfaceHeight(x)));
        if (at.x() < -200.0 || at.x() > GameController::DesignWidth + 200.0)
            continue;
        flags.append(QVariantMap{
            {QStringLiteral("x"), at.x()},
            {QStringLiteral("y"), at.y()},
            {QStringLiteral("index"), i},
            {QStringLiteral("passed"), i <= m_checkpoint},
        });
    }
    return flags;
}

} // namespace Net
