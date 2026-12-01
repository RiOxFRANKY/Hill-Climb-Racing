#pragma once

#include "../terrain/bridge.h"
#include "../terrain/terrain.h"
#include "../vehicle/vehicle.h"

#include <QSet>
#include <QVector>
#include <QString>

namespace Core {

class GameCore {
public:
    GameCore() = default;

    void loadCourse(const QString &resourcePath = QStringLiteral(":/assets/terrain_10km.json"));
    void generateCourse(quint32 seed, int map = 0);
    void resetGame();
    void tick(double frameTime);
    void updatePhysics(double dt);

    [[nodiscard]] QPointF cameraTarget() const;

    void handleKeyPress(int key);
    void handleKeyRelease(int key);
    void clearKeys();
    [[nodiscard]] bool isKeyPressed(int key) const;
    void togglePause();
    // Ends the run now, for this reason (unless it is over already).
    void endRun(const QString &reason);

    // On-screen pedals, held by touch or mouse alongside the keyboard.
    enum class Pedal { Gas, Brake, Boost };
    void setPedal(Pedal pedal, bool down);

    [[nodiscard]] bool accelerating() const;
    [[nodiscard]] bool reversing() const;
    [[nodiscard]] bool boosting() const;

    [[nodiscard]] const Terrain::TerrainManager &terrain() const { return m_terrain; }
    [[nodiscard]] const Terrain::BridgeSet &bridges() const { return m_bridges; }
    [[nodiscard]] Terrain::TerrainManager &terrain() { return m_terrain; }
    [[nodiscard]] const Vehicle::VehicleEntity &vehicle() const { return m_vehicle; }
    [[nodiscard]] Vehicle::VehicleEntity &vehicle() { return m_vehicle; }

    [[nodiscard]] double cameraX() const { return m_cameraX; }
    [[nodiscard]] double cameraY() const { return m_cameraY; }
    [[nodiscard]] double survivalTime() const { return m_survivalTime; }
    [[nodiscard]] int currentSection() const { return m_currentSection; }
    [[nodiscard]] double zoneBannerTime() const { return m_zoneBannerTime; }
    [[nodiscard]] int score() const { return m_score; }
    [[nodiscard]] int coins() const { return m_coins; }
    [[nodiscard]] bool isPaused() const { return m_paused; }
    [[nodiscard]] bool isGameOver() const { return m_gameOver; }
    [[nodiscard]] bool isFinished() const { return m_finished; }
    [[nodiscard]] const QString &gameOverReason() const { return m_gameOverReason; }
    // Caught in quicksand: how long ago (seconds), and the point on the
    // ground under the car when it was caught (world pixels).
    [[nodiscard]] bool isStuck() const { return m_stuck; }
    [[nodiscard]] double stuckTime() const { return m_stuckTime; }
    [[nodiscard]] QPointF stuckAt() const { return m_stuckAt; }
    // Caught by breaking through the ice of a frozen lake, rather than in
    // quicksand.
    [[nodiscard]] bool isThroughIce() const
    {
        return m_stuck && m_vehicle.trap() == Vehicle::VehicleEntity::Trap::Ice;
    }

    // Lightning (Swampy Vibe). Every so often a bolt picks a spot on the
    // ground about where the car will be when it lands, and the spot is
    // marked for LightningWarning seconds before the bolt strikes; for
    // LightningStrike seconds after, the bolt is shown. A bolt that lands on
    // the car ends the run.
    enum class Lightning { None, Warning, Strike };
    static constexpr double LightningWarning = 1.4;
    static constexpr double LightningStrike = 0.45;
    static constexpr double FirstLightning = 10.0;   // seconds into a run
    static constexpr double LightningEvery = 15.0;   // then every 15-25 s
    static constexpr double LightningSpread = 10.0;
    static constexpr double LightningScatter = 3.0;  // metres either side of where the car is headed
    static constexpr double StruckTime = 0.7;        // from being struck to the end of the run
    [[nodiscard]] Lightning lightning() const { return m_lightning; }
    [[nodiscard]] double lightningTime() const { return m_lightningTime; }  // seconds into the phase
    [[nodiscard]] double lightningX() const { return m_lightningX; }        // world x of the bolt
    [[nodiscard]] int lightningCount() const { return m_lightningCount; }   // bolts so far
    [[nodiscard]] bool isStruck() const { return m_struck; }

