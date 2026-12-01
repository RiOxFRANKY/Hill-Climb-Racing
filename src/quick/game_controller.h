#pragma once

#include "../core/game_core.h"

#include <QList>
#include <QStringList>
#include <QObject>
#include <QPointF>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

// Exposes the simulation to QML: input in, per-frame state out. Positions are
// already converted to the 1920x1080 design space the QML scene is laid out in.
class GameController : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(qreal cameraX READ cameraX NOTIFY frameChanged)
    Q_PROPERTY(QPointF chassisPos READ chassisPos NOTIFY frameChanged)
    Q_PROPERTY(qreal chassisRotation READ chassisRotation NOTIFY frameChanged)
    Q_PROPERTY(QPointF rearWheelPos READ rearWheelPos NOTIFY frameChanged)
    Q_PROPERTY(qreal rearWheelRotation READ rearWheelRotation NOTIFY frameChanged)
    Q_PROPERTY(QPointF frontWheelPos READ frontWheelPos NOTIFY frameChanged)
    Q_PROPERTY(qreal frontWheelRotation READ frontWheelRotation NOTIFY frameChanged)
    Q_PROPERTY(qreal rearWheelMud READ rearWheelMud NOTIFY frameChanged)
    Q_PROPERTY(qreal frontWheelMud READ frontWheelMud NOTIFY frameChanged)
    Q_PROPERTY(bool tyresSunk READ tyresSunk NOTIFY frameChanged)
    Q_PROPERTY(QPointF carSpriteOffset READ carSpriteOffset CONSTANT)
    Q_PROPERTY(qreal carSpriteScale READ carSpriteScale CONSTANT)
    Q_PROPERTY(qreal wheelSpriteRadius READ wheelSpriteRadius CONSTANT)
    Q_PROPERTY(QPointF finishPos READ finishPos NOTIFY frameChanged)
    Q_PROPERTY(QVariantList pickups READ pickups NOTIFY frameChanged)
    Q_PROPERTY(QVariantList bridgePlanks READ bridgePlanks NOTIFY frameChanged)
    Q_PROPERTY(QVariantList bridgePosts READ bridgePosts NOTIFY frameChanged)
    Q_PROPERTY(bool stuck READ stuck NOTIFY frameChanged)
    Q_PROPERTY(qreal stuckTime READ stuckTime NOTIFY frameChanged)
    Q_PROPERTY(QPointF stuckPoint READ stuckPoint NOTIFY frameChanged)
    Q_PROPERTY(bool throughIce READ throughIce NOTIFY frameChanged)
    Q_PROPERTY(QVariantMap brokenLake READ brokenLake NOTIFY frameChanged)
    Q_PROPERTY(QVariantMap iceHole READ iceHole NOTIFY frameChanged)
    Q_PROPERTY(bool iceBroken READ iceBroken NOTIFY frameChanged)
    Q_PROPERTY(qreal iceBreakTime READ iceBreakTime NOTIFY frameChanged)
    Q_PROPERTY(QPointF iceBreakPoint READ iceBreakPoint NOTIFY frameChanged)
    Q_PROPERTY(int lightningPhase READ lightningPhase NOTIFY frameChanged)
    Q_PROPERTY(qreal lightningTime READ lightningTime NOTIFY frameChanged)
    Q_PROPERTY(QPointF lightningPoint READ lightningPoint NOTIFY frameChanged)
    Q_PROPERTY(int lightningCount READ lightningCount NOTIFY frameChanged)
    Q_PROPERTY(qreal lightningWarning READ lightningWarning CONSTANT)
    Q_PROPERTY(bool struck READ struck NOTIFY frameChanged)
    Q_PROPERTY(QVariantList asteroids READ asteroids NOTIFY frameChanged)
    Q_PROPERTY(bool smashed READ smashed NOTIFY frameChanged)
    Q_PROPERTY(qreal asteroidFall READ asteroidFall CONSTANT)
    Q_PROPERTY(qreal asteroidImpact READ asteroidImpact CONSTANT)
    // The Real Excursion's gravity wells on screen, as {fromX, toX}, and how
    // far the car is into one (0 outside, 1 well inside).
    Q_PROPERTY(QVariantList gravityWells READ gravityWells NOTIFY frameChanged)
    Q_PROPERTY(qreal gravityWell READ gravityWell NOTIFY frameChanged)
    Q_PROPERTY(qreal gravityWellScale READ gravityWellScale CONSTANT)

    Q_PROPERTY(int distance READ distance NOTIFY frameChanged)
    Q_PROPERTY(int coins READ coins NOTIFY frameChanged)
    Q_PROPERTY(int score READ score NOTIFY frameChanged)
    Q_PROPERTY(qreal fuel READ fuel NOTIFY frameChanged)
    Q_PROPERTY(qreal speedKmh READ speedKmh NOTIFY frameChanged)
    Q_PROPERTY(qreal survivalTime READ survivalTime NOTIFY frameChanged)
    Q_PROPERTY(bool accelerating READ accelerating NOTIFY frameChanged)
    Q_PROPERTY(bool reversing READ reversing NOTIFY frameChanged)
    Q_PROPERTY(bool boosting READ boosting NOTIFY frameChanged)

    Q_PROPERTY(bool paused READ paused NOTIFY frameChanged)
    Q_PROPERTY(bool gameOver READ gameOver NOTIFY frameChanged)
    Q_PROPERTY(bool finished READ finished NOTIFY frameChanged)
    Q_PROPERTY(QString gameOverReason READ gameOverReason NOTIFY frameChanged)

    Q_PROPERTY(QString sectionName READ sectionName NOTIFY frameChanged)
    Q_PROPERTY(QString sectionRange READ sectionRange NOTIFY frameChanged)
    Q_PROPERTY(QString stageText READ stageText NOTIFY frameChanged)
    Q_PROPERTY(qreal zoneBannerTime READ zoneBannerTime NOTIFY frameChanged)
    Q_PROPERTY(QString courseSummary READ courseSummary NOTIFY courseChanged)
    Q_PROPERTY(int map READ map NOTIFY courseChanged)
    // The garage: the cars to choose from ({id, name, hint}) and the one
    // driven, kept between runs. Every car handles the same; they differ in
    // looks (see carLook).
    // ({id, name, hint, price, owned}): the jeep is free, the rest are
    // bought with coins.
    Q_PROPERTY(QVariantList cars READ cars NOTIFY garageChanged)
    Q_PROPERTY(int car READ car WRITE setCar NOTIFY carChanged)
    // Rescue mode: the run is in the ambulance (whatever the garage holds),
    // to the hospital at the course's end.
    Q_PROPERTY(bool rescue READ rescue WRITE setRescue NOTIFY carChanged)
    // The car being driven: the garage's, or in rescue mode the ambulance.
    Q_PROPERTY(int drivenCar READ drivenCar NOTIFY carChanged)
    // Rescue mode's clock: seconds left to get to the hospital.
    Q_PROPERTY(qreal rescueTimeLeft READ rescueTimeLeft NOTIFY frameChanged)
    // The coins saved up from every run (online races have none), to spend
    // in the garage, and the upgrades bought there, which go on every car:
    // beach tyres float on sand, headlights cut through snowstorms.
    Q_PROPERTY(int wallet READ wallet NOTIFY garageChanged)
    Q_PROPERTY(bool beachTyres READ beachTyres NOTIFY garageChanged)
    Q_PROPERTY(bool headlights READ headlights NOTIFY garageChanged)
    Q_PROPERTY(int beachTyresPrice READ beachTyresPrice CONSTANT)
    Q_PROPERTY(int headlightsPrice READ headlightsPrice CONSTANT)

