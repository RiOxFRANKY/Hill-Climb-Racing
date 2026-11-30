#pragma once

#include "../quick/game_controller.h"
#include "websocket_client.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <deque>
#include <vector>

namespace Net {

// An online race against 2-4 other players through the race server
// (server/ in this repository). It queues for a mode; once the race has its
// players, the one who waited longest (the host) picks the map and length
// while the others wait. Then it builds the course, holds the car during
// the countdown, sends where the car is
// 20 times a second and shows where everyone else is. A crash does not end
// the run: after a moment the car goes back to the last checkpoint it
// passed (one every checkpointEvery metres), with a full tank.
//
// The other cars are drawn a tenth of a second behind, blending between the
// updates the server sends, so they move smoothly. Each is drawn solid,
// except near the player's own car, where it fades to a see-through ghost.
class Multiplayer : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(GameController *game READ game WRITE setGame NOTIFY gameChanged)
    Q_PROPERTY(QString serverUrl READ serverUrl WRITE setServerUrl NOTIFY settingsChanged)
    Q_PROPERTY(QString playerName READ playerName WRITE setPlayerName NOTIFY settingsChanged)
    Q_PROPERTY(QString serverAddress READ shortServer NOTIFY settingsChanged)

    // offline, connecting, queued, choosing (the host picks the race),
    // countdown, racing, finished, results, lost
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString message READ message NOTIFY statusChanged)
    // In a race, from the countdown to the results.
    Q_PROPERTY(bool active READ active NOTIFY statusChanged)
    // During the countdown the car is held at the start.
    Q_PROPERTY(bool holding READ holding NOTIFY statusChanged)
    Q_PROPERTY(int mode READ mode NOTIFY statusChanged)
    Q_PROPERTY(int queuePosition READ queuePosition NOTIFY statusChanged)
    Q_PROPERTY(int queueWaiting READ queueWaiting NOTIFY statusChanged)
    Q_PROPERTY(int queueNeeded READ queueNeeded NOTIFY statusChanged)
    Q_PROPERTY(qreal raceLength READ raceLength NOTIFY statusChanged)
    Q_PROPERTY(qreal checkpointEvery READ checkpointEvery NOTIFY statusChanged)
    Q_PROPERTY(QVariantList results READ results NOTIFY statusChanged)
    // While choosing: whether this player picks, who does, who is racing,
    // and what can be picked (map numbers; lengths in metres, 0 for the
    // whole course).
    Q_PROPERTY(bool isHost READ isHost NOTIFY statusChanged)
    Q_PROPERTY(QString hostName READ hostName NOTIFY statusChanged)
    Q_PROPERTY(QStringList setupPlayers READ setupPlayers NOTIFY statusChanged)
    Q_PROPERTY(QVariantList choiceMaps READ choiceMaps NOTIFY statusChanged)
    Q_PROPERTY(QVariantList choiceLengths READ choiceLengths NOTIFY statusChanged)
    Q_PROPERTY(bool chosen READ chosen NOTIFY statusChanged)

    Q_PROPERTY(qreal countdown READ countdown NOTIFY frameChanged)
    Q_PROPERTY(qreal raceTime READ raceTime NOTIFY frameChanged)
    Q_PROPERTY(qreal distance READ distance NOTIFY frameChanged)
    Q_PROPERTY(int place READ place NOTIFY frameChanged)
    Q_PROPERTY(int finishPlace READ finishPlace NOTIFY frameChanged)
    Q_PROPERTY(QVariantList standings READ standings NOTIFY frameChanged)
    Q_PROPERTY(QVariantList remoteCars READ remoteCars NOTIFY frameChanged)
    Q_PROPERTY(QVariantList checkpoints READ checkpoints NOTIFY frameChanged)
    Q_PROPERTY(int checkpoint READ checkpoint NOTIFY frameChanged)
    Q_PROPERTY(qreal sinceCheckpoint READ sinceCheckpoint NOTIFY frameChanged)
    Q_PROPERTY(qreal respawnIn READ respawnIn NOTIFY frameChanged)
    Q_PROPERTY(QString crashReason READ crashReason NOTIFY frameChanged)

