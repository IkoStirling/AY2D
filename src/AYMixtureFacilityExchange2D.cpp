#include "AY2D/MixtureFacilityExchange2D.h"

#include <algorithm>
#include <limits>
#include <map>
#include <new>
#include <set>
#include <tuple>

namespace ayt::ay2d {
namespace {
bool lessChunk(ChunkCoord a,ChunkCoord b) noexcept {
    return a.y == b.y ? a.x < b.x : a.y < b.y;
}
bool sameChunk(ChunkCoord a,ChunkCoord b) noexcept {
    return a.x == b.x && a.y == b.y;
}
std::uint32_t channelTotal(const MixtureCell2D& cell,bool gas) noexcept {
    std::uint32_t value = 0;
    for (const auto amount : gas ? cell.gas : cell.liquid) value += amount;
    return value;
}
}

MixtureFacilityResult2D exchangeMixtureFacility2D(
    MatterMixture2D& matter,FacilityNetwork2D& facility,
    std::uint64_t nextTick,std::span<const MixtureFacilityPort2D> supplied,
    MixtureFacilityOptions2D options) noexcept {
    MixtureFacilityResult2D result;
    if (matter.tick() != facility.tick() ||
        matter.tick() == std::numeric_limits<std::uint64_t>::max() ||
        nextTick != matter.tick() + 1) {
        result.error = MatterFacilityError2D::InvalidTick;
        return result;
    }
    if (!matter.cols() || supplied.empty() ||
        supplied.size() > FacilityNetwork2D::kMaxNodes ||
        (!options.directed && !options.edges.empty()) ||
        options.heatPerUnit < -1'000'000 || options.heatPerUnit > 1'000'000) {
        result.error = MatterFacilityError2D::Invalid;
        return result;
    }
    try {
        const auto facilityState=facility.snapshot();
        if (matter.cols()!=facilityState.cols || matter.rows()!=facilityState.rows) {
            result.error=MatterFacilityError2D::Invalid;
            return result;
        }
        std::vector<MixtureFacilityPort2D> ports(supplied.begin(),supplied.end());
        std::sort(ports.begin(),ports.end(),[](const auto& a,const auto& b) {
            return a.nodeId < b.nodeId;
        });
        std::set<std::tuple<std::int32_t,std::int32_t,std::uint32_t,std::uint8_t>> cells;
        std::map<std::uint32_t,std::pair<std::uint32_t,MatterFacilityChannel2D>> resources;
        std::map<std::uint32_t,std::uint32_t> resourceSlots;
        std::map<std::uint64_t,std::uint32_t> slots;
        for (std::size_t i=0;i<ports.size();++i) {
            const auto& port=ports[i];
            const auto* node=facility.node(port.nodeId);
            const auto* cell=matter.cell(port.cell);
            std::uint32_t slot=0;
            while(slot<matter.speciesCount() && matter.speciesIdAt(slot)!=port.speciesId) ++slot;
            if (!port.nodeId ||
                port.maxPerTick>MatterGrid2D::kMaxMass ||
                slot==matter.speciesCount() ||
                port.channel>MatterFacilityChannel2D::Liquid ||
                port.direction>MatterFacilityDirection2D::Outlet ||
                (i && port.nodeId==ports[i-1].nodeId) || !node || !cell || cell->solid ||
                node->cell.x!=port.cell.x || node->cell.y!=port.cell.y ||
                !cells.emplace(port.cell.x,port.cell.y,port.speciesId,
                    static_cast<std::uint8_t>(port.channel)).second) {
                result.error=MatterFacilityError2D::Invalid;
                return result;
            }
            const auto [it,inserted]=resources.emplace(node->resource,
                std::pair{port.speciesId,port.channel});
            if (!inserted && it->second!=std::pair{port.speciesId,port.channel}) {
                result.error=MatterFacilityError2D::Invalid;
                return result;
            }
            slots.emplace(port.nodeId,slot);
            resourceSlots.emplace(node->resource,slot);
        }
        MatterMixture2D stagedMatter=matter;
        FacilityNetwork2D stagedFacility=facility;
        for (const auto& node:facilityState.nodes) {
            if (node.production || node.demand ||
                ((node.storageCapacity || node.stored) &&
                 (options.heatPerUnit != 0 ||
                  resourceSlots.find(node.resource)==resourceSlots.end()))) {
                result.error=MatterFacilityError2D::Invalid;
                return result;
            }
            if (node.stored)
                result.storedBefore[resourceSlots.at(node.resource)]+=node.stored;
        }
        result.matter=stagedMatter.step(nextTick,options.gravity,
            options.phaseRules,options.membranes,options.reactions,
            options.gasFlow,options.heatAdvection);
        if (result.matter.error!=MatterError2D::None) {
            result.error=MatterFacilityError2D::Matter;
            return result;
        }
        for (const auto& port:ports) {
            auto node=*stagedFacility.node(port.nodeId);
            const auto& cell=*stagedMatter.cell(port.cell);
            const bool gas=port.channel==MatterFacilityChannel2D::Gas;
            const auto slot=slots.at(port.nodeId);
            if (port.direction==MatterFacilityDirection2D::Intake)
                node.production=std::min(port.maxPerTick,
                    gas ? cell.gas[slot] : cell.liquid[slot]);
            else
                node.demand=std::min(port.maxPerTick,
                    MatterGrid2D::kMaxMass-channelTotal(cell,gas));
            if (stagedFacility.upsert(node)!=FacilityError2D::None) {
                result.error=MatterFacilityError2D::Facility;
                return result;
            }
        }
        result.facility=options.directed
            ? stagedFacility.stepTransport(nextTick,options.edges,
                options.captureTransfers)
            : stagedFacility.step(nextTick);
        if (result.facility.error!=FacilityError2D::None) {
            result.error=MatterFacilityError2D::Facility;
            return result;
        }
        if (result.facility.spilled) {
            result.error=MatterFacilityError2D::Imbalanced;
            return result;
        }
        const auto settledFacility=stagedFacility.snapshot();
        for (const auto& node:settledFacility.nodes) {
            if (!node.stored) continue;
            const auto slot=resourceSlots.find(node.resource);
            if (slot==resourceSlots.end()) {
                result.error=MatterFacilityError2D::Imbalanced;
                return result;
            }
            result.storedAfter[slot->second]+=node.stored;
        }
        result.dirtyChunks=result.matter.dirtyChunks;
        std::int64_t heatIntake=0,heatOutlet=0;
        for (const auto& port:ports) {
            const auto flow=std::lower_bound(result.facility.nodes.begin(),
                result.facility.nodes.end(),port.nodeId,
                [](const FacilityNodeFlow2D& node,std::uint64_t id) {
                    return node.id<id;
                });
            if (flow==result.facility.nodes.end() || flow->id!=port.nodeId) {
                result.error=MatterFacilityError2D::Facility;
                return result;
            }
            const auto amount=port.direction==MatterFacilityDirection2D::Intake
                ? flow->generated : flow->delivered;
            if (!amount) continue;
            auto cell=*stagedMatter.cell(port.cell);
            auto& mass=port.channel==MatterFacilityChannel2D::Gas
                ? cell.gas[slots.at(port.nodeId)] : cell.liquid[slots.at(port.nodeId)];
            const auto carried=std::int64_t(amount)*options.heatPerUnit;
            if (port.direction==MatterFacilityDirection2D::Intake) {
                if (mass<amount) {
                    result.error=MatterFacilityError2D::Imbalanced;
                    return result;
                }
                mass-=amount; cell.heat-=carried; heatIntake+=carried;
                result.intake[slots.at(port.nodeId)]+=amount;
                result.conduitHeatMoved+=std::uint64_t(carried<0 ? -carried : carried);
            } else {
                if (amount>MatterGrid2D::kMaxMass-channelTotal(cell,
                    port.channel==MatterFacilityChannel2D::Gas)) {
                    result.error=MatterFacilityError2D::Imbalanced;
                    return result;
                }
                mass+=amount; cell.heat+=carried; heatOutlet+=carried;
                result.outlet[slots.at(port.nodeId)]+=amount;
            }
            if (stagedMatter.setCell(port.cell,cell)!=MatterError2D::None) {
                result.error=MatterFacilityError2D::Matter;
                return result;
            }
            result.dirtyChunks.push_back({port.cell.x/
                std::int32_t(MatterGrid2D::kDirtyChunkWidth),
                port.cell.y/std::int32_t(MatterGrid2D::kDirtyChunkWidth)});
        }
        for (std::size_t i=0;i<matter.speciesCount();++i)
            if (result.storedBefore[i]+result.intake[i]!=
                result.storedAfter[i]+result.outlet[i]) {
                result.error=MatterFacilityError2D::Imbalanced;
                return result;
            }
        if (heatIntake!=heatOutlet) {
            result.error=MatterFacilityError2D::Imbalanced;
            return result;
        }
        for (const auto& port:ports) {
            auto node=*stagedFacility.node(port.nodeId);
            node.production=node.demand=0;
            if (stagedFacility.upsert(node)!=FacilityError2D::None) {
                result.error=MatterFacilityError2D::Facility;
                return result;
            }
        }
        std::sort(result.dirtyChunks.begin(),result.dirtyChunks.end(),lessChunk);
        result.dirtyChunks.erase(std::unique(result.dirtyChunks.begin(),
            result.dirtyChunks.end(),sameChunk),result.dirtyChunks.end());
        matter.swapState(stagedMatter);
        facility.swapState(stagedFacility);
        return result;
    } catch (const std::bad_alloc&) {
        result.error=MatterFacilityError2D::Capacity;
        result.dirtyChunks.clear();
        return result;
    }
}
} // namespace ayt::ay2d
