#include "AY2D/FacilityMatterExchange2D.h"

#include <algorithm>
#include <limits>
#include <map>
#include <new>
#include <set>
#include <tuple>

namespace ayt::ay2d {
namespace {
bool lessChunk(ChunkCoord a, ChunkCoord b) noexcept {
    return a.y == b.y ? a.x < b.x : a.y < b.y;
}
bool sameChunk(ChunkCoord a, ChunkCoord b) noexcept {
    return a.x == b.x && a.y == b.y;
}
}

MatterFacilityResult2D exchangeMatterFacility2D(
    MatterGrid2D& matter, FacilityNetwork2D& facility,
    std::uint64_t nextTick, std::span<const MatterFacilityPort2D> supplied,
    MatterFacilityOptions2D options) noexcept {
    MatterFacilityResult2D result;
    if (matter.tick() != facility.tick()
        || matter.tick() == std::numeric_limits<std::uint64_t>::max()
        || nextTick != matter.tick() + 1) {
        result.error = MatterFacilityError2D::InvalidTick;
        return result;
    }
    if (supplied.empty() || supplied.size() > FacilityNetwork2D::kMaxNodes
        || (!options.directed && !options.edges.empty())
        || options.heatPerUnit < -1'000'000
        || options.heatPerUnit > 1'000'000) {
        result.error = MatterFacilityError2D::Invalid;
        return result;
    }
    try {
        std::vector<MatterFacilityPort2D> ports(supplied.begin(),
            supplied.end());
        std::sort(ports.begin(), ports.end(),
            [](const auto& a, const auto& b) { return a.nodeId < b.nodeId; });
        std::set<std::tuple<std::int32_t, std::int32_t, std::uint8_t>> cells;
        std::map<std::uint32_t, MatterFacilityChannel2D> resourceChannels;
        for (std::size_t i = 0; i < ports.size(); ++i) {
            const auto& port = ports[i];
            const auto* node = facility.node(port.nodeId);
            const auto* cell = matter.cell(port.cell);
            if (!port.nodeId || !port.maxPerTick
                || port.maxPerTick > MatterGrid2D::kMaxMass
                || port.channel > MatterFacilityChannel2D::Liquid
                || port.direction > MatterFacilityDirection2D::Outlet
                || (i && port.nodeId == ports[i - 1].nodeId)
                || !node || !cell || cell->solid
                || !cells.emplace(port.cell.x, port.cell.y,
                    static_cast<std::uint8_t>(port.channel)).second) {
                result.error = MatterFacilityError2D::Invalid;
                return result;
            }
            const auto [it, inserted] = resourceChannels.emplace(
                node->resource, port.channel);
            if (!inserted && it->second != port.channel) {
                result.error = MatterFacilityError2D::Invalid;
                return result;
            }
        }
        MatterGrid2D stagedMatter = matter;
        FacilityNetwork2D stagedFacility = facility;
        const auto originalNodes = stagedFacility.snapshot().nodes;
        for (const auto& node : originalNodes)
            if (node.storageCapacity || node.stored
                || node.production || node.demand) {
                result.error = MatterFacilityError2D::Invalid;
                return result;
            }
        result.matter = options.phase
            ? stagedMatter.stepWithPhase(nextTick, options.gravity,
                *options.phase)
            : stagedMatter.step(nextTick, options.gravity);
        if (result.matter.error != MatterError2D::None) {
            result.error = MatterFacilityError2D::Matter;
            return result;
        }
        for (const auto& port : ports) {
            auto node = *stagedFacility.node(port.nodeId);
            const auto& cell = *stagedMatter.cell(port.cell);
            const bool gas = port.channel == MatterFacilityChannel2D::Gas;
            if (port.direction == MatterFacilityDirection2D::Intake)
                node.production = std::min(port.maxPerTick,
                    gas ? cell.gas : cell.liquid);
            else
                node.demand = std::min(port.maxPerTick,
                    MatterGrid2D::kMaxMass - (gas ? cell.gas : cell.liquid));
            if (stagedFacility.upsert(node) != FacilityError2D::None) {
                result.error = MatterFacilityError2D::Facility;
                return result;
            }
        }
        result.facility = options.directed
            ? stagedFacility.stepTransport(nextTick, options.edges)
            : stagedFacility.step(nextTick);
        if (result.facility.error != FacilityError2D::None) {
            result.error = MatterFacilityError2D::Facility;
            return result;
        }
        if (result.facility.generated != result.facility.delivered
            || result.facility.spilled || result.facility.storedBefore
            || result.facility.storedAfter) {
            result.error = MatterFacilityError2D::Imbalanced;
            return result;
        }
        result.dirtyChunks = result.matter.dirtyChunks;
        std::int64_t heatIntake = 0, heatOutlet = 0;
        for (const auto& port : ports) {
            const auto flow = std::lower_bound(result.facility.nodes.begin(),
                result.facility.nodes.end(), port.nodeId,
                [](const FacilityNodeFlow2D& a, std::uint64_t id) {
                    return a.id < id;
                });
            if (flow == result.facility.nodes.end()
                || flow->id != port.nodeId) {
                result.error = MatterFacilityError2D::Facility;
                return result;
            }
            const auto amount = port.direction == MatterFacilityDirection2D::Intake
                ? flow->generated : flow->delivered;
            if (!amount) continue;
            auto cell = *stagedMatter.cell(port.cell);
            auto& mass = port.channel == MatterFacilityChannel2D::Gas
                ? cell.gas : cell.liquid;
            const auto carriedHeat = static_cast<std::int64_t>(amount)
                * options.heatPerUnit;
            if (port.direction == MatterFacilityDirection2D::Intake) {
                if (mass < amount) {
                    result.error = MatterFacilityError2D::Imbalanced;
                    return result;
                }
                mass -= amount;
                cell.heat -= carriedHeat;
                heatIntake += carriedHeat;
                result.conduitHeatMoved += static_cast<std::uint64_t>(
                    carriedHeat < 0 ? -carriedHeat : carriedHeat);
                result.intake += amount;
            } else {
                if (amount > MatterGrid2D::kMaxMass - mass) {
                    result.error = MatterFacilityError2D::Imbalanced;
                    return result;
                }
                mass += amount;
                cell.heat += carriedHeat;
                heatOutlet += carriedHeat;
                result.outlet += amount;
            }
            if (stagedMatter.setCell(port.cell, cell) != MatterError2D::None) {
                result.error = MatterFacilityError2D::Matter;
                return result;
            }
            result.dirtyChunks.push_back({port.cell.x /
                static_cast<std::int32_t>(MatterGrid2D::kDirtyChunkWidth),
                port.cell.y /
                static_cast<std::int32_t>(MatterGrid2D::kDirtyChunkWidth)});
        }
        if (result.intake != result.outlet || heatIntake != heatOutlet) {
            result.error = MatterFacilityError2D::Imbalanced;
            return result;
        }
        // Production and demand are transient pump commands. Keep the
        // published network ready for the next game-authored exchange.
        for (const auto& port : ports) {
            auto node = *stagedFacility.node(port.nodeId);
            node.production = node.demand = 0;
            if (stagedFacility.upsert(node) != FacilityError2D::None) {
                result.error = MatterFacilityError2D::Facility;
                return result;
            }
        }
        std::sort(result.dirtyChunks.begin(), result.dirtyChunks.end(),
            lessChunk);
        result.dirtyChunks.erase(std::unique(result.dirtyChunks.begin(),
            result.dirtyChunks.end(), sameChunk), result.dirtyChunks.end());
        matter.swapState(stagedMatter);
        facility.swapState(stagedFacility);
        return result;
    } catch (const std::bad_alloc&) {
        result.error = MatterFacilityError2D::Capacity;
        result.dirtyChunks.clear();
        return result;
    }
}

} // namespace ayt::ay2d
