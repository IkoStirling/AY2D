#include "AY2D/MatterMixture2D.h"

#include <algorithm>
#include <limits>
#include <map>
#include <new>

namespace ayt::ay2d {
namespace {
constexpr auto maxMass = MatterGrid2D::kMaxMass;
constexpr auto maxHeat = MatterGrid2D::kMaxHeat;

std::uint64_t total(const std::array<std::uint32_t, kMaximumMatterSpecies2D>& values) noexcept {
    std::uint64_t result = 0;
    for (auto value : values) result += value;
    return result;
}
void addSaturating(std::uint64_t& target, std::uint64_t value) noexcept {
    target = value > std::numeric_limits<std::uint64_t>::max() - target
        ? std::numeric_limits<std::uint64_t>::max() : target + value;
}
bool lessChunk(ChunkCoord a, ChunkCoord b) noexcept {
    return a.y == b.y ? a.x < b.x : a.y < b.y;
}
bool equalChunk(ChunkCoord a, ChunkCoord b) noexcept {
    return a.x == b.x && a.y == b.y;
}
bool addChecked(std::int64_t& target, std::int64_t value) noexcept {
    if ((value > 0 && target > std::numeric_limits<std::int64_t>::max() - value) ||
        (value < 0 && target < std::numeric_limits<std::int64_t>::min() - value))
        return false;
    target += value;
    return true;
}
}

bool MatterMixture2D::inRange(TileCoord coord) const noexcept {
    return coord.x >= 0 && coord.y >= 0 &&
        std::uint32_t(coord.x) < _cols && std::uint32_t(coord.y) < _rows;
}
bool MatterMixture2D::validCell(const MixtureCell2D& cell) const noexcept {
    if (!cell.heatCapacity || cell.heatCapacity > kMaxHeatCapacity ||
        cell.heat < -maxHeat || cell.heat > maxHeat ||
        total(cell.gas) > maxMass || total(cell.liquid) > maxMass ||
        (cell.solid && (total(cell.gas) || total(cell.liquid)))) return false;
    for (std::uint32_t s = _speciesCount; s < kMaxSpecies; ++s)
        if (cell.gas[s] || cell.liquid[s]) return false;
    return true;
}
MatterError2D MatterMixture2D::initialize(std::uint32_t cols, std::uint32_t rows,
                                           std::span<const std::uint32_t> speciesIds) noexcept {
    if (!cols || !rows || cols > MatterGrid2D::kMaxDimension ||
        rows > MatterGrid2D::kMaxDimension || speciesIds.empty() ||
        speciesIds.size() > kMaxSpecies) return MatterError2D::Invalid;
    for (std::size_t i = 0; i < speciesIds.size(); ++i)
        if (!speciesIds[i] || (i && speciesIds[i] <= speciesIds[i-1]))
            return MatterError2D::Invalid;
    try {
        std::vector<MixtureCell2D> cells(std::size_t(cols) * rows);
        _cells.swap(cells);
        _cols = cols; _rows = rows; _tick = 0;
        _speciesCount = std::uint32_t(speciesIds.size());
        _speciesIds = {};
        std::copy(speciesIds.begin(),speciesIds.end(),_speciesIds.begin());
        return MatterError2D::None;
    } catch (const std::bad_alloc&) { return MatterError2D::Capacity; }
}
MatterError2D MatterMixture2D::setCell(TileCoord coord, MixtureCell2D value) noexcept {
    if (!inRange(coord) || !validCell(value)) return MatterError2D::Invalid;
    _cells[std::size_t(coord.y) * _cols + coord.x] = value;
    return MatterError2D::None;
}
const MixtureCell2D* MatterMixture2D::cell(TileCoord coord) const noexcept {
    return inRange(coord) ? &_cells[std::size_t(coord.y) * _cols + coord.x] : nullptr;
}

MixtureStep2D MatterMixture2D::step(std::uint64_t nextTick, TileCoord gravity,
                                    std::span<const MixturePhaseRule2D> rules,
                                    std::span<const MixtureMembrane2D> membranes,
                                    std::span<const MixtureReactionRule2D> reactions,
                                    MixtureGasFlow2D gasFlow,
                                    MixtureHeatAdvection2D heatAdvection) noexcept {
    const auto fail = [&](MatterError2D error) {
        MixtureStep2D rejected; rejected.error = error; rejected.tick = _tick;
        return rejected;
    };
    if (!_cols || (gravity.x == 0 && gravity.y == 0) ||
        (gravity.x != 0 && gravity.y != 0) ||
        gravity.x < -1 || gravity.x > 1 || gravity.y < -1 || gravity.y > 1 ||
        (!rules.empty() && rules.size() != _speciesCount) ||
        membranes.size() > 65536 || reactions.size() > kMaxReactions ||
        gasFlow.bulkPermille > 1000 || gasFlow.diffusionPermille > 1000 ||
        heatAdvection.permille > 1000)
        return fail(MatterError2D::Invalid);
    if (_tick == std::numeric_limits<std::uint64_t>::max() || nextTick != _tick + 1)
        return fail(MatterError2D::InvalidTick);
    for (std::size_t s = 0; s < rules.size(); ++s) {
        const auto& rule = rules[s];
        if (rule.speciesId != _speciesIds[s] ||
            rule.condenseBelow >= rule.evaporateAbove ||
            rule.condenseBelow < -1'000'000 || rule.evaporateAbove > 1'000'000 ||
            !rule.latentEnergy || rule.latentEnergy > maxMass ||
            !rule.maxUnitsPerCell || rule.maxUnitsPerCell > maxMass)
            return fail(MatterError2D::Invalid);
    }
    const auto validSide = [&](const std::array<MixtureReactionTerm2D,2>& side) {
        std::uint32_t units = 0;
        bool ended = false;
        std::pair<std::uint32_t,std::uint8_t> previous{};
        for (const auto& term : side) {
            if (!term.speciesId) {
                if (term.units || term.phase != MixturePhase2D::Gas) return 0u;
                ended = true;
                continue;
            }
            const auto key = std::pair{term.speciesId,
                static_cast<std::uint8_t>(term.phase)};
            if (ended || term.units == 0 || term.units > 4 ||
                term.phase > MixturePhase2D::Liquid ||
                (previous.first && key <= previous)) return 0u;
            bool known = false;
            for (std::uint32_t s = 0; s < _speciesCount; ++s)
                known |= _speciesIds[s] == term.speciesId;
            if (!known) return 0u;
            previous = key;
            units += term.units;
        }
        return units <= 4 ? units : 0u;
    };
    for (std::size_t r = 0; r < reactions.size(); ++r) {
        const auto& reaction = reactions[r];
        const auto inputUnits = validSide(reaction.inputs);
        if (!reaction.id || (r && reaction.id <= reactions[r-1].id) ||
            !inputUnits || inputUnits != validSide(reaction.outputs) ||
            !reaction.maxReactionsPerCell ||
            reaction.maxReactionsPerCell > maxMass ||
            reaction.heatPerReaction < -1'000'000 ||
            reaction.heatPerReaction > 1'000'000)
            return fail(MatterError2D::Invalid);
    }
    try {
        const auto count = _cells.size();
        std::map<std::pair<std::size_t,std::size_t>, const MixtureMembrane2D*>
            membraneByEdge;
        for (const auto& membrane : membranes) {
            if (!inRange(membrane.a) || !inRange(membrane.b) ||
                !((membrane.b.x == membrane.a.x + 1 &&
                    membrane.b.y == membrane.a.y) ||
                  (membrane.b.x == membrane.a.x &&
                    membrane.b.y == membrane.a.y + 1)) ||
                membrane.gasAB > maxMass || membrane.gasBA > maxMass ||
                membrane.liquidAB > maxMass || membrane.liquidBA > maxMass ||
                membrane.heatPermille > 1000)
                return fail(MatterError2D::Invalid);
            const auto a = std::size_t(membrane.a.y) * _cols + membrane.a.x;
            const auto b = std::size_t(membrane.b.y) * _cols + membrane.b.x;
            if (!membraneByEdge.emplace(std::pair{a,b}, &membrane).second)
                return fail(MatterError2D::Invalid);
        }
        auto candidate = _cells;
        std::vector<std::array<std::uint32_t, kMaximumMatterSpecies2D>> gasRemaining(count),
            liquidRemaining(count);
        std::vector<std::uint32_t> gasTotal(count), liquidTotal(count);
        std::vector<std::int64_t> heatDelta(count,0);
        std::vector<std::uint32_t> exportedMass;
        std::vector<std::int64_t> exportedHeat;
        if (heatAdvection.permille) {
            exportedMass.resize(count,0);
            exportedHeat.resize(count,0);
        }
        for (std::size_t i = 0; i < count; ++i) {
            gasRemaining[i] = _cells[i].gas;
            liquidRemaining[i] = _cells[i].liquid;
            gasTotal[i] = std::uint32_t(total(_cells[i].gas));
            liquidTotal[i] = std::uint32_t(total(_cells[i].liquid));
        }
        MixtureStep2D report; report.tick = _tick;
        auto move = [&](std::size_t a, std::size_t b, std::size_t species,
                        std::int64_t signedUnits, bool gas) {
            if (!signedUnits) return;
            const auto source = signedUnits > 0 ? a : b;
            const auto destination = signedUnits > 0 ? b : a;
            auto& remaining = gas ? gasRemaining : liquidRemaining;
            auto& totals = gas ? gasTotal : liquidTotal;
            auto& sourceMass = gas ? candidate[source].gas : candidate[source].liquid;
            auto& destinationMass = gas ? candidate[destination].gas : candidate[destination].liquid;
            const auto units = std::uint32_t(std::min({
                std::uint64_t(signedUnits > 0 ? signedUnits : -signedUnits),
                std::uint64_t(remaining[source][species]),
                std::uint64_t(maxMass - totals[destination])}));
            remaining[source][species] -= units;
            sourceMass[species] -= units;
            destinationMass[species] += units;
            totals[source] -= units; totals[destination] += units;
            (gas ? report.gasMoved : report.liquidMoved)[species] += units;
            if (units && heatAdvection.permille) {
                const auto oldFluidMass = total(_cells[source].gas) +
                    total(_cells[source].liquid);
                exportedMass[source] += units;
                // A cumulative quotient makes energy allocation independent
                // of how many edges/species split the same exported mass.
                const auto budget = _cells[source].heat *
                    std::int64_t(heatAdvection.permille) / 1000;
                const auto cumulative = budget * exportedMass[source] /
                    std::int64_t(oldFluidMass);
                const auto energy = cumulative - exportedHeat[source];
                exportedHeat[source] = cumulative;
                heatDelta[source] -= energy;
                heatDelta[destination] += energy;
                addSaturating(report.heatMoved,
                    std::uint64_t(energy < 0 ? -energy : energy));
            }
        };
        auto pair = [&](std::size_t a, std::size_t b, int dx, int dy) {
            const auto& left = _cells[a]; const auto& right = _cells[b];
            const auto found = membraneByEdge.find({a,b});
            const auto* membrane = found == membraneByEdge.end()
                ? nullptr : found->second;
            const auto temperatureDifference = left.heat / left.heatCapacity
                - right.heat / right.heatCapacity;
            const auto ordinaryHeatFlux = temperatureDifference / 8 *
                std::int64_t(std::min(left.heatCapacity,right.heatCapacity));
            const auto scale = membrane ? membrane->heatPermille : 1000;
            const auto requestedHeatFlux = (ordinaryHeatFlux / 1000) * scale +
                ((ordinaryHeatFlux % 1000) * scale) / 1000;
            // Temperatures use the tick's input. Limit the transfer against
            // heat already reserved by earlier edges to keep both cells valid.
            const auto leftHeat = left.heat + heatDelta[a];
            const auto rightHeat = right.heat + heatDelta[b];
            const auto towardRight = std::max<std::int64_t>(0,
                std::min(leftHeat + maxHeat, maxHeat - rightHeat));
            const auto towardLeft = std::max<std::int64_t>(0,
                std::min(rightHeat + maxHeat, maxHeat - leftHeat));
            const auto heatFlux = std::clamp(requestedHeatFlux, -towardLeft, towardRight);
            heatDelta[a] -= heatFlux; heatDelta[b] += heatFlux;
            addSaturating(report.heatMoved,
                std::uint64_t(heatFlux < 0 ? -heatFlux : heatFlux));
            if (left.solid || right.solid) return;
            std::array<std::int64_t,kMaximumMatterSpecies2D> bulkFlux{};
            const auto pressureDifference =
                std::int64_t(total(left.gas)) - std::int64_t(total(right.gas));
            const auto bulkUnits = std::uint32_t(
                (pressureDifference < 0 ? -pressureDifference : pressureDifference)
                / 8 * gasFlow.bulkPermille / 1000);
            if (bulkUnits) {
                const auto& donor = pressureDifference > 0 ? left : right;
                const auto donorTotal = total(donor.gas);
                std::array<std::uint64_t,kMaximumMatterSpecies2D> remainders{};
                std::uint32_t assigned = 0;
                for (std::uint32_t s = 0; s < _speciesCount; ++s) {
                    const auto product = std::uint64_t(bulkUnits) * donor.gas[s];
                    const auto units = std::uint32_t(product / donorTotal);
                    bulkFlux[s] = pressureDifference > 0 ? units : -std::int64_t(units);
                    remainders[s] = product % donorTotal;
                    assigned += units;
                }
                for (std::uint32_t remaining = bulkUnits - assigned;
                     remaining > 0; --remaining) {
                    std::uint32_t best = 0;
                    for (std::uint32_t s = 1; s < _speciesCount; ++s)
                        if (remainders[s] > remainders[best]) best = s;
                    bulkFlux[best] += pressureDifference > 0 ? 1 : -1;
                    remainders[best] = 0;
                }
            }
            for (std::uint32_t s = 0; s < _speciesCount; ++s) {
                auto gasFlux = bulkFlux[s] +
                    ((std::int64_t(left.gas[s]) - right.gas[s]) / 8)
                    * gasFlow.diffusionPermille / 1000;
                if (membrane)
                    gasFlux = std::clamp(gasFlux,
                        -std::int64_t(membrane->gasBA),
                        std::int64_t(membrane->gasAB));
                move(a,b,s,gasFlux,true);
                std::int64_t liquidFlux = 0;
                if (dx == gravity.x && dy == gravity.y)
                    liquidFlux = left.liquid[s] / 4;
                else if (dx == -gravity.x && dy == -gravity.y)
                    liquidFlux = -std::int64_t(right.liquid[s] / 4);
                else liquidFlux = (std::int64_t(left.liquid[s]) - right.liquid[s]) / 8;
                if (membrane)
                    liquidFlux = std::clamp(liquidFlux,
                        -std::int64_t(membrane->liquidBA),
                        std::int64_t(membrane->liquidAB));
                move(a,b,s,liquidFlux,false);
            }
        };
        for (std::uint32_t y = 0; y < _rows; ++y)
            for (std::uint32_t x = 0; x < _cols; ++x) {
                const auto index = std::size_t(y) * _cols + x;
                if (x + 1 < _cols) pair(index,index + 1,1,0);
                if (y + 1 < _rows) pair(index,index + _cols,0,1);
            }
        for (std::size_t i = 0; i < count; ++i) {
            const auto heat = _cells[i].heat + heatDelta[i];
            if (heat < -maxHeat || heat > maxHeat)
                return fail(MatterError2D::Conservation);
            candidate[i].heat = heat;
        }
        for (std::size_t i = 0; i < count && !rules.empty(); ++i) {
            auto& cell = candidate[i];
            if (cell.solid) continue;
            for (std::uint32_t s = 0; s < _speciesCount; ++s) {
                const auto& rule = rules[s];
                const auto thresholdHot = rule.evaporateAbove * cell.heatCapacity;
                const auto thresholdCold = rule.condenseBelow * cell.heatCapacity;
                if (cell.heat > thresholdHot && cell.liquid[s]) {
                    const auto units = std::uint32_t(std::min({
                        std::uint64_t(cell.liquid[s]), std::uint64_t(maxMass - gasTotal[i]),
                        std::uint64_t(rule.maxUnitsPerCell),
                        std::uint64_t((cell.heat - thresholdHot) / rule.latentEnergy),
                        std::uint64_t((cell.heat + maxHeat) / rule.latentEnergy)}));
                    cell.liquid[s] -= units; cell.gas[s] += units;
                    liquidTotal[i] -= units; gasTotal[i] += units;
                    cell.heat -= std::int64_t(units) * rule.latentEnergy;
                    report.evaporated[s] += units;
                } else if (cell.heat < thresholdCold && cell.gas[s]) {
                    const auto units = std::uint32_t(std::min({
                        std::uint64_t(cell.gas[s]), std::uint64_t(maxMass - liquidTotal[i]),
                        std::uint64_t(rule.maxUnitsPerCell),
                        std::uint64_t((thresholdCold - cell.heat) / rule.latentEnergy),
                        std::uint64_t((maxHeat - cell.heat) / rule.latentEnergy)}));
                    cell.gas[s] -= units; cell.liquid[s] += units;
                    gasTotal[i] -= units; liquidTotal[i] += units;
                    cell.heat += std::int64_t(units) * rule.latentEnergy;
                    report.condensed[s] += units;
                }
            }
        }
        for (std::size_t i = 0; i < count && !reactions.empty(); ++i) {
            auto& cell = candidate[i];
            if (cell.solid) continue;
            for (std::size_t r = 0; r < reactions.size(); ++r) {
                const auto& reaction = reactions[r];
                std::uint32_t times = reaction.maxReactionsPerCell;
                std::int32_t gasChange = 0, liquidChange = 0;
                std::int64_t latentChange = 0;
                const auto visit = [&](const MixtureReactionTerm2D& term,
                                       std::int32_t sign) {
                    if (!term.speciesId) return;
                    std::uint32_t slot = 0;
                    while (_speciesIds[slot] != term.speciesId) ++slot;
                    const auto amount = std::int32_t(term.units) * sign;
                    if (term.phase == MixturePhase2D::Gas) {
                        gasChange += amount;
                        if (!rules.empty()) latentChange +=
                            std::int64_t(amount) * rules[slot].latentEnergy;
                    } else liquidChange += amount;
                    if (sign < 0) times = std::min(times,
                        (term.phase == MixturePhase2D::Gas ? cell.gas[slot] :
                            cell.liquid[slot]) / term.units);
                };
                for (const auto& term : reaction.inputs) visit(term,-1);
                for (const auto& term : reaction.outputs) visit(term,1);
                if (gasChange > 0) times = std::min(times,
                    (maxMass - gasTotal[i]) / std::uint32_t(gasChange));
                if (liquidChange > 0) times = std::min(times,
                    (maxMass - liquidTotal[i]) / std::uint32_t(liquidChange));
                const auto heatPerRun = reaction.heatPerReaction - latentChange;
                if (heatPerRun > 0) times = std::uint32_t(std::min(
                    std::int64_t(times), (maxHeat - cell.heat) / heatPerRun));
                if (heatPerRun < 0) times = std::uint32_t(std::min(
                    std::int64_t(times), (cell.heat + maxHeat) / -heatPerRun));
                if (!times) continue;
                const auto chemicalHeat = std::int64_t(times) *
                    reaction.heatPerReaction;
                if (!addChecked(report.reactionHeat,chemicalHeat))
                    return fail(MatterError2D::Conservation);
                for (const auto& term : reaction.inputs) {
                    if (!term.speciesId) continue;
                    std::uint32_t slot = 0;
                    while (_speciesIds[slot] != term.speciesId) ++slot;
                    (term.phase == MixturePhase2D::Gas ? cell.gas[slot] :
                        cell.liquid[slot]) -= term.units * times;
                    report.speciesDelta[slot] -=
                        std::int64_t(term.units) * times;
                }
                for (const auto& term : reaction.outputs) {
                    if (!term.speciesId) continue;
                    std::uint32_t slot = 0;
                    while (_speciesIds[slot] != term.speciesId) ++slot;
                    (term.phase == MixturePhase2D::Gas ? cell.gas[slot] :
                        cell.liquid[slot]) += term.units * times;
                    report.speciesDelta[slot] +=
                        std::int64_t(term.units) * times;
                }
                gasTotal[i] = std::uint32_t(std::int64_t(gasTotal[i]) +
                    std::int64_t(gasChange) * times);
                liquidTotal[i] = std::uint32_t(std::int64_t(liquidTotal[i]) +
                    std::int64_t(liquidChange) * times);
                cell.heat += std::int64_t(times) * heatPerRun;
                report.reacted[r] += times;
            }
        }
        std::array<std::uint64_t, kMaximumMatterSpecies2D> beforeMass{}, afterMass{};
        std::int64_t beforeEnergy = 0, afterEnergy = 0;
        for (std::size_t i = 0; i < count; ++i) {
            beforeEnergy += _cells[i].heat; afterEnergy += candidate[i].heat;
            if (!validCell(candidate[i])) return fail(MatterError2D::Conservation);
            for (std::uint32_t s = 0; s < _speciesCount; ++s) {
                beforeMass[s] += std::uint64_t(_cells[i].gas[s]) + _cells[i].liquid[s];
                afterMass[s] += std::uint64_t(candidate[i].gas[s]) + candidate[i].liquid[s];
                if (!rules.empty()) {
                    beforeEnergy += std::int64_t(_cells[i].gas[s]) * rules[s].latentEnergy;
                    afterEnergy += std::int64_t(candidate[i].gas[s]) * rules[s].latentEnergy;
                }
            }
            if (candidate[i] == _cells[i]) continue;
            ++report.changedCells;
            const auto x = std::uint32_t(i % _cols), y = std::uint32_t(i / _cols);
            report.dirtyChunks.push_back({std::int32_t(x / MatterGrid2D::kDirtyChunkWidth),
                std::int32_t(y / MatterGrid2D::kDirtyChunkWidth)});
        }
        for (std::uint32_t s = 0; s < _speciesCount; ++s)
            if (std::int64_t(afterMass[s]) - std::int64_t(beforeMass[s]) !=
                report.speciesDelta[s]) return fail(MatterError2D::Conservation);
        if (afterEnergy - beforeEnergy != report.reactionHeat)
            return fail(MatterError2D::Conservation);
        std::sort(report.dirtyChunks.begin(),report.dirtyChunks.end(),lessChunk);
        report.dirtyChunks.erase(std::unique(report.dirtyChunks.begin(),
            report.dirtyChunks.end(),equalChunk),report.dirtyChunks.end());
        _cells.swap(candidate); _tick = nextTick; report.tick = nextTick;
        return report;
    } catch (const std::bad_alloc&) { return fail(MatterError2D::Capacity); }
}

MixtureSnapshot2D MatterMixture2D::snapshot() const {
    return {1,_cols,_rows,_speciesCount,_speciesIds,_tick,_cells};
}
MatterError2D MatterMixture2D::restore(const MixtureSnapshot2D& state) noexcept {
    if (state.schema != 1 || !state.cols || !state.rows ||
        state.cols > MatterGrid2D::kMaxDimension ||
        state.rows > MatterGrid2D::kMaxDimension || !state.speciesCount ||
        state.speciesCount > kMaxSpecies ||
        state.cells.size() != std::size_t(state.cols) * state.rows)
        return MatterError2D::Invalid;
    for (std::uint32_t s = 0; s < kMaxSpecies; ++s)
        if (s < state.speciesCount ?
            (!state.speciesIds[s] || (s && state.speciesIds[s] <= state.speciesIds[s-1])) :
            state.speciesIds[s] != 0) return MatterError2D::Invalid;
    MatterMixture2D staged;
    staged._speciesCount = state.speciesCount;
    for (const auto& cell : state.cells)
        if (!staged.validCell(cell)) return MatterError2D::Invalid;
    try {
        staged._cells = state.cells;
        staged._cols = state.cols; staged._rows = state.rows;
        staged._speciesIds = state.speciesIds; staged._tick = state.tick;
        *this = std::move(staged);
        return MatterError2D::None;
    } catch (const std::bad_alloc&) { return MatterError2D::Capacity; }
}
void MatterMixture2D::swapState(MatterMixture2D& other) noexcept {
    using std::swap;
    swap(_cols,other._cols); swap(_rows,other._rows);
    swap(_speciesCount,other._speciesCount);
    swap(_speciesIds,other._speciesIds); swap(_tick,other._tick);
    _cells.swap(other._cells);
}
std::uint64_t MatterMixture2D::checksum() const noexcept {
    std::uint64_t hash = 14695981039346656037ull;
    const auto append = [&](std::uint64_t value) {
        for (unsigned i = 0; i < 8; ++i) {
            hash ^= std::uint8_t(value >> (8 * i));
            hash *= 1099511628211ull;
        }
    };
    append(_cols); append(_rows); append(_speciesCount); append(_tick);
    for (auto id : _speciesIds) append(id);
    for (const auto& cell : _cells) {
        for (auto value : cell.gas) append(value);
        for (auto value : cell.liquid) append(value);
        append(std::uint64_t(cell.heat)); append(cell.heatCapacity); append(cell.solid ? 1 : 0);
    }
    return hash;
}

} // namespace ayt::ay2d
