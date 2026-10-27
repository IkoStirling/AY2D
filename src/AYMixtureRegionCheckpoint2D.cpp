#include "AY2D/MixtureRegionCheckpoint2D.h"
#include "AY2D/MixtureSnapshotCodec2D.h"

#include <array>
#include <utility>

namespace ayt::ay2d {
namespace {
constexpr std::array<std::uint8_t,4> kMagic{'A','Y','R','C'};
constexpr std::size_t kMaxBytes=64u*1024u*1024u;
constexpr std::uint64_t kMaxCells=2'000'000;

void write16(std::vector<std::uint8_t>& bytes,std::uint16_t value) {
    for (unsigned shift=0;shift<16;shift+=8)
        bytes.push_back(std::uint8_t(value>>shift));
}
void write32(std::vector<std::uint8_t>& bytes,std::uint32_t value) {
    for (unsigned shift=0;shift<32;shift+=8)
        bytes.push_back(std::uint8_t(value>>shift));
}
void write64(std::vector<std::uint8_t>& bytes,std::uint64_t value) {
    for (unsigned shift=0;shift<64;shift+=8)
        bytes.push_back(std::uint8_t(value>>shift));
}
std::uint64_t checksum(std::span<const std::uint8_t> bytes) noexcept {
    std::uint64_t hash=14695981039346656037ull;
    for (const auto byte:bytes) { hash^=byte; hash*=1099511628211ull; }
    return hash;
}
struct Reader {
    std::span<const std::uint8_t> bytes;
    std::size_t position=0;
    bool read16(std::uint16_t& value) noexcept {
        if (bytes.size()-position<2) return false;
        value=std::uint16_t(bytes[position]) |
            (std::uint16_t(bytes[position+1])<<8);
        position+=2;
        return true;
    }
    bool read32(std::uint32_t& value) noexcept {
        if (bytes.size()-position<4) return false;
        value=0;
        for (unsigned shift=0;shift<32;shift+=8)
            value|=std::uint32_t(bytes[position++])<<shift;
        return true;
    }
    bool read64(std::uint64_t& value) noexcept {
        if (bytes.size()-position<8) return false;
        value=0;
        for (unsigned shift=0;shift<64;shift+=8)
            value|=std::uint64_t(bytes[position++])<<shift;
        return true;
    }
};
}

MixtureRegionCheckpointStatus2D encodeMixtureRegionCheckpoint2D(
    std::span<const MixtureRegionSaveSource2D> sources,
    std::vector<std::uint8_t>& out) noexcept {
    if (sources.empty() || sources.size()>256)
        return MixtureRegionCheckpointStatus2D::Invalid;
    std::uint64_t totalCells=0,previousId=0;
    for (std::size_t i=0;i<sources.size();++i) {
        const auto& source=sources[i];
        if (!source.id || source.id<=previousId || !source.grid ||
            !source.grid->cols() || !source.grid->rows() ||
            source.desiredTick<source.grid->tick())
            return MixtureRegionCheckpointStatus2D::Invalid;
        for (std::size_t j=0;j<i;++j)
            if (sources[j].grid==source.grid)
                return MixtureRegionCheckpointStatus2D::Invalid;
        previousId=source.id;
        totalCells+=std::uint64_t(source.grid->cols())*source.grid->rows();
        if (totalCells>kMaxCells)
            return MixtureRegionCheckpointStatus2D::Capacity;
    }
    try {
        std::vector<std::uint8_t> candidate;
        candidate.insert(candidate.end(),kMagic.begin(),kMagic.end());
        write16(candidate,1);
        write16(candidate,0);
        write16(candidate,static_cast<std::uint16_t>(sources.size()));
        write16(candidate,0);
        for (const auto& source:sources) {
            std::vector<std::uint8_t> payload;
            const auto status=encodeMixtureSnapshot2D(source.grid->snapshot(),
                                                       payload);
            if (status==MixtureSnapshotCodecStatus2D::Capacity)
                return MixtureRegionCheckpointStatus2D::Capacity;
            if (status!=MixtureSnapshotCodecStatus2D::None)
                return MixtureRegionCheckpointStatus2D::Invalid;
            if (candidate.size()+20u+payload.size()+8u>kMaxBytes)
                return MixtureRegionCheckpointStatus2D::Capacity;
            write64(candidate,source.id);
            write64(candidate,source.desiredTick);
            write32(candidate,static_cast<std::uint32_t>(payload.size()));
            candidate.insert(candidate.end(),payload.begin(),payload.end());
        }
        write64(candidate,checksum(candidate));
        out.swap(candidate);
        return MixtureRegionCheckpointStatus2D::None;
    } catch (...) {
        return MixtureRegionCheckpointStatus2D::Capacity;
    }
}

MixtureRegionCheckpointStatus2D restoreMixtureRegionCheckpoint2D(
    std::span<const std::uint8_t> bytes,
    std::span<const MixtureRegionRestoreTarget2D> targets) noexcept {
    if (bytes.size()<20 || bytes.size()>kMaxBytes ||
        targets.empty() || targets.size()>256)
        return MixtureRegionCheckpointStatus2D::InvalidBytes;
    const auto bodyEnd=bytes.size()-8;
    Reader trailer{bytes.last(8)};
    std::uint64_t savedHash=0;
    if (!trailer.read64(savedHash) || savedHash!=checksum(bytes.first(bodyEnd)))
        return MixtureRegionCheckpointStatus2D::InvalidBytes;
    Reader reader{bytes.first(bodyEnd)};
    for (const auto expected:kMagic)
        if (reader.position>=bodyEnd || bytes[reader.position++]!=expected)
            return MixtureRegionCheckpointStatus2D::InvalidBytes;
    std::uint16_t version=0,reserved=0,count=0,trailingReserved=0;
    if (!reader.read16(version) || !reader.read16(reserved) ||
        !reader.read16(count) || !reader.read16(trailingReserved))
        return MixtureRegionCheckpointStatus2D::InvalidBytes;
    if (version!=1) return MixtureRegionCheckpointStatus2D::UnsupportedVersion;
    if (reserved || trailingReserved || !count || count>256 ||
        count!=targets.size())
        return MixtureRegionCheckpointStatus2D::InvalidBytes;
    for (std::size_t i=0;i<targets.size();++i) {
        if (!targets[i].id || !targets[i].grid || !targets[i].desiredTick ||
            (i && targets[i].id<=targets[i-1].id))
            return MixtureRegionCheckpointStatus2D::Invalid;
        for (std::size_t j=0;j<i;++j)
            if (targets[i].grid==targets[j].grid ||
                targets[i].desiredTick==targets[j].desiredTick)
                return MixtureRegionCheckpointStatus2D::Invalid;
    }
    try {
        struct Stage {
            MatterMixture2D candidate;
            MatterMixture2D* target;
            std::uint64_t* desiredTarget;
            std::uint64_t desired;
        };
        std::vector<Stage> stages;
        stages.reserve(count);
        std::uint64_t totalCells=0,previousId=0;
        for (std::size_t i=0;i<count;++i) {
            std::uint64_t id=0,desired=0;
            std::uint32_t length=0;
            if (!reader.read64(id) || !reader.read64(desired) ||
                !reader.read32(length) || !id || id<=previousId ||
                id!=targets[i].id || length>bodyEnd-reader.position)
                return MixtureRegionCheckpointStatus2D::InvalidBytes;
            previousId=id;
            MixtureSnapshot2D snapshot;
            const auto decoded=decodeMixtureSnapshot2D(
                bytes.subspan(reader.position,length),snapshot);
            if (decoded==MixtureSnapshotCodecStatus2D::Capacity)
                return MixtureRegionCheckpointStatus2D::Capacity;
            if (decoded==MixtureSnapshotCodecStatus2D::UnsupportedVersion)
                return MixtureRegionCheckpointStatus2D::UnsupportedVersion;
            if (decoded!=MixtureSnapshotCodecStatus2D::None ||
                desired<snapshot.tick)
                return MixtureRegionCheckpointStatus2D::InvalidBytes;
            reader.position+=length;
            totalCells+=snapshot.cells.size();
            if (totalCells>kMaxCells)
                return MixtureRegionCheckpointStatus2D::Capacity;
            const auto& target=*targets[i].grid;
            if (target.cols()!=snapshot.cols || target.rows()!=snapshot.rows ||
                target.speciesCount()!=snapshot.speciesCount)
                return MixtureRegionCheckpointStatus2D::Invalid;
            for (std::uint32_t s=0;s<snapshot.speciesCount;++s)
                if (target.speciesIdAt(s)!=snapshot.speciesIds[s])
                    return MixtureRegionCheckpointStatus2D::Invalid;
            MatterMixture2D candidate;
            if (candidate.restore(snapshot)!=MatterError2D::None)
                return MixtureRegionCheckpointStatus2D::InvalidBytes;
            stages.push_back({std::move(candidate),targets[i].grid,
                targets[i].desiredTick,desired});
        }
        if (reader.position!=bodyEnd)
            return MixtureRegionCheckpointStatus2D::InvalidBytes;
        for (auto& stage:stages) {
            stage.target->swapState(stage.candidate);
            *stage.desiredTarget=stage.desired;
        }
        return MixtureRegionCheckpointStatus2D::None;
    } catch (...) {
        return MixtureRegionCheckpointStatus2D::Capacity;
    }
}

} // namespace ayt::ay2d