public:
    static constexpr int DesignWidth = 1920;
    static constexpr int DesignHeight = 1080;

    explicit GameController(QObject *parent = nullptr);

    [[nodiscard]] QVariantList cars() const;
    [[nodiscard]] int car() const { return m_car; }
    void setCar(int car);
    [[nodiscard]] bool rescue() const { return m_rescue; }
    void setRescue(bool rescue);
    [[nodiscard]] int drivenCar() const;
    [[nodiscard]] qreal rescueTimeLeft() const;
    [[nodiscard]] int wallet() const { return m_wallet; }
    [[nodiscard]] bool beachTyres() const { return m_beachTyres; }
    [[nodiscard]] bool headlights() const { return m_headlights; }
    [[nodiscard]] int beachTyresPrice() const;
    [[nodiscard]] int headlightsPrice() const;
    // Drives a car the player owns, or buys it with coins and drives it.
    // False if it costs more coins than the wallet holds.
    Q_INVOKABLE bool buyCar(int car);
    // Buys an upgrade: "beachTyres" or "headlights". False if it costs more
    // coins than the wallet holds.
    Q_INVOKABLE bool buyUpgrade(const QString &upgrade);
    // The background music built into the game (assets/audio/music/, see
    // CMakeLists.txt), as qrc URLs in name order.
    Q_INVOKABLE QStringList musicTracks() const;
    // How to draw a car on a map: its body and wheel sprites, where the body
    // goes relative to the chassis centre (offsetX/Y, before rotation) and at
    // what scale, the wheels' radius, where they sit (at +-wheelX, wheelY
    // from the chassis centre, on screen), and whether they are drawn in
    // front of the body (wheelsInFront) or behind it, and its siren lamps
    // (siren: {x, y, width, height, kind} in body sprite pixels; none for
    // most cars). The jeep has a look for each map; other cars look the same
    // everywhere.
    Q_INVOKABLE QVariantMap carLook(int car, int map) const;

    // Which course the next GameController builds. Call before QML loads.
    // map is 0 (Grazing the Grass) to 4 (The Real Excursion). A non-empty
    // jsonPath replaces map 0 with that course. startAtMetres > 0 spawns the
    // car that far along the first course.
    static void setCourse(const QString &jsonPath, quint32 seed, double startAtMetres = 0.0, int map = 0);

    // Switches to another map and resets the race; does nothing if it is
    // already the current map.
    Q_INVOKABLE void selectMap(int map);
    // One-line description of a map for the menu, e.g. its jumps and difficulty.
    Q_INVOKABLE QString mapSummary(int map) const;
    // Where the ground's surface is on screen at a screen x (design pixels),
    // or a point below the screen over a ravine. Used for rain splashes.
    Q_INVOKABLE qreal groundScreenY(qreal screenX) const;

    Q_INVOKABLE void tick(qreal frameTime);
    // Online races (see Net::Multiplayer): builds the server's course with
    // the finish lengthMetres from the start (or, for 0, at the course's own
    // finish line, to race the whole course); puts the car back at a point
    // on the course after a crash; and returns to the normal course.
    void startRace(int map, quint32 seed, double lengthMetres);
    void respawnAt(double worldX);
    void endRace();
    [[nodiscard]] QPointF worldToScreen(const QPointF &world) const;
    Q_INVOKABLE void restart();
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void pressKey(int key);
    Q_INVOKABLE void releaseKey(int key);
    Q_INVOKABLE void clearKeys();
    Q_INVOKABLE void setGasPedal(bool down);
    Q_INVOKABLE void setBrakePedal(bool down);
    Q_INVOKABLE void setBoostPedal(bool down);

    [[nodiscard]] const Core::GameCore &core() const { return m_core; }

    [[nodiscard]] qreal cameraX() const { return m_core.cameraX(); }
    [[nodiscard]] QPointF chassisPos() const;
    [[nodiscard]] qreal chassisRotation() const;
    [[nodiscard]] QPointF rearWheelPos() const;
    [[nodiscard]] qreal rearWheelRotation() const;
    [[nodiscard]] QPointF frontWheelPos() const;
    [[nodiscard]] qreal frontWheelRotation() const;
    // How deep each tyre is sunk into a mud patch, in pixels (0 out of mud).
    [[nodiscard]] qreal rearWheelMud() const { return wheelMud(0); }
    [[nodiscard]] qreal frontWheelMud() const { return wheelMud(1); }
    // Either tyre sunk into sand or mud (then the ground is drawn over it).
    [[nodiscard]] bool tyresSunk() const
    {
        return m_core.vehicle().sink()[0] > 1.0 || m_core.vehicle().sink()[1] > 1.0;
    }
    [[nodiscard]] QPointF carSpriteOffset() const;
    [[nodiscard]] qreal carSpriteScale() const;
    [[nodiscard]] qreal wheelSpriteRadius() const;
    [[nodiscard]] QPointF finishPos() const;
    [[nodiscard]] QVariantList pickups() const;
    // Planks of the bridges on screen: x and y of the plank's left end on its
    // top face, its length, and its angle in degrees (screen space, clockwise).
    [[nodiscard]] QVariantList bridgePlanks() const;
    // The cliff-edge anchor points of the bridges on screen, as x and y.
    [[nodiscard]] QVariantList bridgePosts() const;
    // Caught in quicksand: for how many seconds, and the point on the ground
    // under the car when it was caught.
    [[nodiscard]] bool stuck() const { return m_core.isStuck(); }
    [[nodiscard]] qreal stuckTime() const { return m_core.stuckTime(); }
    [[nodiscard]] QPointF stuckPoint() const { return worldToScreen(m_core.stuckAt()); }
    // A frozen lake's ice broken by a hard landing (Arctic Elegance): how long
    // ago, and where it was hit, on screen; that lake, and the hole in its
    // ice, on screen (x of the left edge, y of the ice, and width); and
    // whether the car fell through it.
    [[nodiscard]] bool iceBroken() const { return m_core.vehicle().iceBroken(); }
    [[nodiscard]] qreal iceBreakTime() const { return m_core.vehicle().holeTime(); }
    [[nodiscard]] QPointF iceBreakPoint() const;
    [[nodiscard]] bool throughIce() const { return m_core.isThroughIce(); }
    [[nodiscard]] QVariantMap brokenLake() const;
    [[nodiscard]] QVariantMap iceHole() const;
    // Lightning: 0 none, 1 a bolt is coming (the spot is marked), 2 it
    // strikes; seconds into that phase; where it lands on the ground, on
    // screen; how many bolts so far (changes the bolt's shape); and whether
    // it hit the car.
    [[nodiscard]] int lightningPhase() const { return static_cast<int>(m_core.lightning()); }
    [[nodiscard]] qreal lightningTime() const { return m_core.lightningTime(); }
    [[nodiscard]] QPointF lightningPoint() const;
    [[nodiscard]] int lightningCount() const { return m_core.lightningCount(); }
    [[nodiscard]] qreal lightningWarning() const { return Core::GameCore::LightningWarning; }
    [[nodiscard]] bool struck() const { return m_core.isStruck(); }
    // Asteroids (The Real Excursion), on screen: each with where it is and
    // where it will land (or landed), its radius, spin, which rock it is,
    // how far down it is (0 to 1), whether it has landed and for how long,
    // the direction it is falling in, and whether it hit the car.
    [[nodiscard]] QVariantList asteroids() const;
    [[nodiscard]] bool smashed() const { return m_core.isSmashed(); }
    [[nodiscard]] qreal asteroidFall() const { return Core::GameCore::AsteroidFall; }
    [[nodiscard]] qreal asteroidImpact() const { return Core::GameCore::AsteroidImpact; }
    [[nodiscard]] QVariantList gravityWells() const;
    [[nodiscard]] qreal gravityWell() const;
    [[nodiscard]] qreal gravityWellScale() const { return Physics::GravityWellScale; }

    [[nodiscard]] int distance() const;
    [[nodiscard]] int coins() const { return m_core.coins(); }
    [[nodiscard]] int score() const { return m_core.score(); }
    [[nodiscard]] qreal fuel() const { return m_core.vehicle().fuel(); }
    [[nodiscard]] qreal speedKmh() const;
    [[nodiscard]] qreal survivalTime() const { return m_core.survivalTime(); }
    [[nodiscard]] bool accelerating() const { return m_core.accelerating(); }
    [[nodiscard]] bool reversing() const { return m_core.reversing(); }
    [[nodiscard]] bool boosting() const { return m_core.boosting(); }

    [[nodiscard]] bool paused() const { return m_core.isPaused(); }
    [[nodiscard]] bool gameOver() const { return m_core.isGameOver(); }
    [[nodiscard]] bool finished() const { return m_core.isFinished(); }
    // In rescue mode, reaching the hospital is PATIENT DELIVERED!
    [[nodiscard]] QString gameOverReason() const;

    [[nodiscard]] QString sectionName() const;
    [[nodiscard]] QString sectionRange() const;
    [[nodiscard]] QString stageText() const;
    [[nodiscard]] qreal zoneBannerTime() const { return m_core.zoneBannerTime(); }
    [[nodiscard]] QString courseSummary() const;
    [[nodiscard]] int map() const { return m_map; }

signals:
    void frameChanged();
    void courseChanged();
    void carChanged();
    void garageChanged();

private:
    void saveGarage();
    void buildCourse();

    [[nodiscard]] qreal wheelMud(int wheel) const;
    [[nodiscard]] const Terrain::CourseSection *currentSection() const;

    Core::GameCore m_core;
    int m_map = 0;
    int m_car = 0;
    bool m_rescue = false;
    int m_wallet = 0;
    QList<int> m_owned;      // the cars bought (the jeep is always owned)
    bool m_beachTyres = false;
    bool m_headlights = false;
    int m_runCoinsBanked = 0;  // the run's coins already put in the wallet
    bool m_inRace = false;     // an online race: no coins
};
