#pragma once

#include "../physics/physics.h"
#include <array>

namespace Terrain {
class TerrainManager;
class BridgeSet;
}

namespace Vehicle {

class VehicleEntity {
public:
    VehicleEntity() = default;

    // The car's shape (wheelbase and body); takes effect at the next reset.
    void setShape(const Physics::CarShape &shape) { m_shape = shape; }
    // Beach tyres float on sand (see Physics::BeachTyreSink).
    void setBeachTyres(bool fitted) { m_beachTyres = fitted; }
    [[nodiscard]] bool beachTyres() const { return m_beachTyres; }
    [[nodiscard]] const Physics::CarShape &shape() const { return m_shape; }
    // Where the driver's head is, in the car's own frame (see chassisLocal).
    [[nodiscard]] QPointF headLocal() const;

    void reset(double spawnX, double surfaceHeightAtSpawn);
    // bridges may be null. When given, the wheels and body also rest on the
    // bridge decks and push them down.
    void stepPhysics(double h, double throttle, bool boost, const Terrain::TerrainManager &terrain,
                     Terrain::BridgeSet *bridges = nullptr);

    [[nodiscard]] const Physics::RigidBody &chassis() const { return m_chassis; }
    [[nodiscard]] Physics::RigidBody &chassis() { return m_chassis; }
    [[nodiscard]] const std::array<Physics::RigidBody, 2> &wheels() const { return m_wheels; }
    [[nodiscard]] std::array<Physics::RigidBody, 2> &wheels() { return m_wheels; }

    [[nodiscard]] int wheelContacts() const { return m_wheelContacts; }
    [[nodiscard]] bool headHit() const { return m_headHit; }
    [[nodiscard]] bool bodyContact() const { return m_bodyContact; }
    [[nodiscard]] double flipTimer() const { return m_flipTimer; }
    [[nodiscard]] double fuel() const { return m_fuel; }
    // How deep each tyre has sunk into sand or mud, in pixels (0 on firm ground).
    [[nodiscard]] const std::array<double, 2> &sink() const { return m_sink; }
    // How deep each tyre has sunk into a quicksand patch, in pixels, and
    // whether the car has been caught (it then sinks through the patch).
    [[nodiscard]] const std::array<double, 2> &quicksandSink() const { return m_quicksandSink; }
    [[nodiscard]] bool caughtInQuicksand() const { return m_caught && m_trap == Trap::Quicksand; }
    // Caught and sinking: in quicksand, or through the ice of a frozen lake
    // (Arctic Elegance) after landing on it too hard.
    enum class Trap { None, Quicksand, Ice };
    [[nodiscard]] bool caught() const { return m_caught; }
    [[nodiscard]] Trap trap() const { return m_trap; }
    // The quicksand patch or frozen lake that caught the car (world x).
    [[nodiscard]] double trapFrom() const { return m_trapFrom; }
    [[nodiscard]] double trapTo() const { return m_trapTo; }
    // A hole broken in a frozen lake's ice by a hard landing: whether there
    // is one, where the ice was hit and the hole's ends (world x), and how
    // long ago it broke. The car only falls in if its body goes under the
    // water in the hole; one that bounces clear is free, but the hole stays.
    [[nodiscard]] bool iceBroken() const { return m_holeOpen; }
    [[nodiscard]] double breakX() const { return m_breakX; }
    [[nodiscard]] double holeFrom() const { return m_holeFrom; }
    [[nodiscard]] double holeTo() const { return m_holeTo; }
    [[nodiscard]] double holeTime() const { return m_holeTime; }
    // How fast (px/s, downwards) a tyre or the body last came down onto the
    // ground after being clear of it.
    [[nodiscard]] double lastLanding() const { return m_lastLanding; }

    void setHeadHit(bool hit) { m_headHit = hit; }
    void setBodyContact(bool contact) { m_bodyContact = contact; }
    void setFlipTimer(double timer) { m_flipTimer = timer; }
    void setFuel(double fuel) { m_fuel = fuel; }
    void consumeFuel(double amount) { m_fuel = std::max(0.0, m_fuel - amount); }

private:
    Physics::CarShape m_shape = Physics::jeepShape();
    bool m_beachTyres = false;
    Physics::RigidBody m_chassis;
    std::array<Physics::RigidBody, 2> m_wheels;
    int m_wheelContacts = 0;
    bool m_headHit = false;
    bool m_bodyContact = false;
    double m_flipTimer = 0.0;
    double m_fuel = 100.0;
    std::array<double, 2> m_sink{};
    std::array<double, 2> m_quicksandSink{};
    bool m_caught = false;
    double m_trapStart = 0.0;  // once caught: where the car sinks through the ground
    double m_trapEnd = 0.0;
    Trap m_trap = Trap::None;
    double m_trapFrom = 0.0;
    double m_trapTo = 0.0;
    double m_breakX = 0.0;
    bool m_holeOpen = false;
    double m_holeFrom = 0.0;
    double m_holeTo = 0.0;
    double m_holeTime = 0.0;
    double m_inHoleTime = 0.0;  // how long the car has been down in the hole
    std::array<bool, 3> m_wasTouching{};  // last step: rear tyre, front tyre, body
    std::array<double, 3> m_airTime{};    // how long each has been clear of the ground
    double m_lastLanding = 0.0;

    // Sink through the ground from `from` to `to`, widened to take in all
    // of the car.
    void catchIn(Trap trap, double from, double to);
};

} // namespace Vehicle
