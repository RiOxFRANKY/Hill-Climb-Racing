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
    [[nodiscard]] bool caughtInQuicksand() const { return m_caught; }

    void setHeadHit(bool hit) { m_headHit = hit; }
    void setBodyContact(bool contact) { m_bodyContact = contact; }
    void setFlipTimer(double timer) { m_flipTimer = timer; }
    void setFuel(double fuel) { m_fuel = fuel; }
    void consumeFuel(double amount) { m_fuel = std::max(0.0, m_fuel - amount); }

private:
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
};

} // namespace Vehicle
