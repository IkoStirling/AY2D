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
bool validId(std::string_view id) noexcept {
    if (id.empty() || id.size() > 256) return false;
    return std::all_of(id.begin(), id.end(), [](unsigned char ch) {
        return ch >= 32 && ch != 127;
    });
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

MatterBoundaryReport2D MatterBoundaryLedger2D::applyOnce(
    std::string_view requestId, std::string_view firstRegion,
    std::string_view secondRegion, MatterGrid2D& first,
    MatterGrid2D& second,
    std::span<const MatterBoundaryTransfer2D> transfers) noexcept {
    MatterBoundaryReport2D report;
    report.tick = first.tick();
    if (!validId(requestId) || !validId(firstRegion)
        || !validId(secondRegion) || firstRegion == secondRegion
        || &first == &second || !first.cols() || !second.cols()
        || transfers.size() > 256) {
        report.error = MatterError2D::Invalid;
        return report;
    }
    if (first.tick() != second.tick()) {
        report.error = MatterError2D::InvalidTick;
        return report;
    }
    try {
        const auto found = _receipts.find(std::string(requestId));
        if (found != _receipts.end()) {
            const auto& receipt = found->second;
            if (receipt.tick != first.tick()) {
                report.error = MatterError2D::InvalidTick;
            } else if (receipt.firstRegion != firstRegion
                || receipt.secondRegion != secondRegion
                || receipt.transfers.size() != transfers.size()
                || !std::equal(receipt.transfers.begin(),
                               receipt.transfers.end(), transfers.begin())) {
                report.error = MatterError2D::Invalid;
            } else {
                report.replayed = true;
            }
            return report;
        }
        if (_receipts.size() >= 4096) {
            report.error = MatterError2D::Capacity;
            return report;
        }
        MatterBoundaryReceipt2D receipt;
        receipt.requestId = requestId;
        receipt.firstRegion = firstRegion;
        receipt.secondRegion = secondRegion;
        receipt.tick = first.tick();
        receipt.transfers.assign(transfers.begin(), transfers.end());
        const auto [inserted, fresh] = _receipts.emplace(receipt.requestId,
                                                          std::move(receipt));
        if (!fresh) {
            report.error = MatterError2D::Invalid;
            return report;
        }
        report = transferMatterBoundary2D(first, second, transfers);
        if (report.error != MatterError2D::None) _receipts.erase(inserted);
        return report;
    } catch (const std::bad_alloc&) {
        report.error = MatterError2D::Capacity;
        return report;
    }
}

MatterBoundaryLedgerSnapshot2D MatterBoundaryLedger2D::snapshot() const {
    MatterBoundaryLedgerSnapshot2D value;
    value.receipts.reserve(_receipts.size());
    for (const auto& [id, receipt] : _receipts) {
        (void)id;
        value.receipts.push_back(receipt);
    }
    return value;
}

bool MatterBoundaryLedger2D::restore(
    const MatterBoundaryLedgerSnapshot2D& snapshot) {
    if (snapshot.schema != 1 || snapshot.receipts.size() > 4096) return false;
    try {
        std::map<std::string, MatterBoundaryReceipt2D> staged;
        for (const auto& receipt : snapshot.receipts) {
            if (!validId(receipt.requestId)
                || !validId(receipt.firstRegion)
                || !validId(receipt.secondRegion)
                || receipt.firstRegion == receipt.secondRegion
                || receipt.transfers.size() > 256
                || std::any_of(receipt.transfers.begin(), receipt.transfers.end(),
                    [](const MatterBoundaryTransfer2D& transfer) {
                        return transfer.firstCell.x < 0 || transfer.firstCell.y < 0
                            || transfer.secondCell.x < 0 || transfer.secondCell.y < 0
                            || transfer.gas > MatterGrid2D::kMaxMass
                            || transfer.liquid > MatterGrid2D::kMaxMass
                            || transfer.heat > static_cast<std::uint64_t>(
                                MatterGrid2D::kMaxHeat);
                    })
                || !staged.emplace(receipt.requestId, receipt).second)
                return false;
        }
        _receipts.swap(staged);
        return true;
    } catch (const std::bad_alloc&) {
        return false;
    }
}

void MatterBoundaryLedger2D::forgetBeforeTick(std::uint64_t beforeTick) noexcept {
    for (auto it = _receipts.begin(); it != _receipts.end();) {
        if (it->second.tick < beforeTick) it = _receipts.erase(it);
        else ++it;
    }
}
} // namespace ayt::ay2d
