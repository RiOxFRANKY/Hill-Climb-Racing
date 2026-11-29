#include "game_controller.h"
#include "../terrain/procedural.h"

#include <QSettings>
#include <QVariantMap>

#include <algorithm>
#include <cmath>

using namespace Physics;

namespace {
QString s_courseJson;
quint32 s_courseSeed = 1;
double s_startAtMetres = 0.0;
int s_startMap = 0;
} // namespace

void GameController::setCourse(const QString &jsonPath, quint32 seed, double startAtMetres, int map)
{
    s_courseJson = jsonPath;
    s_courseSeed = seed;
    s_startAtMetres = startAtMetres;
    s_startMap = std::clamp(map, 0, Terrain::Procedural::Settings::MapCount - 1);
}

namespace {
// The garage's cars. Sprite geometry is in each body sprite's own pixels:
// the wheel centres' x and their y, and the scale it is drawn at. The jeep's
// numbers are the physics' own (see physics.h); the others were cut out by
// tools/cut_car.py, which prints them.
struct CarModel {
    const char *name;
    const char *hint;
    const char *body;   // empty: the map's own car_body.png
    const char *wheel;  // empty: the map's own wheel.png
    double rearX, frontX, wheelY, scale, wheelRadius;
    bool wheelsInFront; // drawn over the body, filling their arches
    CarShape shape;     // wheelbase and body, for the physics
};
const CarModel Cars[] = {
    {"JEEP", "THE TRUSTY JEEP: SHORT, NIMBLE, AND DRESSED FOR EVERY MAP", "", "",
     RearWheelSourceX, FrontWheelSourceX, WheelSourceY, CarSpriteScale, WheelSpriteTargetRadius, false, jeepShape()},
    // Cut by tools/cut_car.py; its head is the roof, over the driver. Its
    // wheels fill their arches, so the sill sits low: the underside, nose and
    // tail circles sit a little higher than drawn, so it clears crests and
    // the foot of steep drops about as well as the jeep.
    {"SUPERCAR", "THE FASTEST CAR: A THIRD MORE TOP SPEED. LONG AND STEADY, BUT KEEP IT OFF ITS LOW ROOF",
     "qrc:/assets/cars/supercar_body.png", "qrc:/assets/cars/supercar_wheel.png",
     149.5, 647.8, 195.2, 0.5, WheelRadius, true,
     {124.6,
      {{178.0, 6.0, 8.0, false},      // nose
       {-182.0, -12.0, 9.0, false},   // rear bumper
       {0.0, -34.0, 10.0, false},     // underside
       {148.6, 1.3, 10.0, false},     // bonnet
       {70.0, 27.4, 9.0, false},      // windscreen
       {-140.6, 13.0, 10.0, false},   // rear deck
       {-182.0, 33.4, 8.0, false},    // spoiler
       {8.0, 37.4, 14.0, true}},      // roof, over the driver's head
      WheelRadius, 1.3}},             // 30% faster than the jeep
    // A monster truck on tyres half again the jeep's, raised up to its
    // fenders (cut with --tyre 60 --keep-wheels --raise 58 --clear-gaps).
    // High off the ground, so it clears almost anything.
    {"MONSTER TRUCK", "HUGE TYRES AND HIGH CLEARANCE: IT CLIMBS OVER ALMOST ANYTHING, BUT SITS TALL",
     "qrc:/assets/cars/monster_body.png", "qrc:/assets/cars/monster_wheel.png",
     119.8, 594.8, 303.8, 0.5, 60.0, true,
     {118.8,
      {{177.9, 0.9, 10.0, false},     // front bumper
       {-167.9, 0.9, 10.0, false},    // rear bumper
       {0.0, -35.0, 10.0, false},     // underside
       {154.8, 39.2, 10.0, false},    // bonnet
       {-142.8, 54.5, 10.0, false},   // bed
       {-60.0, 92.0, 9.0, false},     // roll bar
       {0.0, 95.0, 14.0, true}},      // cab roof, over the driver's head
      60.0, 1.0}},
    // The next three were drawn with tyres far too big for them, so they
    // were cut to a length on screen with tyres of their own size, placed
    // at the suspension mounts (--length, --tyre, --wheel-x; see README).
    // A tube-frame buggy: light, so a little quicker; its head is the roll
    // cage over the driver (the flag's pole does not collide).
    {"BUGGY", "A LIGHT TUBE-FRAME BUGGY: A LITTLE QUICKER THAN THE JEEP. MIND ITS ROLL CAGE",
     "qrc:/assets/cars/buggy_body.png", "qrc:/assets/cars/buggy_wheel.png",
     114.8, 649.7, 434.6, 0.5, 40.0, true,
     {133.7,
      {{175.0, 12.0, 9.0, false},     // nose
       {-180.0, 32.0, 9.0, false},    // rear hoop
       {-150.0, 2.0, 10.0, false},    // engine
       {0.0, -20.0, 10.0, false},     // underside
       {130.0, 26.0, 8.0, false},     // front deck
       {62.0, 62.0, 8.0, false},      // windscreen bar
       {-120.0, 66.0, 8.0, false},    // rear cage bar
       {-50.0, 96.0, 8.0, false},     // cage top, behind
       {-5.0, 96.0, 12.0, true}},     // cage top, over the driver's head
      40.0, 1.1}},
    // A tiny city car on chunky tyres: short, and a little slower.
    {"NANO", "A TINY CITY CAR ON CHUNKY TYRES: SHORT AND EASY TO HANDLE, BUT A LITTLE SLOWER",
     "qrc:/assets/cars/nano_body.png", "qrc:/assets/cars/nano_wheel.png",
     89.0, 557.0, 307.8, 0.5, 40.0, true,
     {117.0,
      {{152.0, -4.0, 10.0, false},    // front bumper
       {-146.0, 0.0, 10.0, false},    // rear bumper
       {0.0, -32.0, 10.0, false},     // underside
       {138.0, 34.0, 10.0, false},    // bonnet
       {82.0, 80.0, 9.0, false},      // windscreen
       {-148.0, 50.0, 10.0, false},   // tail
       {-112.0, 90.0, 10.0, false},   // roof, behind
       {-30.0, 96.0, 14.0, true}},    // roof, over the driver's head
      40.0, 0.9}},
    // A lifted pickup, its tyres centred in its arches.
    {"PICKUP", "A LIFTED PICKUP TRUCK: LONG, STEADY AND HIGH OFF THE GROUND",
     "qrc:/assets/cars/truck_body.png", "qrc:/assets/cars/truck_wheel.png",
     180.6, 638.2, 279.6, 0.5, 42.0, true,
     {114.4,
      {{168.0, 10.0, 9.0, false},     // front bumper, raised for climbing
       {-182.0, 6.0, 9.0, false},     // rear bumper, raised
       {0.0, -24.0, 10.0, false},     // underside
       {135.0, 25.0, 10.0, false},    // bonnet
       {55.0, 75.0, 9.0, false},      // windscreen
       {-180.0, 30.0, 9.0, false},    // bed, back
       {-100.0, 33.0, 9.0, false},    // bed, front
       {-5.0, 95.0, 14.0, true}},     // cab roof, over the driver's head
      42.0, 1.0}},
};
constexpr int CarCount = static_cast<int>(sizeof(Cars) / sizeof(Cars[0]));
const QString CarKey = QStringLiteral("garage/car");
} // namespace

