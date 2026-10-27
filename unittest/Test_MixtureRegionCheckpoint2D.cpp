#include "AY2D/MixtureRegionCheckpoint2D.h"
#include "AYTest.h"

#include <array>
#include <vector>

using namespace ayt::ay2d;

namespace {
void initialize(MatterMixture2D& grid, std::uint32_t gas) {
    const std::array<std::uint32_t,1> ids{7};
    CHECK(grid.initialize(2,1,ids)==MatterError2D::None);
    MixtureCell2D cell;
    cell.gas[0]=gas;
    CHECK(grid.setCell({0,0},cell)==MatterError2D::None);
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

TEST_SUITE(MixtureRegionCheckpoint2DTests)

TEST_CASE(roundtrip_restores_two_regions_and_scheduler_targets) {
    MatterMixture2D left,right;
    initialize(left,40);
    initialize(right,80);
    const auto leftChecksum=left.checksum(),rightChecksum=right.checksum();
    const std::array<MixtureRegionSaveSource2D,2> sources{{
        {10,3,&left},{20,5,&right}}};
    std::vector<std::uint8_t> bytes;
    CHECK(encodeMixtureRegionCheckpoint2D(sources,bytes)==
          MixtureRegionCheckpointStatus2D::None);
    CHECK(bytes.size()>40);
    std::vector<std::uint8_t> repeat;
    CHECK(encodeMixtureRegionCheckpoint2D(sources,repeat)==
          MixtureRegionCheckpointStatus2D::None);
    CHECK(repeat==bytes);
    initialize(left,1);
    initialize(right,2);
    std::uint64_t leftDesired=0,rightDesired=0;
    const std::array<MixtureRegionRestoreTarget2D,2> targets{{
        {10,&left,&leftDesired},{20,&right,&rightDesired}}};
    CHECK(restoreMixtureRegionCheckpoint2D(bytes,targets)==
          MixtureRegionCheckpointStatus2D::None);
    CHECK(left.checksum()==leftChecksum && right.checksum()==rightChecksum);
    CHECK(leftDesired==3 && rightDesired==5);
}

TEST_CASE(invalid_second_region_preserves_every_target_and_tick) {
    MatterMixture2D left,right;
    initialize(left,40);
    initialize(right,80);
    const std::array<MixtureRegionSaveSource2D,2> sources{{
        {10,3,&left},{20,5,&right}}};
    std::vector<std::uint8_t> bytes;
    CHECK(encodeMixtureRegionCheckpoint2D(sources,bytes)==
          MixtureRegionCheckpointStatus2D::None);
    initialize(left,1);
    initialize(right,2);
    const auto leftBefore=left.checksum(),rightBefore=right.checksum();
    std::uint64_t leftDesired=7,rightDesired=9;
    const std::array<MixtureRegionRestoreTarget2D,2> targets{{
        {10,&left,&leftDesired},{20,&right,&rightDesired}}};
    auto damaged=bytes;
    damaged[damaged.size()-20]^=1;
    CHECK(restoreMixtureRegionCheckpoint2D(damaged,targets)==
          MixtureRegionCheckpointStatus2D::InvalidBytes);
    CHECK(left.checksum()==leftBefore && right.checksum()==rightBefore);
    CHECK(leftDesired==7 && rightDesired==9);
    // Keep the outer record valid while breaking the second embedded snapshot:
    // the first candidate must still never be published.
    damaged=bytes;
    const auto firstLength=std::uint32_t(damaged[28]) |
        (std::uint32_t(damaged[29])<<8) |
        (std::uint32_t(damaged[30])<<16) |
        (std::uint32_t(damaged[31])<<24);
    const auto secondPayload=32u+firstLength+20u;
    CHECK(secondPayload+8<damaged.size());
    damaged[secondPayload+8]^=1;
    repairChecksum(damaged);
    CHECK(restoreMixtureRegionCheckpoint2D(damaged,targets)==
          MixtureRegionCheckpointStatus2D::InvalidBytes);
    CHECK(left.checksum()==leftBefore && right.checksum()==rightBefore);
    CHECK(leftDesired==7 && rightDesired==9);
    damaged=bytes;
    damaged[4]=2;
    repairChecksum(damaged);
    CHECK(restoreMixtureRegionCheckpoint2D(damaged,targets)==
          MixtureRegionCheckpointStatus2D::UnsupportedVersion);
    CHECK(left.checksum()==leftBefore && right.checksum()==rightBefore);
    CHECK(leftDesired==7 && rightDesired==9);
    auto wrongTargets=targets;
    wrongTargets[1].id=21;
    CHECK(restoreMixtureRegionCheckpoint2D(bytes,wrongTargets)==
          MixtureRegionCheckpointStatus2D::InvalidBytes);
    CHECK(left.checksum()==leftBefore && right.checksum()==rightBefore);
    CHECK(leftDesired==7 && rightDesired==9);
}

TEST_CASE(duplicate_owners_and_bad_save_input_do_not_change_output) {
    MatterMixture2D grid;
    initialize(grid,10);
    const std::array<MixtureRegionSaveSource2D,2> duplicateIds{{
        {10,1,&grid},{10,1,&grid}}};
    std::vector<std::uint8_t> bytes{1,2,3};
    CHECK(encodeMixtureRegionCheckpoint2D(duplicateIds,bytes)==
          MixtureRegionCheckpointStatus2D::Invalid);
    CHECK(bytes==std::vector<std::uint8_t>({1,2,3}));
    std::uint64_t a=0,b=0;
    const std::array<MixtureRegionRestoreTarget2D,2> targets{{
        {10,&grid,&a},{20,&grid,&b}}};
    const std::array<MixtureRegionSaveSource2D,2> sources{{
        {10,1,&grid},{20,1,&grid}}};
    CHECK(encodeMixtureRegionCheckpoint2D(sources,bytes)==
          MixtureRegionCheckpointStatus2D::Invalid);
    CHECK(bytes==std::vector<std::uint8_t>({1,2,3}));
    CHECK(restoreMixtureRegionCheckpoint2D(bytes,targets)==
          MixtureRegionCheckpointStatus2D::InvalidBytes);
}

TEST_SUITE_END
