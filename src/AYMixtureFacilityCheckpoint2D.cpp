#include "AY2D/MixtureFacilityCheckpoint2D.h"

#include "AY2D/MixtureSnapshotCodec2D.h"

#include <bit>
#include <limits>
#include <new>

namespace ayt::ay2d {
namespace {
constexpr std::uint32_t kMaximumBytes = 65u * 1024u * 1024u;
constexpr std::size_t kFacilityHeaderBytes = 28;
constexpr std::size_t kNodeBytes = 41;
void put8(std::vector<std::uint8_t>& out, std::uint8_t value) {
    out.push_back(value);
}
void put16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    for (unsigned i=0;i<2;++i) put8(out, static_cast<std::uint8_t>(value>>(8*i)));
}
void put32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (unsigned i=0;i<4;++i) put8(out, static_cast<std::uint8_t>(value>>(8*i)));
}
void put64(std::vector<std::uint8_t>& out, std::uint64_t value) {
    for (unsigned i=0;i<8;++i) put8(out, static_cast<std::uint8_t>(value>>(8*i)));
}
std::uint64_t hashBytes(std::span<const std::uint8_t> bytes) noexcept {
    std::uint64_t value=14695981039346656037ull;
    for (auto byte:bytes) { value^=byte; value*=1099511628211ull; }
    return value;
}
struct Cursor {
    std::span<const std::uint8_t> bytes;
    std::size_t offset=0;
    bool get8(std::uint8_t& value) noexcept {
        if (offset>=bytes.size()) return false;
        value=bytes[offset++]; return true;
    }
    bool get16(std::uint16_t& value) noexcept {
        value=0;
        for (unsigned i=0;i<2;++i) {
            std::uint8_t byte;
            if (!get8(byte)) return false;
            value|=std::uint16_t(byte)<<(8*i);
        }
        return true;
    }
    bool get32(std::uint32_t& value) noexcept {
        value=0;
        for (unsigned i=0;i<4;++i) {
            std::uint8_t byte;
            if (!get8(byte)) return false;
            value|=std::uint32_t(byte)<<(8*i);
        }
        return true;
    }
    bool get64(std::uint64_t& value) noexcept {
        value=0;
        for (unsigned i=0;i<8;++i) {
            std::uint8_t byte;
            if (!get8(byte)) return false;
            value|=std::uint64_t(byte)<<(8*i);
        }
        return true;
    }
};
}

MixtureFacilityCheckpointStatus2D encodeMixtureFacilityCheckpoint2D(
    const MatterMixture2D& matter, const FacilityNetwork2D& facility,
    std::vector<std::uint8_t>& out) noexcept {
    try {
        const auto mixture=matter.snapshot();
        const auto network=facility.snapshot();
        if (!mixture.cols || mixture.cols!=network.cols ||
            mixture.rows!=network.rows || mixture.tick!=network.tick ||
            network.nodes.size()>FacilityNetwork2D::kMaxNodes)
            return MixtureFacilityCheckpointStatus2D::InvalidState;
        for (const auto& node:network.nodes)
            if (node.production || node.demand)
                return MixtureFacilityCheckpointStatus2D::InvalidState;
        std::vector<std::uint8_t> mixtureBytes;
        const auto encoded=encodeMixtureSnapshot2D(mixture,mixtureBytes);
        if (encoded==MixtureSnapshotCodecStatus2D::Capacity)
            return MixtureFacilityCheckpointStatus2D::Capacity;
        if (encoded!=MixtureSnapshotCodecStatus2D::None)
            return MixtureFacilityCheckpointStatus2D::InvalidState;
        const std::size_t facilityBytes=kFacilityHeaderBytes+
            network.nodes.size()*kNodeBytes;
        const std::size_t total=16+mixtureBytes.size()+facilityBytes+8;
        if (total>kMaximumBytes)
            return MixtureFacilityCheckpointStatus2D::Capacity;
        std::vector<std::uint8_t> candidate;
        candidate.reserve(total);
        for (auto byte:{'A','Y','M','F'}) put8(candidate,byte);
        put16(candidate,1);
        put16(candidate,0);
        put32(candidate,static_cast<std::uint32_t>(mixtureBytes.size()));
        put32(candidate,static_cast<std::uint32_t>(facilityBytes));
        candidate.insert(candidate.end(),mixtureBytes.begin(),mixtureBytes.end());
        put32(candidate,network.cols);
        put32(candidate,network.rows);
        put64(candidate,network.tick);
        put64(candidate,network.topologyRevision);
        put32(candidate,static_cast<std::uint32_t>(network.nodes.size()));
        for (const auto& node:network.nodes) {
            put64(candidate,node.id);
            put32(candidate,std::bit_cast<std::uint32_t>(node.cell.x));
            put32(candidate,std::bit_cast<std::uint32_t>(node.cell.y));
            put32(candidate,node.resource);
            put8(candidate,node.ports);
            put32(candidate,node.production);
            put32(candidate,node.demand);
            put32(candidate,node.storageCapacity);
            put32(candidate,node.stored);
            put32(candidate,std::bit_cast<std::uint32_t>(node.priority));
        }
        put64(candidate,hashBytes(candidate));
        out.swap(candidate);
        return MixtureFacilityCheckpointStatus2D::None;
    } catch (const std::bad_alloc&) {
        return MixtureFacilityCheckpointStatus2D::Capacity;
    }
}