GameController::GameController(QObject *parent)
    : QObject(parent)
    , m_map(s_startMap)
    , m_car(std::clamp(QSettings().value(CarKey, 0).toInt(), 0, CarCount - 1))
{
    m_core.vehicle().setShape(Cars[m_car].shape);
    buildCourse();
    if (s_startAtMetres > 0.0)
        m_core.terrain().setSpawnX(s_startAtMetres * m_core.terrain().pixelsPerMetre());
    m_core.resetGame();
}

void GameController::buildCourse()
{
    if (m_map == 0 && !s_courseJson.isEmpty())
        m_core.loadCourse(s_courseJson);
    else
        m_core.generateCourse(s_courseSeed, m_map);
}

void GameController::startRace(int map, quint32 seed, double lengthMetres)
{
    m_map = std::clamp(map, 0, Terrain::Procedural::Settings::MapCount - 1);
    m_core.generateCourse(seed, m_map);
    Terrain::TerrainManager &terrain = m_core.terrain();
    if (lengthMetres > 0.0)
        terrain.setFinishX(terrain.spawnX() + lengthMetres * terrain.pixelsPerMetre());
    m_core.resetGame();
    emit courseChanged();
    emit frameChanged();
}

void GameController::respawnAt(double worldX)
{
    m_core.terrain().setSpawnX(worldX);
    m_core.resetGame();
    emit frameChanged();
}

