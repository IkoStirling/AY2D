#include "AY2D/MixtureFacilityCheckpoint2D.h"
#include "AYTest.h"

#include <array>
#include <vector>

using namespace ayt::ay2d;
namespace {
void sample(MatterMixture2D& matter, FacilityNetwork2D& facility) {
    const std::array<std::uint32_t,1> ids{11};
    CHECK(matter.initialize(2,1,ids)==MatterError2D::None);
    CHECK(facility.initialize(2,1)==FacilityError2D::None);
    MixtureCell2D cell; cell.gas[0]=30; cell.heat=90;
    CHECK(matter.setCell({0,0},cell)==MatterError2D::None);
    FacilityNode2D inlet;
    inlet.id=10; inlet.cell={0,0}; inlet.resource=11;
    inlet.ports=2; inlet.storageCapacity=20; inlet.stored=10;
    CHECK(facility.upsert(inlet)==FacilityError2D::None);
    FacilityNode2D outlet;
    outlet.id=20; outlet.cell={1,0}; outlet.resource=11; outlet.ports=8;
    CHECK(facility.upsert(outlet)==FacilityError2D::None);
}
}
TEST_SUITE(MixtureFacilityCheckpoint2DTests)
TEST_CASE(checkpoint_roundtrip_restores_both_owners_and_storage) {
    MatterMixture2D matter; FacilityNetwork2D facility;
    sample(matter,facility);
    const auto matterHash=matter.checksum();
    const auto facilityHash=facility.checksum();
    std::vector<std::uint8_t> bytes;
    CHECK(encodeMixtureFacilityCheckpoint2D(matter,facility,bytes)==
          MixtureFacilityCheckpointStatus2D::None);
    MatterMixture2D restoredMatter; FacilityNetwork2D restoredFacility;
    CHECK(restoreMixtureFacilityCheckpoint2D(bytes,restoredMatter,
          restoredFacility)==MixtureFacilityCheckpointStatus2D::None);
    CHECK_INT_EQ(restoredMatter.checksum(),matterHash);
    CHECK_INT_EQ(restoredFacility.checksum(),facilityHash);
    CHECK_INT_EQ(restoredFacility.node(10)->stored,10);
    std::vector<std::uint8_t> repeat;
    CHECK(encodeMixtureFacilityCheckpoint2D(restoredMatter,
          restoredFacility,repeat)==MixtureFacilityCheckpointStatus2D::None);
    CHECK(repeat==bytes);
}
TEST_CASE(checkpoint_rejects_corruption_and_unsynchronized_owners_atomically) {
    MatterMixture2D matter; FacilityNetwork2D facility;
    sample(matter,facility);
    std::vector<std::uint8_t> bytes;
    CHECK(encodeMixtureFacilityCheckpoint2D(matter,facility,bytes)==
          MixtureFacilityCheckpointStatus2D::None);
    MatterMixture2D otherMatter; FacilityNetwork2D otherFacility;
    sample(otherMatter,otherFacility);
    const auto oldMatter=otherMatter.checksum();
    const auto oldFacility=otherFacility.checksum();
    auto corrupt=bytes;
    corrupt[corrupt.size()-12]^=1;
    CHECK(restoreMixtureFacilityCheckpoint2D(corrupt,otherMatter,otherFacility)==
          MixtureFacilityCheckpointStatus2D::InvalidBytes);
    CHECK(otherMatter.checksum()==oldMatter);
    CHECK(otherFacility.checksum()==oldFacility);
    const auto stepped=facility.step(1);
    CHECK(stepped.error==FacilityError2D::None);
    CHECK(encodeMixtureFacilityCheckpoint2D(matter,facility,bytes)==
          MixtureFacilityCheckpointStatus2D::InvalidState);
    CHECK(otherMatter.checksum()==oldMatter);
    CHECK(otherFacility.checksum()==oldFacility);
}
TEST_SUITE_END