MixtureFacilityCheckpointStatus2D restoreMixtureFacilityCheckpoint2D(
    std::span<const std::uint8_t> bytes,
    MatterMixture2D& matter, FacilityNetwork2D& facility) noexcept {
    if (bytes.size()<16+kFacilityHeaderBytes+8 || bytes.size()>kMaximumBytes)
        return MixtureFacilityCheckpointStatus2D::InvalidBytes;
    Cursor hashReader{bytes.last(8)};
    std::uint64_t expectedHash;
    if (!hashReader.get64(expectedHash) ||
        expectedHash!=hashBytes(bytes.first(bytes.size()-8)))
        return MixtureFacilityCheckpointStatus2D::InvalidBytes;
    Cursor cursor{bytes};
    for (auto expected:{'A','Y','M','F'}) {
        std::uint8_t actual;
        if (!cursor.get8(actual) || actual!=expected)
            return MixtureFacilityCheckpointStatus2D::InvalidBytes;
    }
    std::uint16_t version,reserved;
    std::uint32_t mixtureLength,facilityLength;
    if (!cursor.get16(version) || !cursor.get16(reserved) ||
        !cursor.get32(mixtureLength) || !cursor.get32(facilityLength))
        return MixtureFacilityCheckpointStatus2D::InvalidBytes;
    if (version!=1) return MixtureFacilityCheckpointStatus2D::UnsupportedVersion;
    if (reserved || mixtureLength<52+8 ||
        facilityLength<kFacilityHeaderBytes ||
        std::uint64_t(16)+mixtureLength+facilityLength+8!=bytes.size())
        return MixtureFacilityCheckpointStatus2D::InvalidBytes;
    try {
        MixtureSnapshot2D mixture;
        const auto mixtureStatus=decodeMixtureSnapshot2D(
            bytes.subspan(16,mixtureLength),mixture);
        if (mixtureStatus==MixtureSnapshotCodecStatus2D::Capacity)
            return MixtureFacilityCheckpointStatus2D::Capacity;
        if (mixtureStatus!=MixtureSnapshotCodecStatus2D::None)
            return MixtureFacilityCheckpointStatus2D::InvalidBytes;
        cursor.offset=16+mixtureLength;
        FacilitySnapshot2D network;
        std::uint32_t nodeCount;
        if (!cursor.get32(network.cols) || !cursor.get32(network.rows) ||
            !cursor.get64(network.tick) ||
            !cursor.get64(network.topologyRevision) ||
            !cursor.get32(nodeCount) ||
            nodeCount>FacilityNetwork2D::kMaxNodes ||
            facilityLength!=kFacilityHeaderBytes+
                std::size_t(nodeCount)*kNodeBytes)
            return MixtureFacilityCheckpointStatus2D::InvalidBytes;
        network.nodes.reserve(nodeCount);
        for (std::uint32_t i=0;i<nodeCount;++i) {
            FacilityNode2D node;
            std::uint32_t x,y,priority;
            if (!cursor.get64(node.id) || !cursor.get32(x) ||
                !cursor.get32(y) || !cursor.get32(node.resource) ||
                !cursor.get8(node.ports) ||
                !cursor.get32(node.production) || !cursor.get32(node.demand) ||
                !cursor.get32(node.storageCapacity) || !cursor.get32(node.stored) ||
                !cursor.get32(priority) || node.production || node.demand)
                return MixtureFacilityCheckpointStatus2D::InvalidBytes;
            node.cell.x=std::bit_cast<std::int32_t>(x);
            node.cell.y=std::bit_cast<std::int32_t>(y);
            node.priority=std::bit_cast<std::int32_t>(priority);
            network.nodes.push_back(node);
        }
        if (cursor.offset!=bytes.size()-8 ||
            mixture.cols!=network.cols || mixture.rows!=network.rows ||
            mixture.tick!=network.tick)
            return MixtureFacilityCheckpointStatus2D::InvalidBytes;
        MatterMixture2D stagedMatter;
        FacilityNetwork2D stagedFacility;
        const auto matterResult=stagedMatter.restore(mixture);
        const auto facilityResult=stagedFacility.restore(network);
        if (matterResult==MatterError2D::Capacity ||
            facilityResult==FacilityError2D::Capacity)
            return MixtureFacilityCheckpointStatus2D::Capacity;
        if (matterResult!=MatterError2D::None ||
            facilityResult!=FacilityError2D::None)
            return MixtureFacilityCheckpointStatus2D::InvalidState;
        matter.swapState(stagedMatter);
        facility.swapState(stagedFacility);
        return MixtureFacilityCheckpointStatus2D::None;
    } catch (const std::bad_alloc&) {
        return MixtureFacilityCheckpointStatus2D::Capacity;
    }
}
} // namespace ayt::ay2d