    // Asteroids (The Real Excursion). Rocks fall out of the sky all the
    // time: one every AsteroidEvery to AsteroidEvery + AsteroidSpread
    // seconds, each taking AsteroidFall seconds from appearing above the
    // screen to hitting the ground, where the spot is marked all the way
    // down. AsteroidAimed of them are aimed at where the car will be when
    // they land if it keeps going as it is, give or take AsteroidScatter
    // metres; the rest land 5-15 m to one side or the other of that spot. A
    // rock that hits the car, on the way down or as it lands, ends the run.
    struct Asteroid {
        QPointF from;          // world px: where it appears
        QPointF to;            // where it lands, on the ground (or where it hit the car)
        double radius = 0.0;   // px
        double time = 0.0;     // seconds since it appeared
        double spin = 0.0;     // turns per second
        int sprite = 0;        // which of the four rocks
        bool hitCar = false;
    };
    static constexpr double AsteroidFall = 1.8;
    static constexpr double AsteroidImpact = 2.2;     // seconds the impact shows
    static constexpr double FirstAsteroid = 3.0;      // seconds into a run
    static constexpr double AsteroidEvery = 1.4;
    static constexpr double AsteroidSpread = 1.6;
    static constexpr double AsteroidAimed = 0.2;      // share aimed at the car
    static constexpr double AsteroidScatter = 5.0;    // metres
    static constexpr double SmashedTime = 1.1;        // from being hit to the end of the run
    [[nodiscard]] const QVector<Asteroid> &asteroids() const { return m_asteroids; }
    // Where an asteroid is now (world px): on its way down, or landed.
    [[nodiscard]] static QPointF asteroidPosition(const Asteroid &asteroid);
    [[nodiscard]] bool isSmashed() const { return m_smashed; }
    [[nodiscard]] int asteroidCount() const { return m_asteroidCount; }
    [[nodiscard]] const QSet<int> &keys() const { return m_keys; }

private:
    Terrain::TerrainManager m_terrain;
    Terrain::BridgeSet m_bridges;
    Vehicle::VehicleEntity m_vehicle;
    QSet<int> m_keys;
    bool m_gasPedal = false;
    bool m_brakePedal = false;
    bool m_boostPedal = false;

    double m_cameraX = 0.0;
    double m_cameraY = 0.0;
    double m_survivalTime = 0.0;
    int m_currentSection = -1;
    double m_zoneBannerDelay = 0.5;
    double m_zoneBannerTime = 0.0;
    int m_score = 0;
    int m_coins = 0;
    bool m_paused = false;
    bool m_gameOver = false;
    bool m_finished = false;
    QString m_gameOverReason;
    bool m_stuck = false;
    double m_stuckTime = 0.0;
    QPointF m_stuckAt;

    void updateLightning(double dt);
    Lightning m_lightning = Lightning::None;
    double m_lightningTime = 0.0;
    double m_nextLightning = 0.0;  // seconds until the next bolt is chosen
    double m_lightningX = 0.0;
    int m_lightningCount = 0;
    bool m_struck = false;
    double m_struckTime = 0.0;

    void updateAsteroids(double dt);
    // Whether a rock of this radius at this point touches the car.
    [[nodiscard]] bool asteroidHitsCar(const QPointF &at, double radius) const;
    QVector<Asteroid> m_asteroids;
    double m_nextAsteroid = 0.0;
    int m_asteroidCount = 0;
    bool m_smashed = false;
    double m_smashedTime = 0.0;
};

} // namespace Core
