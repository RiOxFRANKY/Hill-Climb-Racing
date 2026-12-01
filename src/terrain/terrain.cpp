#include "terrain.h"
#include "procedural.h"
#include "../physics/physics.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVarLengthArray>

#include <algorithm>
#include <cmath>
#include <limits>

namespace Terrain {

constexpr double DesignWidth = 1920.0;
constexpr double Metre = Physics::PixelsPerMetre;

// Fuel can spacing. Fuel burns by time (see GameCore::updatePhysics), so a
// metre of climbing costs more than a metre of flat ground, a metre of
// downhill less, and bumpy ground (rollers, ledges) more because it slows the
// car. The next can goes where a driver on the gas would have used about the
// same fuel since the last one, measured in "flat metres": the aim is to
// reach every can with roughly 10-20% of the tank left. These numbers were
// tuned with a headless drive over several seeds.
constexpr double FuelBudget = 650.0;     // flat metres between cans
constexpr double ClimbCost = 2.0;        // extra cost per metre, per unit of uphill gradient
constexpr double DescentSaving = 1.2;    // saving per metre, per unit of downhill gradient
constexpr double BumpCost = 6.0;         // extra cost per metre, per unit of gradient change
constexpr double MudCost = 3.0;          // extra cost per metre in the middle of a mud patch
constexpr double MinCostPerMetre = 0.6;

// Coin groups are worth more further along the course. roll is in [0, 1).
int coinValueAt(double x, double roll)
{
    const double km = std::max(0.0, x / Metre) / 1000.0;
    const double chance500 = 0.15 * Physics::clampValue((km - 5.0) / 4.0, 0.0, 1.0);
    const double chance100 = 0.35 * Physics::clampValue((km - 2.5) / 4.0, 0.0, 1.0);
    const double chance25 = 0.45 * Physics::clampValue(km / 2.0, 0.0, 1.0);
    if (roll < chance500)
        return 500;
    if (roll < chance500 + chance100)
        return 100;
    if (roll < chance500 + chance100 + chance25)
        return 25;
    return 5;
}

quint32 hashValue(qint64 value)
{
    quint64 x = static_cast<quint64>(value) + 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return static_cast<quint32>(x ^ (x >> 31));
}

void TerrainManager::loadCourse(const QString &resourcePath)
{
    QFile file(resourcePath);
    if (!file.open(QIODevice::ReadOnly))
        qFatal("Missing course data %s", qPrintable(resourcePath));
    const QJsonObject course = QJsonDocument::fromJson(file.readAll()).object();
    m_fuelBudgetScale = 1.0;
    m_surface = Physics::SurfaceModel{};
    m_lightning = false;
    m_asteroids = false;
    m_mudPatches.clear();
    m_quicksand.clear();
    m_iceLakes.clear();
    m_lakeBeds.clear();

    m_pixelsPerMetre = course.value(QStringLiteral("pixels_per_metre")).toDouble(Physics::PixelsPerMetre);
    const double scale = m_pixelsPerMetre;
    m_spawnX = course.value(QStringLiteral("spawn_x_m")).toDouble() * scale;
    m_finishX = course.value(QStringLiteral("finish_x_m")).toDouble() * scale;

    m_chains.clear();
    const QJsonArray polylines = course.value(QStringLiteral("polylines_m")).toArray();
    for (const QJsonValue &polylineValue : polylines) {
        const QJsonArray polyline = polylineValue.toArray();
        if (polyline.size() < 2)
            continue;
        TerrainChain chain;
        chain.startX = polyline.at(0).toArray().at(0).toDouble() * scale;
        chain.step = (polyline.at(1).toArray().at(0).toDouble()
                      - polyline.at(0).toArray().at(0).toDouble()) * scale;
        chain.heights.reserve(polyline.size());
        for (const QJsonValue &pointValue : polyline) {
            const QJsonArray point = pointValue.toArray();
            const double x = point.at(0).toDouble() * scale;
            if (std::abs(x - (chain.startX + chain.step * chain.heights.size())) > 1e-6)
                qFatal("Course chain is not uniformly sampled");
            chain.heights.append(point.at(1).toDouble() * scale);
        }
        m_chains.append(chain);
    }

    m_gaps.clear();
    for (const QJsonValue &gapValue : course.value(QStringLiteral("gap_ranges_m")).toArray()) {
        const QJsonArray gap = gapValue.toArray();
        m_gaps.append({gap.at(0).toDouble() * scale, gap.at(1).toDouble() * scale});
    }

    m_sections.clear();
    const QJsonArray bounds = course.value(QStringLiteral("section_bounds_m")).toArray();
    const QJsonArray names = course.value(QStringLiteral("section_names")).toArray();
    for (int i = 0; i < bounds.size(); ++i) {
        const QJsonArray range = bounds.at(i).toArray();
        m_sections.append({range.at(0).toDouble() * scale, range.at(1).toDouble() * scale,
                           names.at(i).toString().toUpper()});
    }
}

void TerrainManager::generateCourse(quint32 seed, int map)
{
    Procedural::Settings settings = Procedural::Settings::forMap(map, seed);
    settings.step = 0.25;  // 20 px, the same spacing as the JSON course
    const Procedural::Course course = Procedural::generate(settings);

    // The hardest maps are steep almost everywhere, which costs more fuel
    // than the gradient estimate in nextFuelX accounts for, so their cans
    // come a little sooner: 1.0, 0.99, 0.96, 0.91 and 0.84 of the budget.
    const double hardness = std::clamp(map, 0, Procedural::Settings::MapCount - 1);
    m_fuelBudgetScale = 1.0 - 0.01 * hardness * hardness;

    // Each map's ground has its own feel. See Physics::SurfaceModel and
    // VehicleEntity::stepPhysics for how these are used.
    m_surface = Physics::SurfaceModel{};
    m_mudPatches.clear();
    m_lightning = map == 2;  // Swampy Vibe's thunderstorm
    m_asteroids = map == 4;  // The Real Excursion's falling rocks
    switch (map) {
    case 1:
        // Sand: below 7 m/s a tyre sinks in, up to 0.22 m (just over half its
        // radius) when stopped, and drags; at speed it rides on top.
        m_surface.sand = true;
        m_surface.sinkMax = 18.0;
        m_surface.sinkSpeed = 7.0 * Physics::PixelsPerMetre;
        m_surface.sinkRate = 30.0;
        m_surface.riseRate = 90.0;
        // Soft sand: a weaker push and drag that grows with speed, so the car
        // gathers speed slowly and plain gas levels off below 20 km/h. Boost
        // skims the surface and keeps going well past it.
        // On flat sand, gas levels off at about 16 km/h; boost keeps going to
        // about 56 km/h. The push and the drags are set for real gravity and
        // scaled with the car's weight, so it climbs as well as it would there.
        m_surface.sinkDrag = 2.2 * Physics::EarthGravity;
        m_surface.driveScale = 0.5 * Physics::EarthGravity;
        m_surface.groundDrag = 1.3 * Physics::EarthGravity;
        m_surface.boostGroundDrag = 0.4 * Physics::EarthGravity;
        // Getting anywhere here means boosting, which burns fuel faster, and
        // the car is slower than elsewhere, so cans come sooner.
        m_fuelBudgetScale *= 0.45;
        break;
    case 2: {
        // Mud: a quarter more grip everywhere, and deep patches (placed below)
        // that sink and drag the tyres and slow the car right down.
        m_surface.tyreGrip = 1.25;
        m_surface.mudDrag = 2.4;
        // In the mud the tyres sink in, 0.1 m when fast and up to 0.18 m
        // when slow (any deeper and the car's underside would rest on the
        // mud, unloading the tyres so they spin in place), which drags them
        // further, and the mud holds back the whole car; boosting there costs
        // three times the fuel.
        m_surface.mudSinkMax = 14.0;
        m_surface.sinkSpeed = 10.0 * Physics::PixelsPerMetre;
        m_surface.sinkRate = 60.0;
        m_surface.riseRate = 80.0;
        m_surface.sinkDrag = 2.0;
        m_surface.mudCarDrag = 2.5;
        m_surface.mudBoostFuel = 3.0;
        // The patches themselves are placed once the ground is built, below.
        break;
    }
    case 3:
        // Ice: tyres grip a little over half as well as on grass.
        m_surface.tyreGrip = 0.55;
        break;
    case 4:
        // Moon: half the gravity.
        m_surface.gravityScale = 0.5;
        m_surface.driveScale = 0.75;
        break;
    default:
        break;
    }

    m_pixelsPerMetre = Physics::PixelsPerMetre;
    const double scale = m_pixelsPerMetre;
    m_spawnX = course.spawnX * scale;
    m_finishX = course.finishX * scale;

    m_chains.clear();
    for (const Procedural::Chain &source : course.chains) {
        if (source.heights.size() < 2)
            continue;
        TerrainChain chain;
        chain.startX = source.startX * scale;
        chain.step = course.step * scale;
        chain.heights.reserve(static_cast<qsizetype>(source.heights.size()));
        for (double height : source.heights)
            chain.heights.append(height * scale);
        m_chains.append(chain);
    }

    m_gaps.clear();
    for (const Procedural::Ravine &ravine : course.ravines)
        m_gaps.append({ravine.takeoff * scale, ravine.landing * scale, ravine.bridge});

    m_iceLakes.clear();
    m_lakeBeds.clear();
    if (map == 3)
        placeIceLakes();

    // Swampy Vibe's mud patches, 15-35 m long, about 40 of them. Mud pools on
    // gentler ground: a patch slides forward (up to 150 m) until no slope on
    // it is steeper than about 22 degrees. On a steep climb in mud a car,
    // slowed to a crawl, would have nothing left to get up it with.
    if (map == 2) {
        constexpr double M = Physics::PixelsPerMetre;
        const auto gentle = [this](double from, double to) {
            for (double x = from; x <= to; x += M) {
                if (std::abs(surfaceSlope(x)) > 0.4 || gapAt(x))
                    return false;
            }
            return true;
        };
        double x = 150.0 * M;
        for (qint64 i = 0;; ++i) {
            const quint32 h = hashValue(static_cast<qint64>(seed) * 7907 + i);
            x += (70.0 + 90.0 * ((h & 0xFF) / 255.0)) * M;
            const double length = (15.0 + 20.0 * (((h >> 8) & 0xFF) / 255.0)) * M;
            double start = x;
            while (start < x + 150.0 * M && !gentle(start, start + length))
                start += 5.0 * M;
            if (start + length > m_finishX - 200.0 * M)
                break;
            if (start < x + 150.0 * M) {
                m_mudPatches.append({start, start + length, false});
                x = start + length;
            } else {
                x = start;
            }
        }
    }

    // Beachday hides quicksand in its ground, on fairly gentle ground clear of
    // the ravines. A patch is not a hole and is drawn like the rest of the
    // sand; only a slow car sinks into it. Patches are rare and short at the
    // start (about 900 m apart, 5-7 m long) and come thick and long by the
    // end (about 90 m apart, 11-13 m long).
    m_quicksand.clear();
    if (map == 1) {
        constexpr double M = Physics::PixelsPerMetre;
        const auto gentle = [this](double from, double to) {
            for (double x = from - 3.0 * M; x <= to + 3.0 * M; x += M) {
                if (std::abs(surfaceSlope(x)) > 0.45)
                    return false;
            }
            return true;
        };
        const auto nearRavine = [this](double from, double to) {
            for (const TerrainGap &gap : m_gaps) {
                if (to > gap.start - 40.0 * M && from < gap.end + 30.0 * M)
                    return true;
            }
            return false;
        };
        double x = 0.0;
        for (qint64 i = 0;; ++i) {
            const quint32 h = hashValue(static_cast<qint64>(seed) * 6151 + i);
            const double progress = std::clamp(x / m_finishX, 0.0, 1.0);
            const double spacing = 90.0 + 810.0 * std::pow(1.0 - progress, 2.2);
            x += spacing * (0.75 + 0.5 * ((h & 0xFF) / 255.0)) * M;
            const double length = (5.0 + 6.0 * progress + 2.0 * (((h >> 8) & 0xFF) / 255.0)) * M;
            // Slide forward to a suitable spot, but not most of the way to the next one.
            const double reach = std::min(150.0, 0.9 * spacing) * M;
            double start = x;
            while (start < x + reach && (nearRavine(start, start + length) || !gentle(start, start + length)))
                start += 5.0 * M;
            if (start + length > m_finishX - 200.0 * M)
                break;
            if (start < x + reach) {
                m_quicksand.append({start, start + length, false});
                x = start + length;
            } else {
                x = start;
            }
        }
    }

    // The Real Excursion's gravity wells, where gravity rises to twice the
    // real figure: 20-35 m long, about 120 m apart at the start and 50 m by
    // the end. A car in the air over one is pulled straight down. Each slides
    // forward (up to 120 m, or most of the gap) to a hump, where the car
    // would take off, if one is near. They keep clear of the ravines, so a
    // jump over one is never cut short by a well, and off climbs steeper
    // than about 31 degrees, which the car could not get up at that gravity.
    m_gravityWells.clear();
    if (map == 4) {
        constexpr double M = Physics::PixelsPerMetre;
        const auto nearRavine = [this](double from, double to) {
            for (const TerrainGap &gap : m_gaps) {
                if (to > gap.start - 45.0 * M && from < gap.end + 15.0 * M)
                    return true;
            }
            return false;
        };
        const auto steep = [this](double from, double to) {
            for (double x = from; x <= to; x += M) {
                if (surfaceSlope(x) > 0.6)
                    return true;
            }
            return false;
        };
        const auto unfit = [&](double from, double to) { return nearRavine(from, to) || steep(from, to); };
        // A hump: rising into it, falling away after.
        const auto hasHump = [this](double from, double to) {
            for (double x = from + 4.0 * M; x <= to - 4.0 * M; x += M) {
                if (surfaceSlope(x - 4.0 * M) > 0.12 && surfaceSlope(x + 4.0 * M) < -0.12)
                    return true;
            }
            return false;
        };
        double x = 120.0 * M;
        for (qint64 i = 0;; ++i) {
            const quint32 h = hashValue(static_cast<qint64>(seed) * 4513 + i);
            const double progress = std::clamp(x / m_finishX, 0.0, 1.0);
            const double spacing = 50.0 + 70.0 * std::pow(1.0 - progress, 1.5);
            x += spacing * (0.75 + 0.5 * ((h & 0xFF) / 255.0)) * M;
            const double length = (20.0 + 15.0 * (((h >> 8) & 0xFF) / 255.0)) * M;
            const double reach = std::min(120.0, 0.9 * spacing) * M;
            double start = x;
            while (start < x + reach && (unfit(start, start + length) || !hasHump(start, start + length)))
                start += 4.0 * M;
            if (start >= x + reach) {
                // No hump near: the next spot clear of ravines and steep
                // climbs will do, however far on.
                start = x;
                while (start < m_finishX && unfit(start, start + length))
                    start += 4.0 * M;
            }
            if (start + length > m_finishX - 150.0 * M)
                break;
            m_gravityWells.append({start, start + length, false});
            x = start + length;
        }
    }

    m_sections.clear();
    for (const Procedural::Zone &zone : course.zones)
        m_sections.append({zone.start * scale, zone.end * scale, QString::fromStdString(zone.name)});
}

void TerrainManager::setSpawnX(double x)
{
    x = Physics::clampValue(x, 0.0, m_finishX - 400.0);
    if (const TerrainGap *gap = gapAt(x))
        x = gap->end + 200.0;
    m_spawnX = x;
}

void TerrainManager::resetPickups(double spawnX)
{
    // Pickups are always laid out from the start of the course, so every can
    // and coin group sits at the same place on a given course however far
    // along the car starts. Anything behind the car is then dropped.
    m_pickups.clear();
    m_nextPickupX = 22.0 * Metre;
    // The first can comes a little sooner: the car starts from a standstill.
    m_nextFuelX = nextFuelX(0.0, 0.85 * FuelBudget * m_fuelBudgetScale);
    m_coinGroup = 0;
    ensurePickupsAhead(spawnX - 560.0);
    const double keepFrom = spawnX - 300.0;
    m_pickups.erase(std::remove_if(m_pickups.begin(), m_pickups.end(),
                                   [keepFrom](const Pickup &p) { return p.position.x() < keepFrom; }),
                    m_pickups.end());
}

const TerrainChain *TerrainManager::chainAt(double x) const
{
    auto it = std::upper_bound(m_chains.cbegin(), m_chains.cend(), x,
                               [](double value, const TerrainChain &chain) {
                                   return value < chain.startX;
                               });
    if (it == m_chains.cbegin())
        return nullptr;
    --it;
    return x <= it->endX() ? &*it : nullptr;
}

double TerrainManager::chainHeight(const TerrainChain &chain, double x) const
{
    const double position = Physics::clampValue((x - chain.startX) / chain.step, 0.0,
                                                static_cast<double>(chain.heights.size() - 1));
    const int index = std::min(static_cast<int>(position), static_cast<int>(chain.heights.size()) - 2);
    const double t = position - index;
    return chain.heights.at(index) + (chain.heights.at(index + 1) - chain.heights.at(index)) * t;
}

const TerrainGap *TerrainManager::gapAt(double x) const
{
    auto it = std::upper_bound(m_gaps.cbegin(), m_gaps.cend(), x,
                               [](double value, const TerrainGap &gap) {
                                   return value < gap.start;
                               });
    if (it == m_gaps.cbegin())
        return nullptr;
    --it;
    return x > it->start && x < it->end ? &*it : nullptr;
}

const TerrainGap *TerrainManager::quicksandAt(double x) const
{
    auto it = std::upper_bound(m_quicksand.cbegin(), m_quicksand.cend(), x,
                               [](double value, const TerrainGap &patch) { return value < patch.start; });
    if (it == m_quicksand.cbegin())
        return nullptr;
    --it;
    return x < it->end ? &*it : nullptr;
}

const TerrainGap *TerrainManager::iceAt(double x) const
{
    auto it = std::upper_bound(m_iceLakes.cbegin(), m_iceLakes.cend(), x,
                               [](double value, const TerrainGap &lake) { return value < lake.start; });
    if (it == m_iceLakes.cbegin())
        return nullptr;
    --it;
    return x <= it->end ? &*it : nullptr;
}

double TerrainManager::lakeBedAt(double x) const
{
    const TerrainGap *lake = iceAt(x);
    if (!lake)
        return surfaceHeight(x);
    const TerrainChain &bed = m_lakeBeds.at(static_cast<int>(lake - m_iceLakes.constData()));
    return chainHeight(bed, x);
}

void TerrainManager::placeIceLakes()
{
    // Arctic Elegance's frozen lakes sit below its cliffs: wherever the
    // ground drops at least 4 m within 15 m into a valley, the valley is
    // filled with flat ice up to a level that makes the lake 12-40 m wide.
    // At most one lake every 250 m, clear of the start, the finish and the
    // ravines.
    constexpr double M = Physics::PixelsPerMetre;
    const auto nearRavine = [this](double from, double to) {
        for (const TerrainGap &gap : m_gaps) {
            if (to > gap.start - 10.0 * M && from < gap.end + 10.0 * M)
                return true;
        }
        return false;
    };
    for (double x = 250.0 * M; x < m_finishX - 300.0 * M; x += 2.0 * M) {
        if (surfaceHeight(x) - surfaceHeight(x + 15.0 * M) < 4.0 * M)
            continue;
        // The valley floor: the lowest ground 15-70 m on.
        double floorX = x + 15.0 * M;
        double floorY = surfaceHeight(floorX);
        for (double v = floorX; v < x + 70.0 * M; v += M) {
            if (surfaceHeight(v) < floorY) {
                floorY = surfaceHeight(v);
                floorX = v;
            }
        }
        // It must rise again beyond, or there is nothing to hold a lake.
        double rise = 0.0;
        for (double v = floorX; v < floorX + 40.0 * M; v += M)
            rise = std::max(rise, surfaceHeight(v) - floorY);
        if (rise < 1.5 * M)
            continue;
        // Fill it until the lake is wide enough.
        double level = 0.0;
        double from = floorX;
        double to = floorX;
        for (double depth = 0.6 * M; depth <= 3.0 * M; depth += 0.2 * M) {
            level = floorY + depth;
            from = floorX;
            to = floorX;
            while (from > x && surfaceHeight(from - 0.25 * M) < level)
                from -= 0.25 * M;
            while (to < floorX + 60.0 * M && surfaceHeight(to + 0.25 * M) < level)
                to += 0.25 * M;
            if (to - from >= 12.0 * M)
                break;
        }
        if (to - from < 12.0 * M || to - from > 40.0 * M || nearRavine(from, to) || gapAt(from) || gapAt(to)) {
            x = floorX;
            continue;
        }
        // The lake fills a deep chasm, 7-10 m below the ice (or the valley's
        // own floor where that is deeper). From each shore the rock first
        // shelves gently under the ice, about 0.9 m down over the first
        // metre, then falls away steeply over the next 3.5 m to the floor.
        // Rocky ledges roughen the walls and boulders the floor. Then
        // flatten the ground to the ice's level: the ice is what the car
        // drives on.
        TerrainChain bed;
        bed.startX = from;
        bed.step = 0.25 * M;
        const qint64 lakeSeed = static_cast<qint64>(from);
        const double chasm = (7.0 + 3.0 * ((hashValue(lakeSeed) & 0xFF) / 255.0)) * M;
        constexpr double Shelf = 1.0 * M;
        constexpr double ShelfDepth = 0.9 * M;
        constexpr double Wall = 3.5 * M;
        // Value noise in 0..1 over cells of the given width.
        const auto noise = [lakeSeed](double bx, double cell, qint64 salt) {
            const double u = bx / cell;
            const qint64 i = static_cast<qint64>(std::floor(u));
            const double t = u - i;
            const double a = (hashValue(lakeSeed * 31 + i * 7919 + salt) & 0xFF) / 255.0;
            const double b = (hashValue(lakeSeed * 31 + (i + 1) * 7919 + salt) & 0xFF) / 255.0;
            return a + (b - a) * t * t * (3.0 - 2.0 * t);
        };
        for (double bx = from; bx <= to + 1e-6; bx += bed.step) {
            const double shore = std::min(bx - from, to - bx);
            double depth;
            if (shore < Shelf) {
                depth = ShelfDepth * std::pow(shore / Shelf, 1.5);
            } else {
                const double t = std::min((shore - Shelf) / Wall, 1.0);
                depth = ShelfDepth + (chasm - ShelfDepth) * t * t * (3.0 - 2.0 * t);
            }
            // Ledges and boulders: none at the waterline, growing out from it.
            const double rough = std::min(shore / (2.0 * M), 1.0);
            depth += rough * ((noise(bx, 1.5 * M, 1) - 0.5) * 0.9 * M + (noise(bx, 0.5 * M, 2) - 0.5) * 0.35 * M);
            bed.heights.append(std::min({surfaceHeight(bx), level, level - std::max(depth, 0.0)}));
        }
        for (TerrainChain &chain : m_chains) {
            for (int i = 0; i < chain.heights.size(); ++i) {
                const double cx = chain.startX + chain.step * i;
                if (cx >= from && cx <= to)
                    chain.heights[i] = std::max(chain.heights[i], level);
            }
        }
        m_iceLakes.append({from, to, false});
        m_lakeBeds.append(bed);
        x = to + 250.0 * M;
    }
}

int TerrainManager::sectionAt(double x) const
{
    for (int i = 0; i < m_sections.size(); ++i) {
        if (x < m_sections.at(i).end)
            return i;
    }
    return static_cast<int>(m_sections.size()) - 1;
}

double TerrainManager::surfaceHeight(double x) const
{
    if (m_chains.isEmpty())
        return 0.0;
    if (const TerrainChain *chain = chainAt(x))
        return chainHeight(*chain, x);
    if (x < m_chains.constFirst().startX)
        return m_chains.constFirst().heights.constFirst();
    for (int i = 1; i < m_chains.size(); ++i) {
        const TerrainChain &before = m_chains.at(i - 1);
        const TerrainChain &after = m_chains.at(i);
        if (x > before.endX() && x < after.startX) {
            const double t = (x - before.endX()) / (after.startX - before.endX());
            return before.heights.constLast() + (after.heights.constFirst() - before.heights.constLast()) * t;
        }
    }
    return m_chains.constLast().heights.constLast();
}

double TerrainManager::surfaceSlope(double x) const
{
    const TerrainChain *chain = chainAt(x);
    if (!chain)
        return 0.0;
    const double x0 = std::max(chain->startX, x - chain->step);
    const double x1 = std::min(chain->endX(), x + chain->step);
    if (x1 - x0 < 1e-9)
        return 0.0;
    return (chainHeight(*chain, x1) - chainHeight(*chain, x0)) / (x1 - x0);
}

double TerrainManager::terrainHeight(double x) const
{
    return gapAt(x) ? GapFloor : surfaceHeight(x);
}

double TerrainManager::mudAt(double x) const
{
    if (m_mudPatches.isEmpty())
        return 0.0;
    auto it = std::upper_bound(m_mudPatches.cbegin(), m_mudPatches.cend(), x,
                               [](double value, const TerrainGap &patch) { return value < patch.start; });
    if (it == m_mudPatches.cbegin())
        return 0.0;
    --it;
    if (x >= it->end)
        return 0.0;
    // Eases in and out over the first and last 3 m of the patch.
    constexpr double Edge = 3.0 * Physics::PixelsPerMetre;
    const double in = Physics::clampValue((x - it->start) / Edge, 0.0, 1.0);
    const double out = Physics::clampValue((it->end - x) / Edge, 0.0, 1.0);
    return std::min(in, out);
}

double TerrainManager::gravityWellAt(double x) const
{
    if (m_gravityWells.isEmpty())
        return 0.0;
    auto it = std::upper_bound(m_gravityWells.cbegin(), m_gravityWells.cend(), x,
                               [](double value, const TerrainGap &well) { return value < well.start; });
    if (it == m_gravityWells.cbegin())
        return 0.0;
    --it;
    if (x >= it->end)
        return 0.0;
    constexpr double Edge = 2.0 * Physics::PixelsPerMetre;
    const double in = Physics::clampValue((x - it->start) / Edge, 0.0, 1.0);
    const double out = Physics::clampValue((it->end - x) / Edge, 0.0, 1.0);
    const double t = std::min(in, out);
    return t * t * (3.0 - 2.0 * t);
}

double TerrainManager::gravityScaleAt(double x) const
{
    const double well = gravityWellAt(x);
    return m_surface.gravityScale + (Physics::GravityWellScale - m_surface.gravityScale) * well;
}

double TerrainManager::mudBlendAt(double x) const
{
    if (m_mudPatches.isEmpty())
        return 0.0;
    constexpr double Outside = 2.0 * Physics::PixelsPerMetre;
    constexpr double Inside = 3.0 * Physics::PixelsPerMetre;
    // The nearest patch starting at or before x + Outside.
    auto it = std::upper_bound(m_mudPatches.cbegin(), m_mudPatches.cend(), x + Outside,
                               [](double value, const TerrainGap &patch) { return value < patch.start; });
    if (it == m_mudPatches.cbegin())
        return 0.0;
    --it;
    if (x >= it->end + Outside)
        return 0.0;
    const double in = Physics::clampValue((x - (it->start - Outside)) / (Outside + Inside), 0.0, 1.0);
    const double out = Physics::clampValue(((it->end + Outside) - x) / (Outside + Inside), 0.0, 1.0);
    const double t = std::min(in, out);
    return t * t * (3.0 - 2.0 * t);
}

bool TerrainManager::findTerrainContact(const QPointF &center, double radius,
                                         QPointF *normal, double *depth,
                                         double openFrom, double openTo) const
{
    // Inside [openFrom, openTo] the ice is broken: the ground there is the
    // frozen lake's bed (the same as the surface outside a lake).
    const auto heightAt = [&](double x) {
        return x > openFrom && x < openTo ? lakeBedAt(x) : surfaceHeight(x);
    };
    const double step = m_chains.isEmpty() ? 20.0 : m_chains.constFirst().step;
    const double reach = radius + 6.0;
    const double left = center.x() - reach;
    const double right = center.x() + reach;

    QVarLengthArray<double, 64> xs;
    xs.append(left);
    for (double x = std::floor(left / step) * step + step; x < right; x += step)
        xs.append(x);
    xs.append(right);
    for (const TerrainGap &gap : m_gaps) {
        if (gap.start > right)
            break;
        if (gap.start > left)
            xs.append(gap.start);
        if (gap.end > left && gap.end < right)
            xs.append(gap.end);
    }
    std::sort(xs.begin(), xs.end());

    QVarLengthArray<QPointF, 72> outline;
    bool previousInGap = false;
    for (int i = 0; i < xs.size(); ++i) {
        const double x = xs.at(i);
        const bool inGap = gapAt(x) != nullptr;
        if (i > 0 && inGap != previousInGap)
            outline.append(QPointF(inGap ? xs.at(i - 1) : x, GapFloor));
        outline.append(QPointF(x, inGap ? GapFloor : heightAt(x)));
        previousInGap = inGap;
    }

    double bestDistanceSq = std::numeric_limits<double>::max();
    QPointF bestPoint;
    QPointF bestOutward;
    for (int i = 1; i < outline.size(); ++i) {
        const QPointF a = outline.at(i - 1);
        const QPointF segment = outline.at(i) - a;
        const double segmentLengthSq = QPointF::dotProduct(segment, segment);
        if (segmentLengthSq < 1e-12)
            continue;
        const double t = Physics::clampValue(QPointF::dotProduct(center - a, segment) / segmentLengthSq, 0.0, 1.0);
        const QPointF closest = a + segment * t;
        const QPointF toCenter = center - closest;
        const double distanceSq = QPointF::dotProduct(toCenter, toCenter);
        if (distanceSq < bestDistanceSq) {
            bestDistanceSq = distanceSq;
            bestPoint = closest;
            bestOutward = QPointF(-segment.y(), segment.x()) / std::sqrt(segmentLengthSq);
        }
    }
    if (outline.size() < 2)
        return false;

    const double distance = std::sqrt(bestDistanceSq);
    const bool inside = center.y() < (gapAt(center.x()) ? GapFloor : heightAt(center.x()));
    if (inside) {
        *normal = distance > 1e-9 ? (bestPoint - center) / distance : bestOutward;
        *depth = radius + distance;
        return true;
    }
    if (distance >= radius)
        return false;

    *normal = distance > 1e-9 ? (center - bestPoint) / distance : bestOutward;
    *depth = radius - distance;
    return true;
}

void TerrainManager::updatePickups(const QPointF &chassisPos, const QPointF &headPos, double cameraX, int &coins, double &fuel, int &score)
{
    for (Pickup &pickup : m_pickups) {
        if (pickup.collected)
            continue;

        const QPointF deltaChassis = pickup.position - chassisPos;
        const QPointF deltaHead = pickup.position - headPos;
        if (QPointF::dotProduct(deltaChassis, deltaChassis) < 86.0 * 86.0
            || QPointF::dotProduct(deltaHead, deltaHead) < 64.0 * 64.0) {
            pickup.collected = true;
            if (pickup.type == Pickup::Type::Coin) {
                coins += pickup.value;
            } else {
                fuel = 100.0;
                score += 250;
            }
        }
    }

    while (!m_pickups.isEmpty()
           && (m_pickups.first().collected
               || m_pickups.first().position.x() < cameraX - 300.0)) {
        m_pickups.removeFirst();
    }
}

double TerrainManager::nextFuelX(double from, double budget) const
{
    // Walk forward a metre at a time, charging each metre by the gradient
    // averaged over the car's length and by how fast that gradient changes,
    // until the fuel budget is spent.
    constexpr double Step = Metre;
    constexpr double HalfCar = 2.25 * Metre;
    auto gradientAt = [this](double x) {
        return (surfaceHeight(x + HalfCar) - surfaceHeight(x - HalfCar)) / (2.0 * HalfCar);
    };
    double cost = 0.0;
    double x = from;
    double gradient = gradientAt(x);
    while (cost < budget && x < m_finishX) {
        const double nextGradient = gradientAt(x + Step);
        cost += std::max(MinCostPerMetre, 1.0 + ClimbCost * std::max(0.0, gradient)
                                              - DescentSaving * std::max(0.0, -gradient)
                                              + BumpCost * std::abs(nextGradient - gradient)
                                              + MudCost * mudAt(x));
        gradient = nextGradient;
        x += Step;
    }
    return x;
}

void TerrainManager::ensurePickupsAhead(double cameraX)
{
    constexpr double CoinSpacing = 55.0;
    const double horizon = std::min(cameraX + DesignWidth + 900.0, m_finishX - 400.0);

    // Moves [x, x + span] past any ravine, keeping clear of its run-up and landing.
    auto clearOfGaps = [this](double x, double span) {
        for (const TerrainGap &gap : m_gaps) {
            if (x + span > gap.start - 500.0 && x < gap.end + 150.0)
                x = gap.end + 150.0;
        }
        return x;
    };

    // Coin groups and fuel cans are placed in order along the course, so the
    // pickup list stays sorted by x.
    while (std::min(m_nextPickupX, m_nextFuelX) < horizon) {
        if (m_nextFuelX <= m_nextPickupX) {
            const double x = clearOfGaps(m_nextFuelX, 0.0);
            if (x != m_nextFuelX) {
                m_nextFuelX = x;
                continue;
            }
            m_pickups.push_back({Pickup::Type::Fuel, QPointF(x, surfaceHeight(x) + 65.0), false, 0});
            m_nextFuelX = nextFuelX(x, FuelBudget * m_fuelBudgetScale);
            // Leave the can on its own rather than inside a row of coins.
            m_nextPickupX = std::max(m_nextPickupX, x + 4.0 * Metre);
            continue;
        }

        const quint32 hash = hashValue(m_coinGroup);
        const int count = 5 + static_cast<int>(hash % 4);  // 5 to 8 coins
        const double span = (count - 1) * CoinSpacing;
        const double start = clearOfGaps(m_nextPickupX, span);
        if (start != m_nextPickupX) {
            m_nextPickupX = start;
            continue;
        }
        if (start + span > m_nextFuelX - 3.0 * Metre && start < m_nextFuelX + 4.0 * Metre) {
            // The group would crowd the next fuel can; start after it instead.
            m_nextPickupX = m_nextFuelX + 4.0 * Metre;
            continue;
        }

        // The row follows the ground: each coin sits a fixed distance out
        // along the ground's normal, and neighbours are evenly spaced along
        // the slope rather than horizontally.
        constexpr double CoinLift = 70.0;
        const int value = coinValueAt(start, ((hash >> 8) & 0xFFFF) / 65536.0);
        double x = start;
        for (int i = 0; i < count; ++i) {
            const double slope = surfaceSlope(x);
            const double stretch = std::sqrt(1.0 + slope * slope);
            const QPointF normal(-slope / stretch, 1.0 / stretch);  // y is up
            // Without coins the groups are still spaced out the same, so the
            // fuel cans stay where they would be.
            if (m_coinsOn)
                m_pickups.push_back({Pickup::Type::Coin, QPointF(x, surfaceHeight(x)) + normal * CoinLift, false, value});
            x += CoinSpacing / stretch;
        }
        ++m_coinGroup;
        // 45 to 110 m of open road before the next group.
        const double gap = 45.0 + 65.0 * (((hash >> 24) & 0xFF) / 255.0);
        m_nextPickupX = start + span + gap * Metre;
    }
}

} // namespace Terrain
