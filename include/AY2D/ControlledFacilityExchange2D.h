#pragma once

#include "AY2D/FacilityLogic2D.h"
#include "AY2D/FacilityMatterExchange2D.h"
#include "AY2D/MixtureFacilityExchange2D.h"

#include <cstdint>
#include <span>

namespace ayt::ay2d {

enum class FacilityControlTarget2D : std::uint8_t { Port, DirectedEdge };

/// Content-owned link from a logic output to one pump port or directed valve.
/// A Port uses fromId as its endpoint node ID and toId=0. A DirectedEdge
/// matches an authored edge exactly by (fromId,toId). Each target may be bound
/// once; unbound targets retain their authored capacity.
struct FacilityControlBinding2D {
    std::uint64_t logicNodeId = 0;
    FacilityControlTarget2D target = FacilityControlTarget2D::Port;
    std::uint64_t fromId = 0, toId = 0;
    bool activeWhenHigh = true;
};

enum class ControlledFacilityError2D : std::uint8_t {
    None, Invalid, InvalidTick, Capacity, Logic, Exchange
};

template<class ExchangeResult>
struct ControlledFacilityResult2D {
    ControlledFacilityError2D error = ControlledFacilityError2D::None;
    FacilityLogicStep2D logic;
    ExchangeResult exchange;
};

/// Advance signals and single-species matter/conduit flow as one publication.
/// The signal step samples prior committed outputs; its new outputs gate this
/// tick's authored ports/edges. Disabled ports have zero throughput, while
/// disabled directed edges are omitted. On any validation, allocation or
/// exchange failure all three tick owners stay unchanged. Source values already
/// set by the caller are pending inputs and are not rolled back.
[[nodiscard]] ControlledFacilityResult2D<MatterFacilityResult2D>
exchangeControlledMatterFacility2D(
    FacilityLogicNetwork2D& logic, MatterGrid2D& matter,
    FacilityNetwork2D& facility, std::uint64_t nextTick,
    std::span<const MatterFacilityPort2D> ports,
    std::span<const FacilityControlBinding2D> bindings,
    MatterFacilityOptions2D options = {}) noexcept;

/// Multi-species equivalent with the same all-or-nothing tick contract.
[[nodiscard]] ControlledFacilityResult2D<MixtureFacilityResult2D>
exchangeControlledMixtureFacility2D(
    FacilityLogicNetwork2D& logic, MatterMixture2D& matter,
    FacilityNetwork2D& facility, std::uint64_t nextTick,
    std::span<const MixtureFacilityPort2D> ports,
    std::span<const FacilityControlBinding2D> bindings,
    MixtureFacilityOptions2D options = {}) noexcept;

} // namespace ayt::ay2d