void GameController::endRace()
{
    buildCourse();
    m_core.resetGame();
    emit courseChanged();
    emit frameChanged();
}

void GameController::selectMap(int map)
{
    map = std::clamp(map, 0, Terrain::Procedural::Settings::MapCount - 1);
    if (map == m_map)
        return;
    m_map = map;
    buildCourse();
    m_core.resetGame();
    emit courseChanged();
    emit frameChanged();
}

QString GameController::mapSummary(int map) const
{
    // Read from the map's settings, so the menu needn't build every course.
    const Terrain::Procedural::Settings settings = Terrain::Procedural::Settings::forMap(map, s_courseSeed);
    double length = 0.0;
    int ravines = 0;
    for (const Terrain::Procedural::ZoneProfile &zone : settings.zones) {
        length += zone.length;
        ravines += zone.ravines;
    }
    return QStringLiteral("%1 KM   •   %2 RAVINES   •   DIFFICULTY %3 / %4")
        .arg(length / 1000.0)
        .arg(ravines)
        .arg(std::clamp(map, 0, Terrain::Procedural::Settings::MapCount - 1) + 1)
        .arg(Terrain::Procedural::Settings::MapCount);
}

QVariantMap GameController::brokenLake() const
{
    const Vehicle::VehicleEntity &car = m_core.vehicle();
    const Terrain::TerrainGap *lake = car.iceBroken() ? m_core.terrain().iceAt(car.breakX()) : nullptr;
    if (!lake)
        return {};
    const QPointF p = worldToScreen(QPointF(lake->start, m_core.terrain().surfaceHeight(lake->start)));
    return {{QStringLiteral("x"), p.x()}, {QStringLiteral("y"), p.y()}, {QStringLiteral("width"), lake->end - lake->start}};
}

QVariantMap GameController::iceHole() const
{
    const Vehicle::VehicleEntity &car = m_core.vehicle();
    if (!car.iceBroken())
        return {};
    const QPointF p = worldToScreen(QPointF(car.holeFrom(), m_core.terrain().surfaceHeight(car.holeFrom())));
    return {{QStringLiteral("x"), p.x()}, {QStringLiteral("y"), p.y()}, {QStringLiteral("width"), car.holeTo() - car.holeFrom()}};
}

QPointF GameController::iceBreakPoint() const
{
    const double x = m_core.vehicle().breakX();
    return worldToScreen(QPointF(x, m_core.terrain().surfaceHeight(x)));
}

QPointF GameController::lightningPoint() const
{
    const double x = m_core.lightningX();
    return worldToScreen(QPointF(x, m_core.terrain().surfaceHeight(x)));
}

qreal GameController::groundScreenY(qreal screenX) const
{
    const Terrain::TerrainManager &terrain = m_core.terrain();
    const double worldX = screenX + m_core.cameraX();
    if (terrain.gapAt(worldX))
        return DesignHeight + 100.0;
    return worldToScreen(QPointF(worldX, terrain.surfaceHeight(worldX))).y();
}

