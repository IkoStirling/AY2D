#pragma once

#include <AY2D/SpriteClip2D.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ayt::ay2d {

/// Presentation facing, independent of physics and gameplay action rules.
enum class SpriteFacing2D : std::uint8_t {
    Any, North, NorthEast, East, SouthEast,
    South, SouthWest, West, NorthWest
};

struct SpriteClipRoute2D {
    std::string action;
    SpriteFacing2D facing = SpriteFacing2D::Any;
    std::string clipName;
    bool mirrorX = false;
};

struct SpriteClipChoice2D {
    /// Borrows the map's route storage; invalid after map replacement.
    std::string_view clipName;
    bool mirrorX = false;
};

/// Maps game-owned action keys and facing to authored clip names. Routes are
/// explicit: no direction or mirror is inferred from naming conventions.
/// One Any route per action may handle directions without an exact route.
/// Configuration validates every referenced clip and commits atomically.
class SpriteClipMap2D {
public:
    [[nodiscard]] bool configure(const SpriteClipSet2D& set,
                                 std::vector<SpriteClipRoute2D> routes,
                                 std::string* error = nullptr);
    [[nodiscard]] bool resolve(std::string_view action,
                               SpriteFacing2D facing,
                               SpriteClipChoice2D& out) const noexcept;
    [[nodiscard]] std::size_t size() const noexcept { return routes_.size(); }
    /// Compare normalized action/facing/clip/mirror routes, independent of
    /// authoring order. Useful when swapping artwork without gameplay changes.
    [[nodiscard]] bool sameRoutes(const SpriteClipMap2D& other) const noexcept;

private:
    std::vector<SpriteClipRoute2D> routes_;
};

} // namespace ayt::ay2d
