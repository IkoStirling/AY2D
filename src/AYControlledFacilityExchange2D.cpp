#include "AY2D/ControlledFacilityExchange2D.h"

#include <limits>
#include <map>
#include <new>
#include <utility>
#include <vector>

namespace ayt::ay2d {
namespace {

template<class Port>
bool stageControls(const FacilityLogicNetwork2D& logic,
    std::span<const Port> ports,
    std::span<const FacilityTransportEdge2D> edges,
    std::span<const FacilityControlBinding2D> bindings,
    std::vector<Port>& stagedPorts,
    std::vector<FacilityTransportEdge2D>& stagedEdges) {
    if (bindings.size() > FacilityLogicNetwork2D::kMaxNodes + 16384)
        return false;
    stagedPorts.assign(ports.begin(), ports.end());
    std::map<std::uint64_t, std::size_t> portIndex;
    std::map<std::pair<std::uint64_t, std::uint64_t>, std::size_t> edgeIndex;
    for (std::size_t i = 0; i < ports.size(); ++i)
        if (!ports[i].nodeId || !portIndex.emplace(ports[i].nodeId, i).second)
            return false;
    for (std::size_t i = 0; i < edges.size(); ++i)
        if (!edges[i].fromId || !edges[i].toId ||
            !edgeIndex.emplace(std::pair{edges[i].fromId, edges[i].toId}, i).second)
            return false;

    std::vector<bool> edgeEnabled(edges.size(), true);
    std::map<std::uint64_t, bool> boundPorts;
    std::map<std::pair<std::uint64_t, std::uint64_t>, bool> boundEdges;
    for (const auto& binding : bindings) {
        const auto* signal = logic.node(binding.logicNodeId);
        if (!signal || !binding.fromId) return false;
        const bool enabled = signal->outputValue == binding.activeWhenHigh;
        if (binding.target == FacilityControlTarget2D::Port) {
            const auto found = portIndex.find(binding.fromId);
            if (binding.toId || found == portIndex.end() ||
                !boundPorts.emplace(binding.fromId, true).second)
                return false;
            if (!enabled) stagedPorts[found->second].maxPerTick = 0;
        } else if (binding.target == FacilityControlTarget2D::DirectedEdge) {
            const auto key = std::pair{binding.fromId, binding.toId};
            const auto found = edgeIndex.find(key);
            if (!binding.toId || found == edgeIndex.end() ||
                !boundEdges.emplace(key, true).second)
                return false;
            edgeEnabled[found->second] = enabled;
        } else {
            return false;
        }
    }
    stagedEdges.reserve(edges.size());
    for (std::size_t i = 0; i < edges.size(); ++i)
        if (edgeEnabled[i]) stagedEdges.push_back(edges[i]);
    return true;
}

template<class Matter, class Port, class Options, class ExchangeResult, class ExchangeFn>
ControlledFacilityResult2D<ExchangeResult> runControlled(
    FacilityLogicNetwork2D& logic, Matter& matter,
    FacilityNetwork2D& facility, std::uint64_t nextTick,
    std::span<const Port> ports,
    std::span<const FacilityControlBinding2D> bindings,
    Options options, ExchangeFn exchange) noexcept {
    ControlledFacilityResult2D<ExchangeResult> result;
    if (logic.tick() != matter.tick() || logic.tick() != facility.tick() ||
        logic.tick() == std::numeric_limits<std::uint64_t>::max() ||
        nextTick != logic.tick() + 1) {
        result.error = ControlledFacilityError2D::InvalidTick;
        return result;
    }
    if ((!options.directed && !options.edges.empty()) ||
        ports.size() > FacilityNetwork2D::kMaxNodes ||
        options.edges.size() > 16384) {
        result.error = ControlledFacilityError2D::Invalid;
        return result;
    }
    try {
        FacilityLogicNetwork2D stagedLogic = logic;
        result.logic = stagedLogic.step(nextTick);
        if (result.logic.error != FacilityLogicError2D::None) {
            result.error = ControlledFacilityError2D::Logic;
            return result;
        }
        std::vector<Port> stagedPorts;
        std::vector<FacilityTransportEdge2D> stagedEdges;
        if (!stageControls(stagedLogic, ports, options.edges, bindings,
                stagedPorts, stagedEdges)) {
            result.error = ControlledFacilityError2D::Invalid;
            return result;
        }
        options.edges = stagedEdges;
        result.exchange = exchange(matter, facility, nextTick,
            stagedPorts, options);
        if (result.exchange.error != MatterFacilityError2D::None) {
            result.error = ControlledFacilityError2D::Exchange;
            return result;
        }
        logic.swapState(stagedLogic);
        return result;
    } catch (const std::bad_alloc&) {
        result.error = ControlledFacilityError2D::Capacity;
        return result;
    }
}
} // namespace

ControlledFacilityResult2D<MatterFacilityResult2D>
exchangeControlledMatterFacility2D(
    FacilityLogicNetwork2D& logic, MatterGrid2D& matter,
    FacilityNetwork2D& facility, std::uint64_t nextTick,
    std::span<const MatterFacilityPort2D> ports,
    std::span<const FacilityControlBinding2D> bindings,
    MatterFacilityOptions2D options) noexcept {
    return runControlled<MatterGrid2D, MatterFacilityPort2D,
        MatterFacilityOptions2D, MatterFacilityResult2D>(logic, matter,
        facility, nextTick, ports, bindings, options,
        exchangeMatterFacility2D);
}

ControlledFacilityResult2D<MixtureFacilityResult2D>
exchangeControlledMixtureFacility2D(
    FacilityLogicNetwork2D& logic, MatterMixture2D& matter,
    FacilityNetwork2D& facility, std::uint64_t nextTick,
    std::span<const MixtureFacilityPort2D> ports,
    std::span<const FacilityControlBinding2D> bindings,
    MixtureFacilityOptions2D options) noexcept {
    return runControlled<MatterMixture2D, MixtureFacilityPort2D,
        MixtureFacilityOptions2D, MixtureFacilityResult2D>(logic, matter,
        facility, nextTick, ports, bindings, options,
        exchangeMixtureFacility2D);
}

} // namespace ayt::ay2d