public:
    explicit Multiplayer(QObject *parent = nullptr);

    // From the command line (--server, --name), before the QML is loaded.
    // Otherwise the last ones set in the game are used (kept in QSettings).
    static void setDefaults(const QString &serverUrl, const QString &playerName);

    [[nodiscard]] GameController *game() const { return m_game; }
    void setGame(GameController *game);
    [[nodiscard]] QString serverUrl() const { return m_serverUrl; }
    void setServerUrl(const QString &url);
    [[nodiscard]] QString playerName() const { return m_playerName; }
    void setPlayerName(const QString &name);

    [[nodiscard]] QString status() const { return m_status; }
    [[nodiscard]] QString message() const { return m_message; }
    [[nodiscard]] bool active() const;
    [[nodiscard]] bool holding() const { return m_status == QLatin1String("countdown"); }
    [[nodiscard]] int mode() const { return m_mode; }
    [[nodiscard]] int queuePosition() const { return m_queuePosition; }
    [[nodiscard]] int queueWaiting() const { return m_queueWaiting; }
    [[nodiscard]] int queueNeeded() const { return m_queueNeeded; }
    [[nodiscard]] qreal raceLength() const { return m_raceLength; }
    [[nodiscard]] qreal checkpointEvery() const { return m_checkpointEvery; }
    [[nodiscard]] QVariantList results() const { return m_results; }
    [[nodiscard]] bool isHost() const { return m_hostId != 0 && m_hostId == m_myId; }
    [[nodiscard]] QString hostName() const { return m_hostName; }
    [[nodiscard]] QStringList setupPlayers() const { return m_setupPlayers; }
    [[nodiscard]] QVariantList choiceMaps() const { return m_choiceMaps; }
    [[nodiscard]] QVariantList choiceLengths() const { return m_choiceLengths; }
    [[nodiscard]] bool chosen() const { return m_chosen; }
    // Seconds left for the host to pick before the server does.
    Q_INVOKABLE qreal chooseTimeLeft() const;

    [[nodiscard]] qreal countdown() const { return m_countdown; }
    [[nodiscard]] qreal raceTime() const { return m_raceTime; }
    [[nodiscard]] qreal distance() const;
    [[nodiscard]] int place() const;
    [[nodiscard]] int finishPlace() const { return m_finishPlace; }
    [[nodiscard]] QVariantList standings() const;
    [[nodiscard]] QVariantList remoteCars() const;
    [[nodiscard]] QVariantList checkpoints() const;
    [[nodiscard]] int checkpoint() const { return m_checkpoint; }
    [[nodiscard]] qreal sinceCheckpoint() const { return m_sinceCheckpoint; }
    [[nodiscard]] qreal respawnIn() const { return m_respawnIn; }
    [[nodiscard]] QString crashReason() const { return m_crashReason; }

    // A server address as typed in the game ("192.168.1.20",
    // "race.example.com:9001", "ws://host:9001/path") as a ws:// URL,
    // with port 9001 if none is given; empty if it is not usable.
    Q_INVOKABLE QString normalizeServer(const QString &address) const;
    // The address without "ws://", for showing in the menu.
    [[nodiscard]] QString shortServer() const;

    // Connects if need be and queues for a 3-, 4- or 5-player race.
    Q_INVOKABLE void joinQueue(int players);
    // The host's pick: a map number and a length in metres (0 for the whole
    // course), from choiceMaps and choiceLengths. The race starts on it.
    Q_INVOKABLE void chooseRace(int map, qreal length);
    // Leaves the queue (or the race being picked, or gives up connecting)
    // and disconnects.
    Q_INVOKABLE void cancel();
    // Quits the race (or leaves the results) and goes back to the normal course.
    Q_INVOKABLE void leaveRace();
    // Once a frame, after the game has moved on.
    Q_INVOKABLE void update(qreal frameTime);

signals:
    void gameChanged();
    void settingsChanged();
    void statusChanged();
    void frameChanged();
    // A match was found: the race's course is built and the countdown starts.
    void raceStarting();

private:
    struct Pose {
        double x = 0, y = 0, angle = 0;
        double rearX = 0, rearY = 0, rearAngle = 0;
        double frontX = 0, frontY = 0, frontAngle = 0;
        double distance = 0;
        bool respawning = false;
    };
    struct Snapshot {
        double time;
        Pose pose;
    };
    struct Racer {
        qint64 id = 0;
        QString name;
        int slot = 0;
        int car = 0;  // from the garage
        bool me = false;
        bool left = false;
        int place = 0;  // finishing place, 0 until finished
        std::deque<Snapshot> snapshots;
    };

    void setStatus(const QString &status, const QString &message = QString());
    void sendHello();
    void send(const QJsonObject &message);
    void onConnected();
    void onDisconnected();
    void onMessage(const QString &text);
    void setUpMatch(const QJsonObject &setup);
    void startMatch(const QJsonObject &match);
    void placeCheckpoints();
    [[nodiscard]] Pose localPose() const;
    [[nodiscard]] Pose poseAt(const Racer &racer, double time) const;
    [[nodiscard]] double clockNow() const { return m_clock.elapsed() / 1000.0; }
    Racer *racer(qint64 id);

    QPointer<GameController> m_game;
    WebSocketClient m_socket;
    QElapsedTimer m_clock;
    QString m_serverUrl;
    QString m_playerName;

    QString m_status = QStringLiteral("offline");
    QString m_message;
    bool m_joinWhenConnected = false;
    int m_mode = 3;
    int m_queuePosition = 0;
    int m_queueWaiting = 0;
    int m_queueNeeded = 0;
    qint64 m_myId = 0;

    // The race being picked.
    qint64 m_hostId = 0;
    QString m_hostName;
    QStringList m_setupPlayers;
    QVariantList m_choiceMaps;
    QVariantList m_choiceLengths;
    double m_chooseUntil = 0.0;  // clockNow() when the server picks instead
    bool m_chosen = false;

    // The race.
    std::vector<Racer> m_racers;
    double m_raceLength = 0.0;
    double m_checkpointEvery = 250.0;
    double m_startX = 0.0;
    std::vector<double> m_checkpointXs;  // world x of each checkpoint, 0 at the start
    int m_checkpoint = 0;
    double m_sinceCheckpoint = 99.0;
    double m_best = 0.0;  // furthest x reached
    double m_countdown = 0.0;
    double m_raceTime = 0.0;
    double m_sendTimer = 0.0;
    double m_respawnIn = 0.0;
    QString m_crashReason;
    bool m_sentFinish = false;
    int m_finishPlace = 0;
    QVariantList m_results;
};

} // namespace Net
