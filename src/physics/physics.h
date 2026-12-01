#pragma once

#include <QPointF>
#include <array>
#include <vector>

namespace Physics {

// Physics constants
constexpr double Pi = 3.14159265358979323846;
constexpr double WheelRadius = 40.0;

// Car artwork geometry
constexpr double BodyWheelReferenceRadius = 180.0;
constexpr double CarSpriteScale = WheelRadius / BodyWheelReferenceRadius;
constexpr double RearWheelSourceX = 395.0;
constexpr double FrontWheelSourceX = 1345.0;
constexpr double WheelSourceY = 830.0;
constexpr double WheelSpriteTargetRadius = WheelRadius * 1254.0 / 1076.0;
constexpr double WheelOffset = (FrontWheelSourceX - RearWheelSourceX) * 0.5 * CarSpriteScale;
constexpr double WheelLocalY = -43.0;
constexpr double CarSourceCenterX = (RearWheelSourceX + FrontWheelSourceX) * 0.5;

// Vehicle physics parameters
constexpr double PixelsPerMetre = 80.0;
// Real gravity, 9.81 m/s^2. At this game's scale (big jumps, a car doing
// 15-18 m/s) it leaves the car hanging in the air far too long, so the four
// Earth maps use EarthGravity times it (SurfaceModel::gravityScale). The
// moon keeps half the real figure.
constexpr double Gravity = 9.81 * PixelsPerMetre;
constexpr double EarthGravity = 1.6;
// Inside one of the moon's gravity wells (TerrainManager::gravityWellAt)
// gravity rises to twice the real figure, four times the moon's.
constexpr double GravityWellScale = 2.0;
constexpr int PhysicsSubsteps = 16;
constexpr double ChassisMass = 1.0;
constexpr double ChassisInertia = ChassisMass * 70.0 * 70.0;
constexpr double WheelMass = 0.15;
constexpr double WheelInertia = 0.5 * WheelMass * WheelRadius * WheelRadius;
constexpr double CenterOfMassY = -28.0;
constexpr double SuspensionSag = 10.0;
constexpr double SuspensionStiffness = ChassisMass * Gravity * 0.5 / SuspensionSag;
constexpr double SuspensionDamping = 4.5;
constexpr double SuspensionMinExtension = -14.0;
constexpr double SuspensionMaxExtension = 20.0;

constexpr double DriveTorque = 26000.0;
constexpr double BoostDriveTorque = 34000.0;
constexpr double MaxWheelSpin = 30.0;   // 15 m/s
constexpr double BoostWheelSpin = 36.0; // 18 m/s
constexpr double ReverseTorque = 12000.0;
constexpr double MaxReverseSpin = 9.0;
constexpr double BrakeTorque = 32000.0;
constexpr double RollingResistance = 0.35;
constexpr double AirControl = 3.6;
constexpr double MaxChassisSpin = 7.0;
constexpr double MaxPushOutSpeed = 150.0;

constexpr double FlippedAngle = 1.75;
constexpr double OnSideAngle = 1.2;
constexpr double FlipGraceTime = 0.4;

// Quicksand (Beachday's hidden patches). A tyre on a patch slower than
// QuicksandSafeSpeed (20 km/h) sinks straight in; only a faster one, or one
// in the air above it, gets across. On Beachday's sand plain gas tops out
// below that (SurfaceModel::groundDrag), so it takes boost to get over a
// patch. Once a tyre is QuicksandCatchDepth deep the car is caught:
// it falls through the patch's surface, and below it is dragged hard and held
// up by less than its weight, so it slowly sinks and cannot drive out.
constexpr double QuicksandSafeSpeed = 20.0 / 3.6 * PixelsPerMetre;
constexpr double QuicksandSinkRate = 160.0;   // px/s, so caught in about 0.15 s
constexpr double QuicksandRiseRate = 40.0;    // px/s for a tyre off the patch or going fast
constexpr double QuicksandCatchDepth = 26.0;  // px, about two thirds of the tyre's radius
constexpr double QuicksandSinkDrag = 4.0;     // per second, on a tyre about to be caught
constexpr double QuicksandDrag = 7.0;         // share of speed lost per second, fully under
constexpr double QuicksandBuoyancy = 0.82;    // share of gravity held up, fully under
constexpr double QuicksandSinkTime = 2.6;     // seconds from being caught to the end of the run

// Frozen lakes (Arctic Elegance): a tyre or the body landing on the ice from
// a fall of more than this (px) breaks it.
constexpr double IceBreakFall = 2.8 * PixelsPerMetre;
// The hole that opens: this far either side of where the ice was hit.
constexpr double IceHoleHalfWidth = 3.5 * PixelsPerMetre;

// Beach tyres (bought in the garage): wide, soft tyres that float on sand.
// On a sandy map they sink this share as deep, and the sand holds the car
// back this share as hard, as plain tyres. (Quicksand still catches them.)
constexpr double BeachTyreSink = 0.35;
constexpr double BeachTyreDrag = 0.3;

constexpr double TyreStaticFriction = 1.8;
constexpr double TyreDynamicFriction = 1.5;
constexpr double BodyStaticFriction = 0.6;
constexpr double BodyDynamicFriction = 0.45;

// How a map's ground behaves under the tyres. The default is grassland.
struct SurfaceModel {
    double gravityScale = EarthGravity;  // times real gravity; the moon's is 0.5
    double driveScale = 1.0;    // multiplies engine torque; eased off in low gravity, where
                                // full torque would lift the nose and flip the car
    double tyreGrip = 1.0;      // multiplies the tyres' static and dynamic friction