void GameController::tick(qreal frameTime)
{
    m_core.tick(clampValue(frameTime, 0.0, 0.034));
    emit frameChanged();
}

void GameController::restart()
{
    m_core.resetGame();
    emit frameChanged();
}

void GameController::togglePause()
{
    m_core.togglePause();
    emit frameChanged();
}

void GameController::pressKey(int key)
{
    if (m_core.isPaused() || m_core.isGameOver())
        return;
    m_core.handleKeyPress(key);
    emit frameChanged();
}

void GameController::releaseKey(int key)
{
    m_core.handleKeyRelease(key);
    emit frameChanged();
}

void GameController::clearKeys()
{
    m_core.clearKeys();
    emit frameChanged();
}

void GameController::setGasPedal(bool down)
{
    m_core.setPedal(Core::GameCore::Pedal::Gas, down);
    emit frameChanged();
}

void GameController::setBrakePedal(bool down)
{
    m_core.setPedal(Core::GameCore::Pedal::Brake, down);
    emit frameChanged();
}

void GameController::setBoostPedal(bool down)
{
    m_core.setPedal(Core::GameCore::Pedal::Boost, down);
    emit frameChanged();
}

QPointF GameController::worldToScreen(const QPointF &world) const
{
    return {world.x() - m_core.cameraX(), DesignHeight - (world.y() - m_core.cameraY())};
}

QVariantList GameController::bridgePlanks() const
{
    QVariantList planks;
    const double left = m_core.cameraX() - 200.0;
    const double right = m_core.cameraX() + DesignWidth + 200.0;
    for (const Terrain::BridgeSet::Bridge &bridge : m_core.bridges().bridges()) {
        if (bridge.endX < left || bridge.startX > right)
            continue;
        for (int i = 0; i + 1 < bridge.joints.size(); ++i) {
            const QPointF a = worldToScreen(bridge.joints[i]);
            const QPointF b = worldToScreen(bridge.joints[i + 1]);
            const QPointF d = b - a;
            planks.append(QVariantMap{
                {QStringLiteral("x"), a.x()},
                {QStringLiteral("y"), a.y()},
                {QStringLiteral("length"), std::hypot(d.x(), d.y())},
                {QStringLiteral("angle"), std::atan2(d.y(), d.x()) * 180.0 / Pi},
            });
        }
    }
    return planks;
}

QVariantList GameController::bridgePosts() const
{
    QVariantList posts;
    const double left = m_core.cameraX() - 200.0;
    const double right = m_core.cameraX() + DesignWidth + 200.0;
    for (const Terrain::BridgeSet::Bridge &bridge : m_core.bridges().bridges()) {
        if (bridge.endX < left || bridge.startX > right)
            continue;
        for (const QPointF &anchor : {bridge.joints.constFirst(), bridge.joints.constLast()}) {
            const QPointF p = worldToScreen(anchor);
            posts.append(QVariantMap{{QStringLiteral("x"), p.x()}, {QStringLiteral("y"), p.y()}});
        }
    }
    return posts;
}

QPointF GameController::chassisPos() const
{
    return worldToScreen(m_core.vehicle().chassis().position);
}

qreal GameController::chassisRotation() const
{
    return -m_core.vehicle().chassis().angle * 180.0 / Pi;
}

QPointF GameController::rearWheelPos() const
{
    return worldToScreen(m_core.vehicle().wheels()[0].position);
}

qreal GameController::rearWheelRotation() const
{
    return -m_core.vehicle().wheels()[0].angle * 180.0 / Pi;
}

QPointF GameController::frontWheelPos() const
{
    return worldToScreen(m_core.vehicle().wheels()[1].position);
}

qreal GameController::frontWheelRotation() const
{
    return -m_core.vehicle().wheels()[1].angle * 180.0 / Pi;
}

qreal GameController::wheelMud(int wheel) const
{
    const Physics::RigidBody &body = m_core.vehicle().wheels()[wheel];
    return m_core.terrain().mudAt(body.position.x()) > 0.0 ? m_core.vehicle().sink()[wheel] : 0.0;
}

