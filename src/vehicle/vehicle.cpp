#include "vehicle.h"
#include "../terrain/bridge.h"
#include "../terrain/terrain.h"

#include <QVarLengthArray>
#include <algorithm>
#include <cmath>

namespace Vehicle {

using namespace Physics;

QPointF VehicleEntity::headLocal() const
{
    for (const BodyCollider &collider : m_shape.colliders) {
        if (collider.head)
            return chassisLocal(collider.x, collider.y);
    }
    return chassisLocal(0.0, 0.0);
}

void VehicleEntity::reset(double spawnX, double surfaceHeightAtSpawn)
{
    m_chassis = RigidBody{};
    m_chassis.position = QPointF(spawnX, surfaceHeightAtSpawn + m_shape.wheelRadius
                                              - chassisLocal(0.0, WheelLocalY).y() + 4.0);
    m_chassis.inverseMass = 1.0 / ChassisMass;
    m_chassis.inverseInertia = 1.0 / ChassisInertia;
    for (int i = 0; i < 2; ++i) {
        RigidBody &wheel = m_wheels[i];
        wheel = RigidBody{};
        wheel.position = m_chassis.position
                         + chassisLocal(i == 0 ? -m_shape.wheelOffset : m_shape.wheelOffset, WheelLocalY);
        wheel.inverseMass = 1.0 / WheelMass;
        wheel.inverseInertia = 1.0 / (0.5 * WheelMass * m_shape.wheelRadius * m_shape.wheelRadius);
    }
    m_wheelContacts = 0;
    m_headHit = false;
    m_bodyContact = false;
    m_flipTimer = 0.0;
    m_fuel = 100.0;
    m_sink = {0.0, 0.0};
    m_quicksandSink = {0.0, 0.0};
    m_caught = false;
    m_trapStart = 0.0;
    m_trapEnd = 0.0;
    m_trap = Trap::None;
    m_trapFrom = 0.0;
    m_trapTo = 0.0;
    m_breakX = 0.0;
    m_holeOpen = false;
    m_holeFrom = 0.0;
    m_holeTo = 0.0;
    m_holeTime = 0.0;
    m_inHoleTime = 0.0;
    m_wasTouching = {false, false, false};
    m_airTime = {0.0, 0.0, 0.0};
    m_lastLanding = 0.0;
}

void VehicleEntity::catchIn(Trap trap, double from, double to)
{
    // The whole car goes under, even any part still beside the patch or
    // lake: the ground gives way under all of the car.
    constexpr double Margin = 60.0;
    m_caught = true;
    m_trap = trap;
    m_trapFrom = from;
    m_trapTo = to;
    m_trapStart = std::min({from, m_wheels[0].position.x(), m_wheels[1].position.x(), m_chassis.position.x()}) - Margin;
    m_trapEnd = std::max({to, m_wheels[0].position.x(), m_wheels[1].position.x(), m_chassis.position.x()}) + Margin;
}

void VehicleEntity::stepPhysics(double h, double throttle, bool boost, const Terrain::TerrainManager &terrain,
                                Terrain::BridgeSet *bridges)
{
    struct Contact {
        RigidBody *body;
        QPointF arm;
        QPointF normal;
        double normalLambda;
        double dynamicFriction;
        bool stuck;
    };

    RigidBody *const bodies[] = {&m_chassis, &m_wheels[0], &m_wheels[1]};
    const bool hasFuel = m_fuel > 0.0;
    // Beach tyres sink less into sand, and it holds them back less.
    SurfaceModel surface = terrain.surface();
    if (m_beachTyres && surface.sand) {
        surface.sinkMax *= BeachTyreSink;
        surface.sinkDrag *= BeachTyreDrag;
        surface.groundDrag *= BeachTyreDrag;
        surface.boostGroundDrag *= BeachTyreDrag;
    }
    // The gravity here: the map's, or more in one of the moon's gravity wells
    // (taken where the body is, for the whole car).
    const double well = terrain.gravityWellAt(m_chassis.position.x());
    const double gravityScale = terrain.gravityScaleAt(m_chassis.position.x());
    // Where gravity is heavier than real, the springs stiffen by the same
    // factor, so the car sits at the same height, and the dampers by its
    // square root, so it settles as quickly. (The moon keeps the real-gravity
    // springs.)
    const double springScale = std::max(1.0, gravityScale);

    // 1. Integrate external forces, engine and brakes.
    for (RigidBody *body : bodies) {
        body->previousPosition = body->position;
        body->previousAngle = body->angle;
        body->velocity.ry() -= Gravity * gravityScale * h;
    }
    // How fast each body is coming down before it meets the ground, for
    // telling how hard a landing is (rear tyre, front tyre, body).
    const double fallSpeed[3] = {-m_wheels[0].velocity.y(), -m_wheels[1].velocity.y(), -m_chassis.velocity.y()};

    // A gravity well holds the car down, so the engine gets its full torque
    // back there (the moon eases it off, or the nose would lift).
    const double driveScale = surface.driveScale + (1.0 - surface.driveScale) * well;
    // The engine is scaled to the car's tyres: bigger ones get more torque,
    // so they push the car as hard, and spin slower for the same speed. The
    // top speed is then the car's own (topSpeed times the jeep's).
    const double tyre = m_shape.wheelRadius / WheelRadius;
    const double driveTorque = (boost ? BoostDriveTorque : DriveTorque) * driveScale * tyre;
    const double maxSpin = (boost ? BoostWheelSpin : MaxWheelSpin) * m_shape.topSpeed / tyre;
    const double maxReverseSpin = MaxReverseSpin / tyre;
    for (RigidBody &wheel : m_wheels) {
        const double spin = -wheel.angularVelocity;
        double torque = 0.0;
        if (throttle > 0.0 && hasFuel) {
            torque = -driveTorque * clampValue((maxSpin - spin) / (maxSpin * 0.15), 0.0, 1.0);
        } else if (throttle < 0.0) {
            if (spin > 0.5 / tyre)
                torque = std::min(BrakeTorque * tyre, spin / (wheel.inverseInertia * h));
            else if (hasFuel)
                torque = ReverseTorque * tyre * clampValue(1.0 + spin / maxReverseSpin, 0.0, 1.0);
        }

        wheel.angularVelocity += torque * wheel.inverseInertia * h;
        // The body tips back (or forward) as much as the jeep's would, however
        // big the tyres.
        m_chassis.angularVelocity -= torque / tyre * m_chassis.inverseInertia * h;
        wheel.angularVelocity *= 1.0 - RollingResistance * h;
    }

    if (m_wheelContacts == 0) {
        m_chassis.angularVelocity += throttle * AirControl * h;
        m_chassis.angularVelocity *= 1.0 - 0.3 * h;
    }
    m_chassis.angularVelocity = clampValue(m_chassis.angularVelocity, -MaxChassisSpin, MaxChassisSpin);

    for (RigidBody *body : bodies) {
        body->position += body->velocity * h;
        body->angle += body->angularVelocity * h;
    }

    // 2. Suspension
    for (int i = 0; i < 2; ++i) {
        RigidBody &wheel = m_wheels[i];
        const QPointF mount = chassisLocal(i == 0 ? -m_shape.wheelOffset : m_shape.wheelOffset, WheelLocalY);

        const auto extension = [&](QPointF *up, QPointF *side) {
            *up = rotatePoint(QPointF(0.0, 1.0), m_chassis.angle);
            *side = rotatePoint(QPointF(1.0, 0.0), m_chassis.angle);
            const QPointF anchor = m_chassis.position + rotatePoint(mount, m_chassis.angle);
            return wheel.position - anchor;
        };

        QPointF up;
        QPointF side;
        QPointF offset = extension(&up, &side);
        applyCorrection(wheel, &m_chassis, QPointF(), wheel.position - m_chassis.position,
                        -side * QPointF::dotProduct(offset, side), 0.0, h);

        offset = extension(&up, &side);
        const double travel = -QPointF::dotProduct(offset, up);
        if (travel > SuspensionMaxExtension || travel < SuspensionMinExtension) {
            const double limit = clampValue(travel, SuspensionMinExtension, SuspensionMaxExtension);
            applyCorrection(wheel, &m_chassis, QPointF(), wheel.position - m_chassis.position,
                            up * (travel - limit), 0.0, h);
        }

        offset = extension(&up, &side);
        const double stretch = -QPointF::dotProduct(offset, up) - SuspensionSag;
        applyCorrection(wheel, &m_chassis, QPointF(), wheel.position - m_chassis.position,
                        up * stretch, 1.0 / (SuspensionStiffness * springScale), h);
    }

    // 3. Ground contacts with static friction
    QVarLengthArray<Contact, 24> contacts;
    // Pushes body out along normal by up to depth. With a bridge contact, the
    // push is shared with the deck by mass, and the deck is pushed the other way.
    const auto resolve = [&](RigidBody &body, const QPointF &center, double radius, const QPointF &normal,
                             double depth, const Terrain::BridgeSet::Contact *deck,
                             double staticFriction, double dynamicFriction) {
        const QPointF arm = center - body.position - normal * radius;
        const double normalSpeed = QPointF::dotProduct(pointVelocity(body, arm), normal);
        const double correction =
            std::min(depth, std::max(0.0, (MaxPushOutSpeed - normalSpeed) * h));
        double normalLambda = 0.0;
        if (deck) {
            normalLambda = applyCorrectionAgainst(body, arm, normal * correction, bridges->inverseMassAt(*deck));
            bridges->push(*deck, -normal * normalLambda);
        } else {
            normalLambda = applyCorrection(body, nullptr, arm, QPointF(), normal * correction, 0.0, h);
        }

        const QPointF localArm = rotatePoint(arm, -body.angle);
        const QPointF before = body.previousPosition + rotatePoint(localArm, body.previousAngle);
        const QPointF now = body.position + arm;
        const QPointF slip = now - before;
        const QPointF tangentialSlip = slip - normal * QPointF::dotProduct(slip, normal);
        const double slipLength = length(tangentialSlip);
        bool stuck = false;
        if (slipLength > 1e-9) {
            const double tangentialLambda =
                slipLength / generalizedInverseMass(body, arm, tangentialSlip / slipLength);
            if (tangentialLambda < staticFriction * normalLambda) {
                applyCorrection(body, nullptr, arm, QPointF(), -tangentialSlip, 0.0, h);
                stuck = true;
            }
        }

        contacts.append({&body, arm, normal, normalLambda, dynamicFriction, stuck});
    };

    // A circle may touch the ground, a bridge deck, or both (at the cliff edge).
    // Once the car is caught in quicksand, the patch's surface no longer
    // holds it up.
    const auto collide = [&](RigidBody &body, const QPointF &center, double radius,
                             double staticFriction, double dynamicFriction) {
        bool touched = false;
        QPointF normal;
        double depth = 0.0;
        // Where a frozen lake's ice is broken, the ground is the lake's bed:
        // a car there falls into the water and comes to rest on the bottom.
        const bool sinkingThrough = m_caught && center.x() > m_trapStart && center.x() < m_trapEnd;
        const bool intoQuicksand = sinkingThrough && m_trap == Trap::Quicksand;
        double openFrom = m_holeOpen ? m_holeFrom : 0.0;
        double openTo = m_holeOpen ? m_holeTo : 0.0;
        if (m_caught && m_trap == Trap::Ice) {
            openFrom = std::min(openFrom, m_trapStart);
            openTo = std::max(openTo, m_trapEnd);
        }
        if (!intoQuicksand && terrain.findTerrainContact(center, radius, &normal, &depth, openFrom, openTo)) {
            resolve(body, center, radius, normal, depth, nullptr, staticFriction, dynamicFriction);
            touched = true;
        }
        Terrain::BridgeSet::Contact deck;
        if (bridges && bridges->findContact(center, radius, &deck)) {
            resolve(body, center, radius, deck.normal, deck.depth, &deck, staticFriction, dynamicFriction);
            touched = true;
        }
        return touched;
    };

    // Tyre grip depends on the map's surface (better in mud, worse on ice).
    // A tyre sunk into sand collides with a smaller circle, so it sits lower,
    // partly buried.
    m_wheelContacts = 0;
    bool wheelTouching[2] = {false, false};
    for (int i = 0; i < 2; ++i) {
        RigidBody &wheel = m_wheels[i];
        wheelTouching[i] = collide(wheel, wheel.position, m_shape.wheelRadius - std::max(m_sink[i], m_quicksandSink[i]),
                                   TyreStaticFriction * surface.tyreGrip, TyreDynamicFriction * surface.tyreGrip);
        if (wheelTouching[i])
            ++m_wheelContacts;
    }
    bool bodyTouching = false;
    double bodyTouchX = m_chassis.position.x();
    for (const BodyCollider &collider : m_shape.colliders) {
        const QPointF center =
            m_chassis.position + rotatePoint(chassisLocal(collider.x, collider.y), m_chassis.angle);
        if (collide(m_chassis, center, collider.radius, BodyStaticFriction, BodyDynamicFriction)) {
            m_bodyContact = true;
            if (!bodyTouching)
                bodyTouchX = center.x();
            bodyTouching = true;
            if (collider.head)
                m_headHit = true;
        }
    }

    // Landings. A tyre or the body coming down onto the ground after a jump
    // (clear of it for at least JumpAirTime) is a landing, as hard as it was
    // falling. On a frozen lake (Arctic Elegance) landing as hard as a fall
    // from IceBreakFall breaks the ice, and the car falls through into the
    // water. Driving onto and across the ice, a tyre skipping for a moment
    // where a slope meets it, or small hops, leave it whole.
    {
        constexpr double JumpAirTime = 0.25;
        const double iceBreakSpeed = std::sqrt(2.0 * Gravity * gravityScale * IceBreakFall);
        const bool touching[3] = {wheelTouching[0], wheelTouching[1], bodyTouching};
        const double where[3] = {m_wheels[0].position.x(), m_wheels[1].position.x(), bodyTouchX};
        for (int k = 0; k < 3; ++k) {
            const bool jumped = m_airTime[k] >= JumpAirTime;
            m_airTime[k] = touching[k] ? 0.0 : m_airTime[k] + h;
            if (touching[k] && !m_wasTouching[k] && jumped) {
                const double impact = std::max(0.0, fallSpeed[k]);
                m_lastLanding = impact;
                if (!m_caught && !m_holeOpen && impact > iceBreakSpeed) {
                    // The ice gives way around where it was hit: a hole
                    // IceHoleHalfWidth either side, within the lake.
                    if (const Terrain::TerrainGap *lake = terrain.iceAt(where[k])) {
                        m_holeOpen = true;
                        m_holeTime = 0.0;
                        m_breakX = where[k];
                        m_holeFrom = std::max(lake->start, where[k] - IceHoleHalfWidth);
                        m_holeTo = std::min(lake->end, where[k] + IceHoleHalfWidth);
                    }
                }
            }
            m_wasTouching[k] = touching[k];
        }
    }

    // 4. Derive velocities from the corrected positions.
    for (RigidBody *body : bodies) {
        body->velocity = (body->position - body->previousPosition) / h;
        body->angularVelocity = (body->angle - body->previousAngle) / h;
    }

    // Quicksand once caught, or the water in a hole in a frozen lake's ice.
    // The part of each body below the surface (wheels by their tyre, the
    // chassis by a rough 0.75 m circle) is dragged and partly held up. There
    // is no grip in it, so the engine only churns it.
    if (m_holeOpen)
        m_holeTime += h;
    for (RigidBody *body : bodies) {
        const double bx = body->position.x();
        const bool inTrap = m_caught && bx > m_trapStart && bx < m_trapEnd;
        const bool inHole = m_holeOpen && bx > m_holeFrom && bx < m_holeTo;
        if (!inTrap && !inHole)
            continue;
        const double radius = body == &m_chassis ? 60.0 : m_shape.wheelRadius;
        const double level = terrain.surfaceHeight(body->position.x());
        const double under = clampValue((level - (body->position.y() - radius)) / (2.0 * radius), 0.0, 1.0);
        if (under <= 0.0)
            continue;
        body->velocity.ry() += Gravity * gravityScale * QuicksandBuoyancy * under * h;
        const double keep = std::max(0.0, 1.0 - QuicksandDrag * under * h);
        body->velocity *= keep;
        body->angularVelocity *= keep;
    }

    // A car that has dropped into the water in a hole in the ice (its body
    // well below where it rides on the ice), or has been down in the hole
    // for a few seconds, has fallen in and is caught: it sinks to the bottom.
    if (m_holeOpen && !m_caught) {
        const double cx = m_chassis.position.x();
        const bool inHole = cx > m_holeFrom && cx < m_holeTo
                            && m_chassis.position.y() < terrain.surfaceHeight(cx) + 50.0;
        m_inHoleTime = inHole ? m_inHoleTime + h : 0.0;
        if (inHole && (m_chassis.position.y() < terrain.surfaceHeight(cx) + 20.0 || m_inHoleTime > 3.0))
            catchIn(Trap::Ice, m_holeFrom, m_holeTo);
    }

    // Sand and mud. A tyre on sand sinks towards a depth set by how slowly it
    // is going (none at sinkSpeed or faster, sinkMax when stopped). A tyre in
    // a mud patch always sinks some way, deeper the slower it goes (from 55%
    // of mudSinkMax at sinkSpeed or faster, to all of it when stopped, scaled
    // by how deep into the patch it is). Either way it comes back up quickly
    // once it speeds up or leaves the ground or the mud. A sunk tyre, or one
    // in a mud patch, is dragged: both its travel and its spin lose a share of
    // their speed every second.
    const bool sinking = surface.sand || surface.mudSinkMax > 0.0;
    for (int i = 0; i < 2; ++i) {
        RigidBody &wheel = m_wheels[i];
        if (sinking) {
            // "On the ground" is judged with the tyre's full size plus a little,
            // not the shrunken collision circle: a tyre that has sunk in is
            // still on the ground, even though its smaller circle sits clear.
            QPointF unusedNormal;
            double unusedDepth = 0.0;
            const bool onGround = wheelTouching[i]
                                  || terrain.findTerrainContact(wheel.position, m_shape.wheelRadius + 2.0,
                                                                &unusedNormal, &unusedDepth);
            wheelTouching[i] = onGround;
            const double slowness = clampValue(1.0 - length(wheel.velocity) / surface.sinkSpeed, 0.0, 1.0);
            double target = 0.0;
            // Not on a quicksand patch, which has its own, deeper sinking (below).
            if (onGround && surface.sand && !terrain.quicksandAt(wheel.position.x()))
                target = surface.sinkMax * slowness;
            if (onGround && surface.mudSinkMax > 0.0)
                target = std::max(target, surface.mudSinkMax * terrain.mudAt(wheel.position.x())
                                              * (0.55 + 0.45 * slowness));
            m_sink[i] = m_sink[i] < target ? std::min(target, m_sink[i] + surface.sinkRate * h)
                                           : std::max(target, m_sink[i] - surface.riseRate * h);
        }

        // A quicksand patch looks like the rest of the ground. A tyre on it
        // going slower than QuicksandSafeSpeed sinks straight in; one in the
        // air above it does not touch it. Off the patch, or fast enough, it
        // comes back up. A tyre sunk to QuicksandCatchDepth catches the car.
        if (!m_caught) {
            const double speed = length(wheel.velocity);
            QPointF unusedNormal;
            double unusedDepth = 0.0;
            const Terrain::TerrainGap *patch = terrain.quicksandAt(wheel.position.x());
            const bool onPatch = patch && terrain.findTerrainContact(wheel.position, m_shape.wheelRadius + 2.0,
                                                                     &unusedNormal, &unusedDepth);
            if (onPatch && speed < QuicksandSafeSpeed)
                m_quicksandSink[i] += QuicksandSinkRate * h;
            else
                m_quicksandSink[i] = std::max(0.0, m_quicksandSink[i] - QuicksandRiseRate * h);
            if (onPatch && m_quicksandSink[i] >= QuicksandCatchDepth)
                catchIn(Trap::Quicksand, patch->start, patch->end);
        }

        double drag = 0.0;
        if (wheelTouching[i] && m_quicksandSink[i] > 0.0)
            drag += QuicksandSinkDrag * m_quicksandSink[i] / QuicksandCatchDepth;
        if (wheelTouching[i]) {
            const double deepest = surface.sand ? surface.sinkMax : surface.mudSinkMax;
            if (deepest > 0.0)
                drag += surface.sinkDrag * m_sink[i] / deepest;
            if (surface.mudDrag > 0.0)
                drag += surface.mudDrag * terrain.mudAt(wheel.position.x());
        }
        if (drag > 0.0) {
            const double keep = std::max(0.0, 1.0 - drag * h);
            wheel.velocity *= keep;
            wheel.angularVelocity *= keep;
        }
    }
    // A tyre sunk into sand or mud still counts as on the ground (for air
    // control, flipping and running out of fuel).
    if (sinking)
        m_wheelContacts = (wheelTouching[0] ? 1 : 0) + (wheelTouching[1] ? 1 : 0);

    // 5. Velocity-level effects
    for (int i = 0; i < 2; ++i) {
        RigidBody &wheel = m_wheels[i];
        const QPointF up = rotatePoint(QPointF(0.0, 1.0), m_chassis.angle);
        const QPointF arm = wheel.position - m_chassis.position;
        const double relative =
            QPointF::dotProduct(wheel.velocity - pointVelocity(m_chassis, arm), up);
        const double weight =
            generalizedInverseMass(wheel, QPointF(), up) + generalizedInverseMass(m_chassis, arm, up);
        const double impulse = -relative * std::min(SuspensionDamping * std::sqrt(springScale) * h, 1.0 / weight);
        applyImpulse(wheel, QPointF(), up * impulse);
        applyImpulse(m_chassis, arm, -up * impulse);
    }

    for (const Contact &contact : contacts) {
        if (contact.stuck)
            continue;
        const QPointF velocity = pointVelocity(*contact.body, contact.arm);
        const QPointF tangential =
            velocity - contact.normal * QPointF::dotProduct(velocity, contact.normal);
        const double speed = length(tangential);
        if (speed < 1e-9)
            continue;
        const QPointF direction = tangential / speed;
        const double normalForce = contact.normalLambda / (h * h);
        const double weight = generalizedInverseMass(*contact.body, contact.arm, direction);
        const double impulse = std::min(h * contact.dynamicFriction * normalForce, speed / weight);
        applyImpulse(*contact.body, contact.arm, -direction * impulse);
    }

    // Soft ground holds the car back in proportion to its speed (Beachday's
    // sand), less while boosting. Only on the ground: in the air it flies free.
    const double groundDrag = boost && throttle > 0.0 ? surface.boostGroundDrag : surface.groundDrag;
    if (groundDrag > 0.0 && m_wheelContacts > 0) {
        const double keep = std::max(0.0, 1.0 - groundDrag * h);
        for (RigidBody *body : bodies)
            body->velocity *= keep;
    }

    // Mud holds back the whole car too, as much as its tyres on the ground
    // are in it (half for one tyre deep in mud, all for both).
    if (surface.mudCarDrag > 0.0) {
        double mud = 0.0;
        for (int i = 0; i < 2; ++i) {
            if (wheelTouching[i])
                mud += 0.5 * terrain.mudAt(m_wheels[i].position.x());
        }
        if (mud > 0.0) {
            const double keep = std::max(0.0, 1.0 - surface.mudCarDrag * mud * h);
            for (RigidBody *body : bodies)
                body->velocity *= keep;
        }
    }
}

} // namespace Vehicle
