#pragma once
// AY2D/DeterministicGrid2D.h — Phase 7 fixed-point AABB/grid backend.

#include "AY2D/TileCollision.h"
#include "AYMath/Fixed.h"

#include <cstdint>

namespace ayt::ay2d {

enum class Simulation2DMode : uint8_t {
    Presentation = 0,
    ServerAuthoritative,
    Lockstep,
    BitExactReplay,
};

enum class PhysicsBackend2DChoice : uint8_t {
    Box2DPresent = 0,
    DeterministicGridSim,
};

[[nodiscard]] constexpr PhysicsBackend2DChoice selectPhysicsBackend2D(
    Simulation2DMode mode) noexcept {
    return (mode == Simulation2DMode::Lockstep
            || mode == Simulation2DMode::BitExactReplay)
        ? PhysicsBackend2DChoice::DeterministicGridSim
        : PhysicsBackend2DChoice::Box2DPresent;
}

struct FixedAabbMoveResult {
    ayt::math::FixedVec2 position{};
    ayt::math::FixedVec2 appliedDelta{};
    bool hitX = false;
    bool hitY = false;
    bool valid = true;
};

// Deterministic collision MVP: axis-separated sweep of an AABB against Solid
// grid cells. OneWay, slopes, impulses, rotation and dynamic-vs-dynamic bodies
// stay on the Present Box2D path until separately specified for Sim.
class DeterministicGrid2D {
public:
    DeterministicGrid2D(const ITileCollisionQuery& query,
                        ayt::math::FixedVec2 cellOrigin,
                        ayt::math::FixedVec2 cellSize) noexcept;

    [[nodiscard]] bool isValid() const noexcept { return _valid; }

    /// A zero perpendicular half-extent samples the cell containing the fixed coordinate.
    [[nodiscard]] FixedAabbMoveResult moveAabb(
        ayt::math::FixedVec2 position,
        ayt::math::FixedVec2 halfExtents,
        ayt::math::FixedVec2 delta) const noexcept;

private:
    [[nodiscard]] bool blocks(int64_t x, int64_t y) const noexcept;

    const ITileCollisionQuery* _query = nullptr;
    ayt::math::FixedVec2 _cellOrigin{};
    ayt::math::FixedVec2 _cellSize{};
    bool _valid = false;
};

} // namespace ayt::ay2d
