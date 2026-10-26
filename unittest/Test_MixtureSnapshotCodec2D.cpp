#include "AY2D/MixtureSnapshotCodec2D.h"
#include "AYTest.h"

#include <array>
#include <vector>

using namespace ayt::ay2d;
namespace {
MixtureSnapshot2D sample() {
    MatterMixture2D matter;
    const std::array<std::uint32_t,2> ids{11,22};
    CHECK(matter.initialize(4,4,ids)==MatterError2D::None);
    MixtureCell2D gas; gas.gas[0]=25; gas.heat=75; gas.heatCapacity=3;
    MixtureCell2D liquid; liquid.liquid[1]=40; liquid.heat=-20;
    CHECK(matter.setCell({1,0},gas)==MatterError2D::None);
    CHECK(matter.setCell({3,3},liquid)==MatterError2D::None);
    MixtureCell2D wall; wall.solid=true;
    CHECK(matter.setCell({0,3},wall)==MatterError2D::None);
    auto snapshot=matter.snapshot();
    snapshot.tick=42;
    return snapshot;
}
void repairChecksum(std::vector<std::uint8_t>& bytes) {
    std::uint64_t hash=14695981039346656037ull;
    for (std::size_t i=0;i<bytes.size()-8;++i) {
        hash^=bytes[i]; hash*=1099511628211ull;
    }
    for (unsigned i=0;i<8;++i)
        bytes[bytes.size()-8+i]=static_cast<std::uint8_t>(hash>>(8*i));
}
}
TEST_SUITE(MixtureSnapshotCodec2DTests)
TEST_CASE(sparse_roundtrip_preserves_cells_tick_and_canonical_bytes) {
    const auto original=sample();
    std::vector<std::uint8_t> bytes;
    CHECK(encodeMixtureSnapshot2D(original,bytes)==MixtureSnapshotCodecStatus2D::None);
    CHECK(bytes.size()<16u*45u);
    MixtureSnapshot2D decoded;
    CHECK(decodeMixtureSnapshot2D(bytes,decoded)==MixtureSnapshotCodecStatus2D::None);
    CHECK_INT_EQ(decoded.cols,4);
    CHECK_INT_EQ(decoded.rows,4);
    CHECK(decoded.speciesIds==original.speciesIds);
    CHECK(decoded.cells==original.cells);
    CHECK_INT_EQ(decoded.tick,original.tick);
    std::vector<std::uint8_t> repeat;
    CHECK(encodeMixtureSnapshot2D(decoded,repeat)==MixtureSnapshotCodecStatus2D::None);
    CHECK(repeat==bytes);
}
TEST_CASE(invalid_snapshot_and_corrupt_bytes_preserve_previous_output) {
    auto original=sample();
    std::vector<std::uint8_t> bytes{7,8,9};
    original.speciesIds[1]=original.speciesIds[0];
    CHECK(encodeMixtureSnapshot2D(original,bytes)==
          MixtureSnapshotCodecStatus2D::InvalidSnapshot);
    CHECK_INT_EQ(bytes.size(),3);
    CHECK_INT_EQ(bytes[0],7);
    original=sample();
    CHECK(encodeMixtureSnapshot2D(original,bytes)==MixtureSnapshotCodecStatus2D::None);
    MixtureSnapshot2D destination=original;
    destination.cols=123;
    auto corrupt=bytes;
    corrupt[20]^=1;
    CHECK(decodeMixtureSnapshot2D(corrupt,destination)==
          MixtureSnapshotCodecStatus2D::InvalidBytes);
    CHECK_INT_EQ(destination.cols,123);
    corrupt=bytes;
    corrupt.pop_back();
    CHECK(decodeMixtureSnapshot2D(corrupt,destination)==
          MixtureSnapshotCodecStatus2D::InvalidBytes);
    CHECK_INT_EQ(destination.cols,123);
    corrupt=bytes;
    corrupt[4]=2;
    repairChecksum(corrupt);
    CHECK(decodeMixtureSnapshot2D(corrupt,destination)==
          MixtureSnapshotCodecStatus2D::UnsupportedVersion);
    CHECK_INT_EQ(destination.cols,123);
}
TEST_SUITE_END