QVariantList GameController::cars() const
{
    QVariantList list;
    for (int i = 0; i < CarCount; ++i) {
        list.append(QVariantMap{
            {QStringLiteral("id"), i},
            {QStringLiteral("name"), QString::fromLatin1(Cars[i].name)},
            {QStringLiteral("hint"), QString::fromLatin1(Cars[i].hint)},
        });
    }
    return list;
}

void GameController::setCar(int car)
{
    car = std::clamp(car, 0, CarCount - 1);
    if (car == m_car)
        return;
    m_car = car;
    QSettings().setValue(CarKey, m_car);
    // The new car's shape, from the start line (cars are chosen in the menu).
    m_core.vehicle().setShape(Cars[m_car].shape);
    m_core.resetGame();
    emit carChanged();
    emit frameChanged();
}

QVariantMap GameController::carLook(int car, int map) const
{
    static const char *const themes[] = {"", "beach/", "swamp/", "snow/", "moon/"};
    const CarModel &model = Cars[std::clamp(car, 0, CarCount - 1)];
    const QString theme = QString::fromLatin1(themes[std::clamp(map, 0, 4)]);
    const double centre = (model.rearX + model.frontX) * 0.5;
    return {
        {QStringLiteral("body"), *model.body ? QString::fromLatin1(model.body) : QStringLiteral("qrc:/assets/") + theme + QStringLiteral("car_body.png")},
        {QStringLiteral("wheel"), *model.wheel ? QString::fromLatin1(model.wheel) : QStringLiteral("qrc:/assets/") + theme + QStringLiteral("wheel.png")},
        {QStringLiteral("scale"), model.scale},
        // Top-left of the body sprite relative to the chassis centre of mass,
        // so its wheel centres land on the physics' wheel mounts.
        {QStringLiteral("offsetX"), -centre * model.scale},
        {QStringLiteral("offsetY"), CenterOfMassY - WheelLocalY - model.wheelY * model.scale},
        {QStringLiteral("wheelRadius"), model.wheelRadius},
        {QStringLiteral("wheelsInFront"), model.wheelsInFront},
        {QStringLiteral("wheelX"), model.shape.wheelOffset},
        {QStringLiteral("wheelY"), CenterOfMassY - WheelLocalY},
    };
}

QPointF GameController::carSpriteOffset() const
{
    // Top-left of the body sprite relative to the chassis centre of mass, before rotation.
    return {-CarSourceCenterX * CarSpriteScale, CenterOfMassY - WheelLocalY - WheelSourceY * CarSpriteScale};
}

qreal GameController::carSpriteScale() const
{
    return CarSpriteScale;
}

qreal GameController::wheelSpriteRadius() const
{
    return WheelSpriteTargetRadius;
}

QPointF GameController::finishPos() const
{
    const double finishX = m_core.terrain().finishX();
    return worldToScreen(QPointF(finishX, m_core.terrain().surfaceHeight(finishX)));
}

QVariantList GameController::gravityWells() const
{
    QVariantList list;
    const double left = m_core.cameraX() - 200.0;
    const double right = m_core.cameraX() + DesignWidth + 200.0;
    for (const Terrain::TerrainGap &well : m_core.terrain().gravityWells()) {
        if (well.end < left)
            continue;
        if (well.start > right)
            break;
        list.append(QVariantMap{
            {QStringLiteral("fromX"), worldToScreen(QPointF(well.start, 0.0)).x()},
            {QStringLiteral("toX"), worldToScreen(QPointF(well.end, 0.0)).x()},
        });
    }
    return list;
}

qreal GameController::gravityWell() const
{
    return m_core.terrain().gravityWellAt(m_core.vehicle().chassis().position.x());
}

