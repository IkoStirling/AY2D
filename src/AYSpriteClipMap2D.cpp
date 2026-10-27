#include <AY2D/SpriteClipMap2D.h>

#include <algorithm>
#include <utility>

namespace ayt::ay2d {
namespace {
constexpr std::size_t kMaxRoutes = 512;

bool validFacing(SpriteFacing2D facing) noexcept {
    return facing <= SpriteFacing2D::NorthWest;
}

struct Key {
    std::string_view action;
    SpriteFacing2D facing;
};

bool before(const SpriteClipRoute2D& left, const Key& right) noexcept {
    const std::string_view action(left.action);
    if (action != right.action) return action < right.action;
    return left.facing < right.facing;
}
} // namespace

bool SpriteClipMap2D::configure(const SpriteClipSet2D& set,
                                std::vector<SpriteClipRoute2D> routes,
                                std::string* error) {
    if (routes.empty() || routes.size() > kMaxRoutes || !set.validate()) {
        if (error) *error = "Valid clips and 1..512 routes required";
        return false;
    }
    for (const auto& route : routes) {
        if (route.action.empty() || route.action.size() > 96 ||
            route.clipName.empty() || !validFacing(route.facing) ||
            !set.find(route.clipName)) {
            if (error) *error = "Invalid action, facing, or missing clip";
            return false;
        }
    }
    std::sort(routes.begin(), routes.end(),
              [](const SpriteClipRoute2D& left,
                 const SpriteClipRoute2D& right) {
                  return before(left, {right.action, right.facing});
              });
    for (std::size_t i = 1; i < routes.size(); ++i) {
        if (routes[i - 1].action == routes[i].action &&
            routes[i - 1].facing == routes[i].facing) {
            if (error) *error = "Duplicate action and facing route";
            return false;
        }
    }
    routes_.swap(routes);
    if (error) error->clear();
    return true;
}

bool SpriteClipMap2D::resolve(std::string_view action,
                              SpriteFacing2D facing,
                              SpriteClipChoice2D& out) const noexcept {
    if (action.empty() || !validFacing(facing)) return false;
    const auto find = [&](SpriteFacing2D wanted) {
        const Key key{action, wanted};
        const auto it = std::lower_bound(routes_.begin(), routes_.end(),
                                        key, before);
        return it != routes_.end() && it->action == action &&
            it->facing == wanted ? it : routes_.end();
    };
    auto it = find(facing);
    if (it == routes_.end() && facing != SpriteFacing2D::Any)
        it = find(SpriteFacing2D::Any);
    if (it == routes_.end()) return false;
    out = {it->clipName, it->mirrorX};
    return true;
}

bool SpriteClipMap2D::sameRoutes(const SpriteClipMap2D& other) const noexcept {
    if (routes_.size() != other.routes_.size()) return false;
    for (std::size_t i = 0; i < routes_.size(); ++i) {
        const auto& left = routes_[i];
        const auto& right = other.routes_[i];
        if (left.action != right.action || left.facing != right.facing ||
            left.clipName != right.clipName || left.mirrorX != right.mirrorX)
            return false;
    }
    return true;
}

} // namespace ayt::ay2d