    // Sand: a slow tyre sinks in and drags; a fast one rides on top.
    bool sand = false;
    double sinkMax = 0.0;       // deepest a tyre can sink (px)
    double sinkSpeed = 0.0;     // at or above this speed (px/s) a tyre does not sink
    double sinkRate = 0.0;      // how fast a slow tyre sinks (px/s)
    double riseRate = 0.0;      // how fast a fast or airborne tyre comes back up (px/s)
    double sinkDrag = 0.0;      // drag on a fully sunk tyre, per second

    // Mud: patches along the course (TerrainManager::mudAt) that drag the tyres.
    double mudDrag = 0.0;       // per second, at full patch strength
    // A tyre in mud also sinks in, using sinkSpeed, sinkRate, riseRate and
    // sinkDrag above: always some way, deeper the slower it goes, up to this
    // in the middle of a patch (px). Unlike quicksand it never traps the car,
    // and the tyre comes back up once out of the mud.
    double mudSinkMax = 0.0;
    // Mud holds back the whole car, not just its tyres: on the ground it loses
    // this share of its speed every second with both tyres deep in mud.
    double mudCarDrag = 0.0;
    // Boosting with a tyre in mud burns this many times the usual boost fuel.
    double mudBoostFuel = 1.0;

    // Resistance of soft ground: on the ground, the car loses this share of
    // its speed every second, so the faster it goes the harder the ground
    // holds it back. Boosting spins the tyres up to skim the surface, so less
    // is lost. Beachday: on plain gas the car gathers speed slowly and levels
    // off below 20 km/h; it takes boost to go faster.
    double groundDrag = 0.0;       // per second, on the gas or coasting
    double boostGroundDrag = 0.0;  // per second, while boosting
};

// Rigid body state
struct RigidBody {
    QPointF position;
    QPointF velocity;
    double angle = 0.0;
    double angularVelocity = 0.0;
    double inverseMass = 0.0;
    double inverseInertia = 0.0;
    QPointF previousPosition;
    double previousAngle = 0.0;
};

// Body collider definition for vehicle chassis artwork
struct BodyCollider {
    double x;
    double y;
    double radius;
    bool head;
};

extern const std::array<BodyCollider, 8> ChassisColliders;

// A car's physical shape, which can differ between the garage's cars: the
// wheels' distance either side of the chassis centre, the circles that make
// up the body (one or more marked as the driver's head), the tyres' radius,
// and how fast it can go (times the jeep's). Mass and suspension are the
// same for every car. The engine is scaled to the tyres (see
// VehicleEntity::stepPhysics), so bigger tyres alone do not change how hard
// a car pulls or how fast it goes.
struct CarShape {
    double wheelOffset = 0.0;
    std::vector<BodyCollider> colliders;
    double wheelRadius = WheelRadius;
    double topSpeed = 1.0;
};
// The jeep's: WheelOffset and ChassisColliders.
const CarShape &jeepShape();

// Vector and rigid body math helpers
double clampValue(double value, double minimum, double maximum);
QPointF rotatePoint(const QPointF &point, double angle);
double cross(const QPointF &a, const QPointF &b);
double length(const QPointF &v);
QPointF pointVelocity(const RigidBody &body, const QPointF &arm);
double generalizedInverseMass(const RigidBody &body, const QPointF &arm, const QPointF &direction);
double applyCorrection(RigidBody &a, RigidBody *b, const QPointF &armA, const QPointF &armB,
                       const QPointF &delta, double compliance, double h);
// Like applyCorrection against a second object that is not a RigidBody (such
// as a point on a bridge deck), given how easily that object moves along
// delta. Moves only body; returns lambda so the caller can move the other
// object by -delta direction * lambda times its own inverse mass.
double applyCorrectionAgainst(RigidBody &body, const QPointF &arm, const QPointF &delta,
                              double otherInverseMass);
void applyImpulse(RigidBody &body, const QPointF &arm, const QPointF &impulse);
QPointF chassisLocal(double x, double y);

} // namespace Physics