QVariantList GameController::asteroids() const
{
    QVariantList list;
    for (const Core::GameCore::Asteroid &asteroid : m_core.asteroids()) {
        const QPointF at = worldToScreen(Core::GameCore::asteroidPosition(asteroid));
        const QPointF to = worldToScreen(asteroid.to);
        const QPointF from = worldToScreen(asteroid.from);
        const double travel = Physics::length(to - from);
        const QPointF direction = travel > 0.0 ? (to - from) / travel : QPointF(0.0, 1.0);
        const double fall = Core::GameCore::AsteroidFall;
        list.append(QVariantMap{
            {QStringLiteral("x"), at.x()},
            {QStringLiteral("y"), at.y()},
            {QStringLiteral("toX"), to.x()},
            {QStringLiteral("toY"), to.y()},
            {QStringLiteral("radius"), asteroid.radius},
            {QStringLiteral("angle"), asteroid.spin * 360.0 * asteroid.time + asteroid.sprite * 47.0},
            {QStringLiteral("sprite"), asteroid.sprite},
            {QStringLiteral("progress"), std::min(asteroid.time / fall, 1.0)},
            {QStringLiteral("landed"), asteroid.time >= fall},
            {QStringLiteral("impact"), std::max(0.0, asteroid.time - fall)},
            {QStringLiteral("dirX"), direction.x()},
            {QStringLiteral("dirY"), direction.y()},
            {QStringLiteral("hitCar"), asteroid.hitCar},
        });
    }
    return list;
}

QVariantList GameController::pickups() const
{
    QVariantList visible;
    for (const Terrain::Pickup &pickup : m_core.terrain().pickups()) {
        if (pickup.collected)
            continue;
        const QPointF centre = worldToScreen(pickup.position);
        if (centre.x() < -100.0 || centre.x() > DesignWidth + 100.0)
            continue;
        visible.append(QVariantMap{
            {QStringLiteral("x"), centre.x()},
            {QStringLiteral("y"), centre.y()},
            {QStringLiteral("fuel"), pickup.type == Terrain::Pickup::Type::Fuel},
            {QStringLiteral("value"), pickup.value},
            {QStringLiteral("phase"), pickup.position.x()},
        });
    }
    return visible;
}

int GameController::distance() const
{
    return static_cast<int>(std::max(0.0, m_core.vehicle().chassis().position.x()) / m_core.terrain().pixelsPerMetre());
}

qreal GameController::speedKmh() const
{
    return std::abs(m_core.vehicle().chassis().velocity.x()) / m_core.terrain().pixelsPerMetre() * 3.6;
}

const Terrain::CourseSection *GameController::currentSection() const
{
    const auto &sections = m_core.terrain().sections();
    if (sections.isEmpty())
        return nullptr;
    return &sections.at(m_core.terrain().sectionAt(m_core.vehicle().chassis().position.x()));
}

QString GameController::sectionName() const
{
    const Terrain::CourseSection *section = currentSection();
    return section ? section->name : QString();
}

QString GameController::sectionRange() const
{
    const Terrain::CourseSection *section = currentSection();
    if (!section)
        return {};
    return QStringLiteral("%1–%2 KM")
        .arg(section->start / m_core.terrain().pixelsPerMetre() / 1000.0)
        .arg(section->end / m_core.terrain().pixelsPerMetre() / 1000.0);
}

QString GameController::stageText() const
{
    const Terrain::CourseSection *section = currentSection();
    if (!section)
        return {};
    return QStringLiteral("%1  ·  %2   (%3 / %4 m)")
        .arg(sectionRange(), section->name)
        .arg(distance())
        .arg(static_cast<int>(m_core.terrain().finishX() / m_core.terrain().pixelsPerMetre()));
}

QString GameController::courseSummary() const
{
    const Terrain::TerrainManager &terrain = m_core.terrain();
    return QStringLiteral("%1 KM   •   %2 STAGES   •   %3 RAVINES")
        .arg(terrain.finishX() / terrain.pixelsPerMetre() / 1000.0)
        .arg(terrain.sections().size())
        .arg(terrain.gaps().size());
}
