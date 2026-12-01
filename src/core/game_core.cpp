#include "game_core.h"
#include <QtGlobal>
#include <cmath>
#include <algorithm>

namespace Core {

void GameCore::loadCourse(const QString &resourcePath)
{
    m_terrain.loadCourse(resourcePath);
    m_bridges.build(m_terrain);
}

void GameCore::generateCourse(quint32 seed, int map)
{
    m_terrain.generateCourse(seed, map);
    m_bridges.build(m_terrain);
}

void GameCore::resetGame()
{
    clearKeys();
    m_bridges.reset();
    const double spawnX = m_terrain.spawnX();
    m_vehicle.reset(spawnX, m_terrain.surfaceHeight(spawnX));
    m_gameOverReason.clear();
    m_stuck = false;
    m_stuckTime = 0.0;
    m_stuckAt = QPointF();
    m_lightning = Lightning::None;
    m_lightningTime = 0.0;
    m_nextLightning = FirstLightning;
    m_lightningCount = 0;
    m_struck = false;
    m_struckTime = 0.0;
    m_asteroids.clear();
    m_nextAsteroid = FirstAsteroid;
    m_asteroidCount = 0;
    m_smashed = false;
    m_smashedTime = 0.0;
    m_currentSection = -1;
    m_zoneBannerDelay = 0.5;
    m_zoneBannerTime = 0.0;
    m_cameraX = cameraTarget().x();
    m_cameraY = cameraTarget().y();
    m_survivalTime = 0.0;
    m_score = 0;
    m_coins = 0;
    m_paused = false;
    m_gameOver = false;
    m_finished = false;
    m_terrain.resetPickups(spawnX);
}

void GameCore::tick(double frameTime)
{
    if (!m_paused && !m_gameOver) {
        updatePhysics(frameTime);

        double fuel = m_vehicle.fuel();
        const QPointF headArm = Physics::rotatePoint(m_vehicle.headLocal(), m_vehicle.chassis().angle);
        const QPointF headPos = m_vehicle.chassis().position + headArm;
        m_terrain.updatePickups(m_vehicle.chassis().position, headPos, m_cameraX, m_coins, fuel, m_score);
        m_vehicle.setFuel(fuel);
        m_terrain.ensurePickupsAhead(m_cameraX);
        m_survivalTime += frameTime;

        const int section = m_terrain.sectionAt(m_vehicle.chassis().position.x());
        if (m_zoneBannerDelay > 0.0) {
            m_zoneBannerDelay -= frameTime;
            if (m_zoneBannerDelay <= 0.0) {
                m_currentSection = section;
                m_zoneBannerTime = 5.0;
            }
        } else if (section != m_currentSection) {
            m_currentSection = section;
            m_zoneBannerTime = 5.0;
        }
        m_zoneBannerTime = std::max(0.0, m_zoneBannerTime - frameTime);

        const QPointF target = cameraTarget();
        const double follow = 1.0 - std::exp(-frameTime * 4.0);
        m_cameraX += (target.x() - m_cameraX) * follow;
        m_cameraY += (target.y() - m_cameraY) * follow;
    }
}

QPointF GameCore::cameraTarget() const
{
    const double chassisX = m_vehicle.chassis().position.x();
    const double chassisY = m_vehicle.chassis().position.y();
    const double targetCameraX = std::max(0.0, chassisX - 560.0);

    double lowestAhead = m_terrain.surfaceHeight(chassisX);
    double highestAhead = lowestAhead;
    for (double x = chassisX - 300.0; x <= chassisX + 1000.0; x += 40.0) {
        const double height = m_terrain.surfaceHeight(x);
        lowestAhead = std::min(lowestAhead, height);
        highestAhead = std::max(highestAhead, height);
    }
    double targetCameraY = m_terrain.surfaceHeight(chassisX) - 260.0;
    const double lowLimit = lowestAhead - 70.0;
    const double highLimit = highestAhead - 940.0;
    targetCameraY = highLimit <= lowLimit ? Physics::clampValue(targetCameraY, highLimit, lowLimit)
                                          : (highLimit + lowLimit) * 0.5;
    targetCameraY = Physics::clampValue(targetCameraY, chassisY - 880.0, chassisY - 240.0);
    return {targetCameraX, targetCameraY};
}

void GameCore::updatePhysics(double dt)
{
    if (dt <= 0.0)
        return;

    // A car caught in quicksand, struck by lightning or hit by an asteroid
    // no longer answers the controls.
    const bool helpless = m_stuck || m_struck || m_smashed;
    const bool accelerate = !helpless && accelerating();
    const bool reverse = !helpless && reversing();
    const bool boost = !helpless && boosting();
    const double throttle = (accelerate ? 1.0 : 0.0) - (reverse ? 1.0 : 0.0);

    m_vehicle.setHeadHit(false);
    m_vehicle.setBodyContact(false);
    const double h = dt / Physics::PhysicsSubsteps;
    for (int i = 0; i < Physics::PhysicsSubsteps; ++i) {
        // Bridges move in the same substeps, so the car and the deck it
        // rests on push against each other every step.
        m_bridges.beginStep(h, m_vehicle.chassis().position.x());
        m_vehicle.stepPhysics(h, throttle, boost, m_terrain, &m_bridges);
        m_bridges.endStep(h);
    }

    // The engine burns fuel the whole time, so stopping or crawling still
    // costs fuel. Per second, as a percentage of the tank: 1.0 idling, 2.4
    // on the gas (about 42 s, or 580 m at the car's usual 14 m/s), 4.0
    // boosting (more fuel per metre than plain gas).
    // Boosting through mud (Swampy Vibe) costs several times as much: up to
    // SurfaceModel::mudBoostFuel times, as deep into a patch as the deeper
    // tyre on the ground is.
    if (m_vehicle.fuel() > 0.0) {
        double burn = boost && throttle > 0.0 ? 4.0 : throttle != 0.0 ? 2.4 : 1.0;
        const Physics::SurfaceModel &surface = m_terrain.surface();
        if (boost && throttle > 0.0 && surface.mudBoostFuel > 1.0 && m_vehicle.wheelContacts() > 0) {
            double mud = 0.0;
            for (const Physics::RigidBody &wheel : m_vehicle.wheels())
                mud = std::max(mud, m_terrain.mudAt(wheel.position.x()));
            burn *= 1.0 + (surface.mudBoostFuel - 1.0) * mud;
        }
        m_vehicle.consumeFuel(dt * burn);
    }

    if (m_vehicle.chassis().position.x() < 250.0) {
        const double push = 250.0 - m_vehicle.chassis().position.x();
        for (Physics::RigidBody *body : {&m_vehicle.chassis(), &m_vehicle.wheels()[0], &m_vehicle.wheels()[1]}) {
            body->position.rx() += push;
            body->velocity.setX(std::max(0.0, body->velocity.x()));
        }
    }

    const double groundAngle = std::atan(m_terrain.surfaceSlope(m_vehicle.chassis().position.x()));
    const double tilt = std::abs(std::remainder(m_vehicle.chassis().angle - groundAngle, 2.0 * Physics::Pi));
    const bool upsideDown = tilt > Physics::FlippedAngle && m_vehicle.bodyContact();
    const bool stalledOnSide =
        tilt > Physics::OnSideAngle && m_vehicle.bodyContact() && Physics::length(m_vehicle.chassis().velocity) < 60.0;
    m_vehicle.setFlipTimer(upsideDown || stalledOnSide ? m_vehicle.flipTimer() + dt : 0.0);

    const bool fuelFinished = m_vehicle.fuel() <= 0.0 && m_vehicle.wheelContacts() > 0
                              && std::abs(m_vehicle.chassis().velocity.x()) < 16.0;
    const QPointF chassisPos = m_vehicle.chassis().position;
    const bool fellIntoGap = chassisPos.y() < m_terrain.surfaceHeight(chassisPos.x()) - 220.0;

    // Quicksand. Once the car is caught (see VehicleEntity::stepPhysics) the
    // controls stop working, it sinks for a few seconds, and the run ends.
    // Falling through the ice of a frozen lake (Arctic Elegance) works the
    // same way: the car sinks into the water.
    if (!m_stuck && m_vehicle.caught()) {
        m_stuck = true;
        m_stuckTime = 0.0;
        const double at = m_vehicle.trap() == Vehicle::VehicleEntity::Trap::Ice ? m_vehicle.breakX() : chassisPos.x();
        m_stuckAt = QPointF(at, m_terrain.surfaceHeight(at));
        clearKeys();
    }
    if (m_stuck)
        m_stuckTime += dt;

    updateLightning(dt);
    if (m_struck)
        m_struckTime += dt;
    updateAsteroids(dt);
    if (m_smashed)
        m_smashedTime += dt;

    if (m_struck) {
        if (m_struckTime >= StruckTime)
            m_gameOverReason = QStringLiteral("STRUCK BY LIGHTNING");
    } else if (m_smashed) {
        if (m_smashedTime >= SmashedTime)
            m_gameOverReason = QStringLiteral("HIT BY AN ASTEROID");
    } else if (m_stuck) {
        if (m_stuckTime >= Physics::QuicksandSinkTime)
            m_gameOverReason = isThroughIce() ? QStringLiteral("FELL THROUGH THE ICE")
                                              : QStringLiteral("STUCK IN QUICKSAND");
    } else if (chassisPos.x() >= m_terrain.finishX()) {
        m_finished = true;
        m_gameOverReason = QStringLiteral("FINISHED!");
    } else if (m_vehicle.headHit())
        m_gameOverReason = QStringLiteral("HEAD CRASH");
    else if (m_vehicle.flipTimer() > Physics::FlipGraceTime)
        m_gameOverReason = QStringLiteral("FLIPPED OVER");
    else if (fellIntoGap)
        m_gameOverReason = QStringLiteral("FELL IN");
    else if (fuelFinished)
        m_gameOverReason = QStringLiteral("OUT OF FUEL");

    if (!m_gameOverReason.isEmpty()) {
        m_gameOver = true;
        clearKeys();
    }

    const double metres = std::max(0.0, m_vehicle.chassis().position.x()) / m_terrain.pixelsPerMetre();
    // m_coins is the total value of the coins collected, not how many.
    m_score = std::max(m_score, static_cast<int>(metres * 2.5) + m_coins);
}

void GameCore::updateLightning(double dt)
{
    if (!m_terrain.hasLightning())
        return;
    m_lightningTime += dt;
    switch (m_lightning) {
    case Lightning::None: {
        m_nextLightning -= dt;
        if (m_nextLightning > 0.0 || m_stuck || m_struck)
            return;
        // Aim at about where the car will be when the bolt lands, if it
        // keeps going as it is, give or take a few metres: braking or
        // speeding up gets it out from under the bolt.
        const quint32 hash = Terrain::hashValue(static_cast<qint64>(m_lightningCount) * 7919 + 1337);
        const double metre = m_terrain.pixelsPerMetre();
        const double offset = (((hash & 0xFFFF) / 65535.0) * 2.0 - 1.0) * LightningScatter * metre;
        const double x = m_vehicle.chassis().position.x() + m_vehicle.chassis().velocity.x() * LightningWarning + offset;
        if (m_terrain.gapAt(x) || x > m_terrain.finishX() - 20.0 * metre) {
            m_nextLightning = 1.0;  // over a ravine or the finish: try again shortly
            return;
        }
        m_lightningX = x;
        m_lightning = Lightning::Warning;
        m_lightningTime = 0.0;
        return;
    }
    case Lightning::Warning:
        if (m_lightningTime < LightningWarning)
            return;
        m_lightning = Lightning::Strike;
        m_lightningTime = 0.0;
        ++m_lightningCount;
        // The bolt hits the car if it lands anywhere from just behind the
        // rear tyre to just ahead of the front one.
        {
            const double reach = 0.4 * m_terrain.pixelsPerMetre();
            const auto &wheels = m_vehicle.wheels();
            const double tyre = m_vehicle.shape().wheelRadius;
            const double rear = std::min(wheels[0].position.x(), wheels[1].position.x()) - tyre - reach;
            const double front = std::max(wheels[0].position.x(), wheels[1].position.x()) + tyre + reach;
            if (!m_stuck && !m_struck && m_lightningX > rear && m_lightningX < front) {
                m_struck = true;
                m_struckTime = 0.0;
                clearKeys();
            }
        }
        return;
    case Lightning::Strike:
        if (m_lightningTime < LightningStrike)
            return;
        m_lightning = Lightning::None;
        m_lightningTime = 0.0;
        const quint32 hash = Terrain::hashValue(static_cast<qint64>(m_lightningCount) * 104729 + 7);
        m_nextLightning = LightningEvery + LightningSpread * ((hash & 0xFFFF) / 65535.0);
        return;
    }
}

QPointF GameCore::asteroidPosition(const Asteroid &asteroid)
{
    const double t = std::min(asteroid.time / AsteroidFall, 1.0);
    return asteroid.from + (asteroid.to - asteroid.from) * t;
}

bool GameCore::asteroidHitsCar(const QPointF &at, double radius) const
{
    // The car as five circles: both tyres, and the body's middle and ends.
    const Physics::RigidBody &chassis = m_vehicle.chassis();
    const QPointF along = Physics::rotatePoint(QPointF(110.0, 0.0), chassis.angle);
    const QPointF centres[] = {chassis.position, chassis.position + along, chassis.position - along,
                               m_vehicle.wheels()[0].position, m_vehicle.wheels()[1].position};
    const double tyre = m_vehicle.shape().wheelRadius;
    const double sizes[] = {60.0, 50.0, 50.0, tyre, tyre};
    for (int i = 0; i < 5; ++i) {
        if (Physics::length(at - centres[i]) < radius + sizes[i])
            return true;
    }
    return false;
}

void GameCore::updateAsteroids(double dt)
{
    if (!m_terrain.hasAsteroids())
        return;
    const double metre = m_terrain.pixelsPerMetre();

    for (Asteroid &asteroid : m_asteroids) {
        const bool falling = asteroid.time < AsteroidFall;
        asteroid.time += dt;
        if (!falling || asteroid.hitCar)
            continue;
        // On the way down the rock itself hits; as it lands, its blast
        // reaches a little further.
        const bool landing = asteroid.time >= AsteroidFall;
        const QPointF at = asteroidPosition(asteroid);
        const double reach = landing ? asteroid.radius * 1.1 : asteroid.radius * 0.75;
        if (!m_stuck && !m_struck && !m_smashed && !m_finished && asteroidHitsCar(at, reach)) {
            m_smashed = true;
            m_smashedTime = 0.0;
            clearKeys();
            // It stops where it hit, and its impact shows there.
            asteroid.hitCar = true;
            asteroid.to = at;
            asteroid.time = AsteroidFall;
        }
    }
    m_asteroids.erase(std::remove_if(m_asteroids.begin(), m_asteroids.end(),
                                     [](const Asteroid &a) { return a.time > AsteroidFall + AsteroidImpact; }),
                      m_asteroids.end());

    m_nextAsteroid -= dt;
    if (m_nextAsteroid > 0.0 || m_stuck || m_struck || m_smashed || m_finished)
        return;
    const int n = m_asteroidCount;
    const auto random = [n](int salt) {
        return (Terrain::hashValue(static_cast<qint64>(n) * 7919 + salt * 104729) & 0xFFFF) / 65535.0;
    };
    m_nextAsteroid = AsteroidEvery + AsteroidSpread * random(1);

    // Where it lands: one in five aimed at where the car is headed, give or
    // take a few metres; the rest 5-15 m to one side or the other of that
    // spot, which miss a car that keeps going as it is.
    const Physics::RigidBody &chassis = m_vehicle.chassis();
    const double headed = chassis.position.x() + chassis.velocity.x() * AsteroidFall;
    // All of them land on screen, from about 5 m behind the car to 17 m
    // ahead of it, so a miss that would fall outside that lands on the
    // other side instead.
    const double side = random(3) < 0.5 ? -1.0 : 1.0;
    const double off = (5.0 + 10.0 * random(8)) * metre;
    double x = headed + side * off;
    if (x < chassis.position.x() - 5.0 * metre || x > chassis.position.x() + 17.0 * metre)
        x = headed - side * off;
    if (random(2) < AsteroidAimed)
        x = headed + (random(8) * 2.0 - 1.0) * AsteroidScatter * metre;
    if (const Terrain::TerrainGap *gap = m_terrain.gapAt(x))
        x = gap->end + 2.0 * metre;  // not into a ravine: just past it
    if (x > m_terrain.finishX() - 20.0 * metre)
        return;

    Asteroid asteroid;
    asteroid.radius = (0.5 + 0.6 * random(4)) * metre;
    asteroid.sprite = static_cast<int>(random(5) * 4.0) % 4;
    asteroid.spin = (random(6) * 2.0 - 1.0) * 1.2;
    // It sinks a little into the ground as it lands.
    asteroid.to = QPointF(x, m_terrain.surfaceHeight(x) + asteroid.radius * 0.3);
    // It comes in from high above, slanting up to 30 degrees either way.
    const double slant = (random(7) * 2.0 - 1.0) * 0.52;
    const double height = 16.0 * metre;
    asteroid.from = asteroid.to + QPointF(-std::tan(slant) * height, height);
    m_asteroids.append(asteroid);
    ++m_asteroidCount;
}

void GameCore::handleKeyPress(int key)
{
    m_keys.insert(key);
}

void GameCore::handleKeyRelease(int key)
{
    m_keys.remove(key);
}

void GameCore::clearKeys()
{
    m_keys.clear();
    m_gasPedal = false;
    m_brakePedal = false;
    m_boostPedal = false;
}

bool GameCore::isKeyPressed(int key) const
{
    return m_keys.contains(key);
}

void GameCore::endRun(const QString &reason)
{
    if (m_gameOver)
        return;
    m_gameOverReason = reason;
    m_gameOver = true;
    clearKeys();
}

void GameCore::togglePause()
{
    if (!m_gameOver) {
        m_paused = !m_paused;
        clearKeys();
    }
}

void GameCore::setPedal(Pedal pedal, bool down)
{
    // Like key presses, pedals cannot be pushed while paused or after the run ends.
    if (down && (m_paused || m_gameOver))
        return;
    switch (pedal) {
    case Pedal::Gas:
        m_gasPedal = down;
        break;
    case Pedal::Brake:
        m_brakePedal = down;
        break;
    case Pedal::Boost:
        m_boostPedal = down;
        break;
    }
}

bool GameCore::accelerating() const
{
    return m_gasPedal || isKeyPressed(Qt::Key_Right) || isKeyPressed(Qt::Key_D);
}

bool GameCore::reversing() const
{
    return m_brakePedal || isKeyPressed(Qt::Key_Left) || isKeyPressed(Qt::Key_A);
}

bool GameCore::boosting() const
{
    return m_boostPedal || isKeyPressed(Qt::Key_Space);
}

} // namespace Core
