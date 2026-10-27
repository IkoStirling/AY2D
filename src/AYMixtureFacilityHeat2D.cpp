#include "AY2D/MixtureFacilityExchange2D.h"

#include <algorithm>
#include <map>
#include <new>

namespace ayt::ay2d {
namespace {
constexpr std::int64_t kMaximumHeatPerUnit = 1'000'000;

struct HeatRecipient {
    std::uint64_t nodeId = 0;
    std::uint32_t amount = 0;
    bool storage = false;
};
struct HeatBus {
    std::uint64_t sourceMass = 0;
    std::int64_t sourceHeat = 0;
    std::vector<HeatRecipient> recipients;
};
bool validLedger(const FacilitySnapshot2D& before,
                 const MixtureFacilityHeatLedger2D& ledger) noexcept {
    if (ledger.tick != before.tick) return false;
    std::size_t entry = 0;
    for (const auto& node : before.nodes) {
        if (!node.stored) continue;
        if (entry == ledger.entries.size() ||
            ledger.entries[entry].nodeId != node.id)
            return false;
        const auto limit = std::int64_t(node.stored) * kMaximumHeatPerUnit;
        const auto heat = ledger.entries[entry].heat;
        if (heat < -limit || heat > limit) return false;
        ++entry;
    }
    return entry == ledger.entries.size();
}
}

bool validateMixtureFacilityHeatLedger2D(
    const FacilityNetwork2D& facility,
    const MixtureFacilityHeatLedger2D& heatLedger) noexcept {
    try { return validLedger(facility.snapshot(), heatLedger); }
    catch (...) { return false; }
}

MixtureFacilityResult2D exchangeMixtureFacilityWithHeat2D(
    MatterMixture2D& matter, FacilityNetwork2D& facility,
    MixtureFacilityHeatLedger2D& heatLedger, std::uint64_t nextTick,
    std::span<const MixtureFacilityPort2D> ports,
    MixtureFacilityOptions2D options) noexcept {
    MixtureFacilityResult2D result;
    if (heatLedger.tick != matter.tick() ||
        heatLedger.tick != facility.tick()) {
        result.error = MatterFacilityError2D::InvalidTick;
        return result;
    }
    if (options.directed || !options.edges.empty() ||
        options.heatPerUnit < -kMaximumHeatPerUnit ||
        options.heatPerUnit > kMaximumHeatPerUnit) {
        result.error = MatterFacilityError2D::Invalid;
        return result;
    }
    try {
        const auto before = facility.snapshot();
        if (!validLedger(before, heatLedger)) {
            result.error = MatterFacilityError2D::Invalid;
            return result;
        }
        std::map<std::uint64_t, std::int64_t> storedHeat;
        std::int64_t oldTotalHeat = 0;
        for (const auto& item : heatLedger.entries) {
            storedHeat.emplace(item.nodeId, item.heat);
            const auto heat = item.heat;
            oldTotalHeat += heat;
        }

        MatterMixture2D stagedMatter = matter;
        FacilityNetwork2D stagedFacility = facility;
        const auto inputHeatPerUnit = options.heatPerUnit;
        options.heatPerUnit = 0; // Mass routing first; heat stays private.
        result = exchangeMixtureFacility2D(stagedMatter, stagedFacility,
            nextTick, ports, options);
        if (result.error != MatterFacilityError2D::None) return result;
        result.storedHeatBefore = oldTotalHeat;

        std::map<std::uint64_t, const FacilityNodeFlow2D*> flows;
        std::map<std::uint64_t, HeatBus> buses;
        for (std::size_t i = 0; i < result.facility.nodes.size(); ++i) {
            const auto& flow = result.facility.nodes[i];
            if (i >= before.nodes.size() || before.nodes[i].id != flow.id ||
                !flow.networkId) {
                result.error = MatterFacilityError2D::Imbalanced;
                return result;
            }
            flows.emplace(flow.id, &flow);
            auto& bus = buses[flow.networkId];
            bus.sourceMass += before.nodes[i].stored;
            if (before.nodes[i].stored)
                bus.sourceHeat += storedHeat.at(flow.id);
            if (flow.storedAfter)
                bus.recipients.push_back({flow.id, flow.storedAfter, true});
        }
        for (const auto& port : ports) {
            const auto found = flows.find(port.nodeId);
            if (found == flows.end()) {
                result.error = MatterFacilityError2D::Imbalanced;
                return result;
            }
            const auto& flow = *found->second;
            auto& bus = buses.at(flow.networkId);
            if (port.direction == MatterFacilityDirection2D::Intake) {
                bus.sourceMass += flow.generated;
                const auto carried = std::int64_t(flow.generated) *
                    inputHeatPerUnit;
                bus.sourceHeat += carried;
                result.conduitHeatMoved += static_cast<std::uint64_t>(
                    carried < 0 ? -carried : carried);
            } else if (flow.delivered) {
                bus.recipients.push_back({flow.id, flow.delivered, false});
            }
        }

        std::map<std::uint64_t, std::int64_t> outletHeat;
        MixtureFacilityHeatLedger2D candidate;
        candidate.tick = nextTick;
        for (auto& [networkId, bus] : buses) {
            (void)networkId;
            std::sort(bus.recipients.begin(), bus.recipients.end(),
                [](const auto& a, const auto& b) {
                    return a.nodeId == b.nodeId ? a.storage < b.storage
                        : a.nodeId < b.nodeId;
                });
            std::uint64_t recipientMass = 0;
            for (const auto& recipient : bus.recipients)
                recipientMass += recipient.amount;
            if (recipientMass != bus.sourceMass ||
                (!recipientMass && bus.sourceHeat)) {
                result.error = MatterFacilityError2D::Imbalanced;
                return result;
            }
            auto remainingMass = recipientMass;
            auto remainingHeat = bus.sourceHeat;
            for (const auto& recipient : bus.recipients) {
                const auto amount = std::int64_t(recipient.amount);
                const auto share = remainingHeat / std::int64_t(remainingMass)
                    * amount + (remainingHeat % std::int64_t(remainingMass))
                    * amount / std::int64_t(remainingMass);
                remainingMass -= recipient.amount;
                remainingHeat -= share;
                if (recipient.storage) {
                    candidate.entries.push_back({recipient.nodeId, share});
                    result.storedHeatAfter += share;
                } else {
                    outletHeat.emplace(recipient.nodeId, share);
                }
            }
            if (remainingMass || remainingHeat) {
                result.error = MatterFacilityError2D::Imbalanced;
                return result;
            }
        }
        std::sort(candidate.entries.begin(), candidate.entries.end(),
            [](const auto& a, const auto& b) { return a.nodeId < b.nodeId; });

        std::int64_t intakeHeat = 0, deliveredHeat = 0;
        for (const auto& port : ports) {
            const auto& flow = *flows.at(port.nodeId);
            const auto amount = port.direction == MatterFacilityDirection2D::Intake
                ? flow.generated : flow.delivered;
            if (!amount) continue;
            auto cell = *stagedMatter.cell(port.cell);
            if (port.direction == MatterFacilityDirection2D::Intake) {
                const auto carried = std::int64_t(amount) * inputHeatPerUnit;
                cell.heat -= carried;
                intakeHeat += carried;
            } else {
                const auto carried = outletHeat.at(port.nodeId);
                cell.heat += carried;
                deliveredHeat += carried;
            }
            if (stagedMatter.setCell(port.cell, cell) != MatterError2D::None) {
                result.error = MatterFacilityError2D::Matter;
                return result;
            }
        }
        if (result.storedHeatBefore + intakeHeat !=
            result.storedHeatAfter + deliveredHeat) {
            result.error = MatterFacilityError2D::Imbalanced;
            return result;
        }
        matter.swapState(stagedMatter);
        facility.swapState(stagedFacility);
        heatLedger.tick = candidate.tick;
        heatLedger.entries.swap(candidate.entries);
        return result;
    } catch (const std::bad_alloc&) {
        result.error = MatterFacilityError2D::Capacity;
        return result;
    } catch (...) {
        result.error = MatterFacilityError2D::Invalid;
        return result;
    }
}

} // namespace ayt::ay2d
