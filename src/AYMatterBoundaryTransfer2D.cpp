#include <AY2D/MatterBoundaryTransfer2D.h>

#include <algorithm>
#include <new>

namespace ayt::ay2d {
namespace {
struct Endpoint {
    bool first = true;
    TileCoord coord{};
    MatterCell2D before{}, after{};
};
bool same(TileCoord a, TileCoord b) noexcept {
    return a.x == b.x && a.y == b.y;
}
bool valid(const MatterCell2D& cell) noexcept {
    return cell.gas <= MatterGrid2D::kMaxMass
        && cell.liquid <= MatterGrid2D::kMaxMass
        && cell.heat >= -MatterGrid2D::kMaxHeat
        && cell.heat <= MatterGrid2D::kMaxHeat
        && (!cell.solid || (!cell.gas && !cell.liquid));
}
void orderChunks(std::vector<ChunkCoord>& chunks) {
    std::sort(chunks.begin(), chunks.end(), [](ChunkCoord a, ChunkCoord b) {
        return a.y == b.y ? a.x < b.x : a.y < b.y;
    });
    chunks.erase(std::unique(chunks.begin(), chunks.end(),
        [](ChunkCoord a, ChunkCoord b) {
            return a.x == b.x && a.y == b.y;
        }), chunks.end());
}
} // namespace

MatterBoundaryReport2D transferMatterBoundary2D(MatterGrid2D& first,
    MatterGrid2D& second,
    std::span<const MatterBoundaryTransfer2D> transfers) noexcept {
    MatterBoundaryReport2D report;
    report.tick = first.tick();
    auto fail = [&](MatterError2D error) noexcept {
        report.error = error;
        report.gasMoved = report.liquidMoved = report.heatMoved = 0;
        report.changedFirst = report.changedSecond = 0;
        report.dirtyFirst.clear(); report.dirtySecond.clear();
    };
    if (&first == &second || !first.cols() || !second.cols()
        || transfers.size() > 256) {
        fail(MatterError2D::Invalid);
        return report;
    }
    if (first.tick() != second.tick()) {
        fail(MatterError2D::InvalidTick);
        return report;
    }
    try {
        std::vector<Endpoint> endpoints;
        endpoints.reserve(transfers.size() * 2);
        auto endpoint = [&](bool isFirst, TileCoord coord) -> Endpoint* {
            const auto existing = std::find_if(endpoints.begin(), endpoints.end(),
                [&](const Endpoint& item) {
                    return item.first == isFirst && same(item.coord, coord);
                });
            if (existing != endpoints.end()) return &*existing;
            const auto* cell = (isFirst ? first : second).cell(coord);
            if (!cell) return nullptr;
            endpoints.push_back({isFirst, coord, *cell, *cell});
            return &endpoints.back();
        };
        for (const auto& transfer : transfers) {
            Endpoint* a = endpoint(true, transfer.firstCell);
            if (!a) { fail(MatterError2D::Invalid); return report; }
            // The vector reserves two endpoints per transfer, so a stays valid.
            Endpoint* b = endpoint(false, transfer.secondCell);
            if (!b) { fail(MatterError2D::Invalid); return report; }
            Endpoint& source = transfer.firstToSecond ? *a : *b;
            Endpoint& destination = transfer.firstToSecond ? *b : *a;
            if ((transfer.gas || transfer.liquid)
                && (source.after.solid || destination.after.solid)) {
                fail(MatterError2D::Invalid);
                return report;
            }
            if (transfer.gas > MatterGrid2D::kMaxMass
                || transfer.liquid > MatterGrid2D::kMaxMass
                || source.after.gas < transfer.gas
                || source.after.liquid < transfer.liquid
                || destination.after.gas > MatterGrid2D::kMaxMass - transfer.gas
                || destination.after.liquid > MatterGrid2D::kMaxMass - transfer.liquid
                || transfer.heat > static_cast<std::uint64_t>(MatterGrid2D::kMaxHeat)
                || source.after.heat < -MatterGrid2D::kMaxHeat
                    + static_cast<std::int64_t>(transfer.heat)
                || destination.after.heat > MatterGrid2D::kMaxHeat
                    - static_cast<std::int64_t>(transfer.heat)) {
                fail(MatterError2D::Capacity);
                return report;
            }
            source.after.gas -= transfer.gas;
            source.after.liquid -= transfer.liquid;
            source.after.heat -= static_cast<std::int64_t>(transfer.heat);
            destination.after.gas += transfer.gas;
            destination.after.liquid += transfer.liquid;
            destination.after.heat += static_cast<std::int64_t>(transfer.heat);
            report.gasMoved += transfer.gas;
            report.liquidMoved += transfer.liquid;
            report.heatMoved += transfer.heat;
        }
        for (const auto& endpoint : endpoints) {
            if (!valid(endpoint.after)) {
                fail(MatterError2D::Capacity);
                return report;
            }
            if (endpoint.before == endpoint.after) continue;
            auto& changed = endpoint.first ? report.changedFirst : report.changedSecond;
            auto& dirty = endpoint.first ? report.dirtyFirst : report.dirtySecond;
            ++changed;
            dirty.push_back({endpoint.coord.x / static_cast<int>(MatterGrid2D::kDirtyChunkWidth),
                endpoint.coord.y / static_cast<int>(MatterGrid2D::kDirtyChunkWidth)});
        }
        orderChunks(report.dirtyFirst);
        orderChunks(report.dirtySecond);
        for (const auto& endpoint : endpoints)
            if (endpoint.before != endpoint.after)
                (void)(endpoint.first ? first : second).setCell(endpoint.coord,
                    endpoint.after);
        return report;
    } catch (const std::bad_alloc&) {
        fail(MatterError2D::Capacity);
        return report;
    }
}
} // namespace ayt::ay2d
