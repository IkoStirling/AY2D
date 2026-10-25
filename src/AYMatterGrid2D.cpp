#include "AY2D/MatterGrid2D.h"

#include <algorithm>
#include <limits>
#include <new>
#include <utility>

namespace ayt::ay2d {
namespace {
bool validCell(const MatterCell2D& cell) noexcept {
    return cell.gas <= MatterGrid2D::kMaxMass
        && cell.liquid <= MatterGrid2D::kMaxMass
        && cell.heat >= -MatterGrid2D::kMaxHeat
        && cell.heat <= MatterGrid2D::kMaxHeat
        && (!cell.solid || (cell.gas == 0 && cell.liquid == 0));
}
bool lessChunk(ChunkCoord a, ChunkCoord b) noexcept {
    return a.y == b.y ? a.x < b.x : a.y < b.y;
}
bool sameChunk(ChunkCoord a, ChunkCoord b) noexcept {
    return a.x == b.x && a.y == b.y;
}
} // namespace

bool MatterGrid2D::inRange(TileCoord cell) const noexcept {
    return cell.x >= 0 && cell.y >= 0
        && static_cast<std::uint32_t>(cell.x) < _cols
        && static_cast<std::uint32_t>(cell.y) < _rows;
}

MatterError2D MatterGrid2D::initialize(std::uint32_t cols,
    std::uint32_t rows) noexcept {
    if (!cols || !rows || cols > kMaxDimension || rows > kMaxDimension)
        return MatterError2D::Invalid;
    try {
        std::vector<MatterCell2D> cells(
            static_cast<std::size_t>(cols) * rows);
        _cells.swap(cells);
        _cols = cols;
        _rows = rows;
        _tick = 0;
        return MatterError2D::None;
    } catch (const std::bad_alloc&) {
        return MatterError2D::Capacity;
    }
}

MatterError2D MatterGrid2D::setCell(TileCoord cell,
    MatterCell2D state) noexcept {
    if (!inRange(cell) || !validCell(state)) return MatterError2D::Invalid;
    _cells[static_cast<std::size_t>(cell.y) * _cols + cell.x] = state;
    return MatterError2D::None;
}

const MatterCell2D* MatterGrid2D::cell(TileCoord cell) const noexcept {
    return inRange(cell)
        ? &_cells[static_cast<std::size_t>(cell.y) * _cols + cell.x]
        : nullptr;
}

MatterStep2D MatterGrid2D::step(std::uint64_t nextTick,
    TileCoord gravity) noexcept {
    return stepInternal(nextTick, gravity, nullptr);
}

MatterStep2D MatterGrid2D::stepWithPhase(std::uint64_t nextTick,
    TileCoord gravity, MatterPhaseRule2D rule) noexcept {
    return stepInternal(nextTick, gravity, &rule);
}

MatterStep2D MatterGrid2D::stepInternal(std::uint64_t nextTick,
    TileCoord gravity, const MatterPhaseRule2D* rule) noexcept {
    MatterStep2D report;
    report.tick = _tick;
    if (rule && (rule->condenseBelow >= rule->evaporateAbove
        || rule->condenseBelow < -kMaxHeat
        || rule->evaporateAbove > kMaxHeat
        || !rule->latentHeat || rule->latentHeat > kMaxMass
        || !rule->maxUnitsPerCell || rule->maxUnitsPerCell > kMaxMass)) {
        report.error = MatterError2D::Invalid;
        return report;
    }
    if (!_cols || !_rows || (gravity.x != 0 && gravity.y != 0)
        || (gravity.x == 0 && gravity.y == 0)
        || (gravity.x < -1 || gravity.x > 1)
        || (gravity.y < -1 || gravity.y > 1)) {
        report.error = MatterError2D::Invalid;
        return report;
    }
    if (_tick == std::numeric_limits<std::uint64_t>::max()
        || nextTick != _tick + 1) {
        report.error = MatterError2D::InvalidTick;
        return report;
    }
    try {
        const auto count = _cells.size();
        std::vector<std::int64_t> gasDelta(count, 0),
            liquidDelta(count, 0), heatDelta(count, 0);
        auto pair = [&](std::size_t a, std::size_t b, int dx, int dy) {
            const auto& left = _cells[a];
            const auto& right = _cells[b];
            const auto heatDiff = left.heat - right.heat;
            const auto heatFlux = heatDiff / 8;
            heatDelta[a] -= heatFlux;
            heatDelta[b] += heatFlux;
            report.heatMoved += static_cast<std::uint64_t>(
                heatFlux < 0 ? -heatFlux : heatFlux);
            if (left.solid || right.solid) return;

            const auto gasDiff = static_cast<std::int64_t>(left.gas)
                - static_cast<std::int64_t>(right.gas);
            const auto gasFlux = gasDiff / 8;
            gasDelta[a] -= gasFlux;
            gasDelta[b] += gasFlux;
            report.gasMoved += static_cast<std::uint64_t>(
                gasFlux < 0 ? -gasFlux : gasFlux);

            std::int64_t liquidFlux = 0;
            const bool alongGravity = dx == gravity.x && dy == gravity.y;
            const bool againstGravity = dx == -gravity.x && dy == -gravity.y;
            if (alongGravity)
                liquidFlux = std::min(left.liquid, kMaxMass - right.liquid) / 4;
            else if (againstGravity)
                liquidFlux = -static_cast<std::int64_t>(
                    std::min(right.liquid, kMaxMass - left.liquid) / 4);
            else liquidFlux = (static_cast<std::int64_t>(left.liquid)
                - static_cast<std::int64_t>(right.liquid)) / 8;
            liquidDelta[a] -= liquidFlux;
            liquidDelta[b] += liquidFlux;
            report.liquidMoved += static_cast<std::uint64_t>(
                liquidFlux < 0 ? -liquidFlux : liquidFlux);
        };
        for (std::uint32_t y = 0; y < _rows; ++y)
            for (std::uint32_t x = 0; x < _cols; ++x) {
                const auto index = static_cast<std::size_t>(y) * _cols + x;
                if (x + 1 < _cols) pair(index, index + 1, 1, 0);
                if (y + 1 < _rows) pair(index, index + _cols, 0, 1);
            }

        std::vector<MatterCell2D> candidate = _cells;
        std::uint64_t gasBefore = 0, gasAfter = 0;
        std::uint64_t liquidBefore = 0, liquidAfter = 0;
        std::int64_t heatBefore = 0, heatAfter = 0;
        for (std::size_t i = 0; i < count; ++i) {
            gasBefore += _cells[i].gas;
            liquidBefore += _cells[i].liquid;
            heatBefore += _cells[i].heat;
            const auto gas = static_cast<std::int64_t>(_cells[i].gas) + gasDelta[i];
            const auto liquid = static_cast<std::int64_t>(_cells[i].liquid)
                + liquidDelta[i];
            const auto heat = _cells[i].heat + heatDelta[i];
            if (gas < 0 || gas > kMaxMass || liquid < 0 || liquid > kMaxMass
                || heat < -kMaxHeat || heat > kMaxHeat) {
                report.error = MatterError2D::Conservation;
                return report;
            }
            candidate[i].gas = static_cast<std::uint32_t>(gas);
            candidate[i].liquid = static_cast<std::uint32_t>(liquid);
            candidate[i].heat = heat;
            gasAfter += candidate[i].gas;
            liquidAfter += candidate[i].liquid;
            heatAfter += candidate[i].heat;
        }
        if (gasBefore != gasAfter || liquidBefore != liquidAfter
            || heatBefore != heatAfter) {
            report.error = MatterError2D::Conservation;
            return report;
        }
        if (rule) {
            for (auto& cell : candidate) {
                if (cell.solid) continue;
                if (cell.heat > rule->evaporateAbove && cell.liquid) {
                    const auto energyBudget = static_cast<std::uint64_t>(
                        (cell.heat - rule->evaporateAbove) / rule->latentHeat);
                    const auto units = std::min({
                        static_cast<std::uint64_t>(cell.liquid),
                        static_cast<std::uint64_t>(kMaxMass - cell.gas),
                        static_cast<std::uint64_t>(rule->maxUnitsPerCell),
                        energyBudget});
                    cell.liquid -= static_cast<std::uint32_t>(units);
                    cell.gas += static_cast<std::uint32_t>(units);
                    cell.heat -= static_cast<std::int64_t>(units
                        * rule->latentHeat);
                    report.evaporated += units;
                } else if (cell.heat < rule->condenseBelow && cell.gas) {
                    const auto energyBudget = static_cast<std::uint64_t>(
                        (rule->condenseBelow - cell.heat) / rule->latentHeat);
                    const auto units = std::min({
                        static_cast<std::uint64_t>(cell.gas),
                        static_cast<std::uint64_t>(kMaxMass - cell.liquid),
                        static_cast<std::uint64_t>(rule->maxUnitsPerCell),
                        energyBudget});
                    cell.gas -= static_cast<std::uint32_t>(units);
                    cell.liquid += static_cast<std::uint32_t>(units);
                    cell.heat += static_cast<std::int64_t>(units
                        * rule->latentHeat);
                    report.condensed += units;
                }
            }
            std::uint64_t finalGas = 0, finalLiquid = 0;
            std::int64_t finalHeat = 0;
            for (const auto& cell : candidate) {
                finalGas += cell.gas;
                finalLiquid += cell.liquid;
                finalHeat += cell.heat;
            }
            const auto latent = static_cast<std::int64_t>(rule->latentHeat);
            if (gasBefore + liquidBefore != finalGas + finalLiquid
                || heatBefore + latent * static_cast<std::int64_t>(gasBefore)
                    != finalHeat + latent * static_cast<std::int64_t>(finalGas)) {
                report.error = MatterError2D::Conservation;
                report.evaporated = report.condensed = 0;
                return report;
            }
        }
        for (std::size_t i = 0; i < count; ++i) {
            if (candidate[i] == _cells[i]) continue;
            ++report.changedCells;
            const auto x = static_cast<std::uint32_t>(i % _cols);
            const auto y = static_cast<std::uint32_t>(i / _cols);
            report.dirtyChunks.push_back({
                static_cast<std::int32_t>(x / kDirtyChunkWidth),
                static_cast<std::int32_t>(y / kDirtyChunkWidth)});
        }
        std::sort(report.dirtyChunks.begin(), report.dirtyChunks.end(), lessChunk);
        report.dirtyChunks.erase(std::unique(report.dirtyChunks.begin(),
            report.dirtyChunks.end(), sameChunk), report.dirtyChunks.end());
        _cells.swap(candidate);
        _tick = nextTick;
        report.tick = nextTick;
        return report;
    } catch (const std::bad_alloc&) {
        report.error = MatterError2D::Capacity;
        report.dirtyChunks.clear();
        report.changedCells = 0;
        report.evaporated = report.condensed = 0;
        return report;
    }
}

MatterSnapshot2D MatterGrid2D::snapshot() const {
    return {1, _cols, _rows, _tick, _cells};
}

MatterError2D MatterGrid2D::restore(const MatterSnapshot2D& state) noexcept {
    if (state.schema != 1 || !state.cols || !state.rows
        || state.cols > kMaxDimension || state.rows > kMaxDimension
        || state.cells.size() != static_cast<std::size_t>(state.cols) * state.rows)
        return MatterError2D::Invalid;
    for (const auto& cell : state.cells)
        if (!validCell(cell)) return MatterError2D::Invalid;
    try {
        auto staged = state.cells;
        _cells.swap(staged);
        _cols = state.cols;
        _rows = state.rows;
        _tick = state.tick;
        return MatterError2D::None;
    } catch (const std::bad_alloc&) {
        return MatterError2D::Capacity;
    }
}

void MatterGrid2D::swapState(MatterGrid2D& other) noexcept {
    using std::swap;
    swap(_cols, other._cols);
    swap(_rows, other._rows);
    swap(_tick, other._tick);
    _cells.swap(other._cells);
}

std::uint64_t MatterGrid2D::checksum() const noexcept {
    std::uint64_t hash = 14695981039346656037ull;
    const auto appendByte = [&](std::uint8_t value) {
        hash ^= value;
        hash *= 1099511628211ull;
    };
    const auto append = [&](std::uint64_t value) {
        for (unsigned i = 0; i < 8; ++i)
            appendByte(static_cast<std::uint8_t>(value >> (8 * i)));
    };
    append(_cols); append(_rows); append(_tick);
    for (const auto& cell : _cells) {
        append(cell.gas); append(cell.liquid);
        append(static_cast<std::uint64_t>(cell.heat));
        appendByte(cell.solid ? 1 : 0);
    }
    return hash;
}

} // namespace ayt::ay2d
