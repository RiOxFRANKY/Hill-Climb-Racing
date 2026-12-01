#pragma once

#include "../physics/physics.h"

#include <QPointF>
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace Terrain {

constexpr double GapFloor = -20000.0;
constexpr int TerrainPixel = 4;

struct Pickup {
    enum class Type { Coin, Fuel };
    Type type = Type::Coin;
    QPointF position;
    bool collected = false;
    int value = 0;  // coins only: 5, 25, 100 or 500
};

struct TerrainChain {
    double startX = 0.0;
    double step = 0.0;
    QVector<double> heights;

    [[nodiscard]] double endX() const { return startX + step * (heights.size() - 1); }
};

struct TerrainGap {
    double start = 0.0;
    double end = 0.0;
    bool bridge = false;  // spanned by a plank bridge (see bridge.h)
};

struct CourseSection {
    double start = 0.0;
    double end = 0.0;
    QString name;
};

quint32 hashValue(qint64 value);

class TerrainManager {
public:
    TerrainManager() = default;

    void loadCourse(const QString &resourcePath = QStringLiteral(":/assets/terrain_10km.json"));
    // Build a 10 km course from the procedural generator for one of the five
    // maps (0 = Grazing the Grass ... 4 = The Real Excursion, each harder than
    // the last). The same seed and map always give the same course.
    void generateCourse(quint32 seed, int map = 0);
    // Start somewhere other than the course's own spawn point (world pixels).
    // A point inside a ravine moves to its landing side.
    void setSpawnX(double x);

    [[nodiscard]] const TerrainChain *chainAt(double x) const;
    [[nodiscard]] double chainHeight(const TerrainChain &chain, double x) const;
    [[nodiscard]] const TerrainGap *gapAt(double x) const;
    // The quicksand patch at x, or nullptr. Only Beachday has them. A patch
    // is part of the ground, at the same height and drawn the same, so it
    // cannot be seen; a slow car sinks into it (see VehicleEntity::stepPhysics).
    [[nodiscard]] const TerrainGap *quicksandAt(double x) const;
    [[nodiscard]] const QVector<TerrainGap> &quicksandPatches() const { return m_quicksand; }
    // The frozen lake at x, or nullptr. Only Arctic Elegance has them: flat
    // ice filling a valley below a steep drop. Driving across is fine, but a
    // hard landing breaks the ice (see VehicleEntity::stepPhysics).
    [[nodiscard]] const TerrainGap *iceAt(double x) const;
    [[nodiscard]] const QVector<TerrainGap> &iceLakes() const { return m_iceLakes; }
    // The bottom of the frozen lake at x: the valley's own shape, which the
    // water fills up to the ice. Outside a lake, the ground's height.
    [[nodiscard]] double lakeBedAt(double x) const;
    [[nodiscard]] int sectionAt(double x) const;
    [[nodiscard]] double surfaceHeight(double x) const;
    [[nodiscard]] double surfaceSlope(double x) const;
    [[nodiscard]] double terrainHeight(double x) const;

    // openFrom..openTo: where a frozen lake's ice has broken, so the ground
    // there is the lake's bed (see lakeBedAt). Empty by default.
    [[nodiscard]] bool findTerrainContact(const QPointF &center, double radius,
                                          QPointF *normal, double *depth,
                                          double openFrom = 0.0, double openTo = 0.0) const;

    // How this map's ground behaves (sand, mud, ice, low gravity...).
    [[nodiscard]] const Physics::SurfaceModel &surface() const { return m_surface; }
    // A thunderstorm over the course: lightning strikes the ground, and can
    // strike the car (see GameCore). Only on Swampy Vibe.
    [[nodiscard]] bool hasLightning() const { return m_lightning; }
    // Whether rocks fall from the sky (The Real Excursion).
    [[nodiscard]] bool hasAsteroids() const { return m_asteroids; }
    // How deep the mud is at x, from 0 (none) to 1 (the middle of a patch).
    // Always 0 except on the swamp map.
    [[nodiscard]] double mudAt(double x) const;
    // For drawing: like mudAt, but blending over a wider edge (from 2 m
    // outside a patch to 3 m inside it), so mud fades into the moss.
    [[nodiscard]] double mudBlendAt(double x) const;
    // The Real Excursion's gravity wells: stretches of the course where
    // gravity rises to Physics::GravityWellScale. How far into one x is, from
    // 0 (outside) to 1, easing in over the first and last 2 m. Always 0
    // except on the moon.
    [[nodiscard]] double gravityWellAt(double x) const;
    // The gravity at x, as a multiple of real gravity: the map's own, or
    // more inside a gravity well.
    [[nodiscard]] double gravityScaleAt(double x) const;
    [[nodiscard]] const QVector<TerrainGap> &gravityWells() const { return m_gravityWells; }

    void updatePickups(const QPointF &chassisPos, const QPointF &headPos, double cameraX, int &coins, double &fuel, int &score);
    void ensurePickupsAhead(double cameraX);
    // Without coins (online races), only fuel cans are laid out. Takes
    // effect at the next resetPickups.
    void setCoins(bool on) { m_coinsOn = on; }
    void resetPickups(double spawnX);

    [[nodiscard]] double pixelsPerMetre() const { return m_pixelsPerMetre; }
    [[nodiscard]] double spawnX() const { return m_spawnX; }
    [[nodiscard]] double finishX() const { return m_finishX; }
    // Moves the finish line, for an online race shorter than the course.
    void setFinishX(double x) { m_finishX = x; }
    [[nodiscard]] const QVector<TerrainChain> &chains() const { return m_chains; }
    [[nodiscard]] const QVector<TerrainGap> &gaps() const { return m_gaps; }
    [[nodiscard]] const QVector<CourseSection> &sections() const { return m_sections; }
    [[nodiscard]] const QVector<Pickup> &pickups() const { return m_pickups; }

private:
    double m_pixelsPerMetre = 80.0;
    double m_spawnX = 800.0;
    double m_finishX = 800000.0;

    QVector<TerrainChain> m_chains;
    QVector<TerrainGap> m_gaps;
    QVector<CourseSection> m_sections;
    QVector<Pickup> m_pickups;

    // Where the fuel can after one at x goes, once budget "flat metres" of
    // fuel are used up; see FuelBudget in terrain.cpp.
    [[nodiscard]] double nextFuelX(double from, double budget) const;

    double m_nextPickupX = 0.0;  // where the next coin group may start
    double m_nextFuelX = 0.0;    // where the next fuel can goes
    qint64 m_coinGroup = 0;      // counts coin groups, to vary them
    bool m_coinsOn = true;
    double m_fuelBudgetScale = 1.0;  // below 1 on the hardest maps: cans come sooner
    Physics::SurfaceModel m_surface;
    bool m_lightning = false;
    bool m_asteroids = false;
    QVector<TerrainGap> m_mudPatches;  // start and end of each mud patch, sorted
    QVector<TerrainGap> m_quicksand;   // start and end of each quicksand patch, sorted
    QVector<TerrainGap> m_gravityWells;  // start and end of each gravity well, sorted
    QVector<TerrainGap> m_iceLakes;    // start and end of each frozen lake, sorted
    QVector<TerrainChain> m_lakeBeds;  // for each lake, the valley's shape under it

    void placeIceLakes();
};

} // namespace Terrain
