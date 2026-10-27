#include "AY2D/MixtureFacilityLayoutCheckpoint2D.h"
#include "AYTest.h"

#include <array>

using namespace ayt::ay2d;

namespace {
void sample(MatterMixture2D& matter, FacilityNetwork2D& facility,
            MixtureFacilityLayout2D& layout) {
    const std::array<std::uint32_t, 1> species{11};
    CHECK(matter.initialize(2, 1, species) == MatterError2D::None);
    CHECK(facility.initialize(2, 1) == FacilityError2D::None);
    MixtureCell2D source;
    source.gas[0] = 30;
    source.heat = 60;
    CHECK(matter.setCell({0, 0}, source) == MatterError2D::None);
    FacilityNode2D inlet;
    inlet.id = 10; inlet.cell = {0, 0}; inlet.resource = 11;
    inlet.ports = 2; inlet.storageCapacity = 20; inlet.stored = 10;
    CHECK(facility.upsert(inlet) == FacilityError2D::None);
    FacilityNode2D outlet;
    outlet.id = 20; outlet.cell = {1, 0}; outlet.resource = 11;
    outlet.ports = 8;
    CHECK(facility.upsert(outlet) == FacilityError2D::None);
    layout.directed = true;
    layout.ports = {{20, {1, 0}, 11, MatterFacilityChannel2D::Gas,
                     MatterFacilityDirection2D::Outlet, 20},
                    {10, {0, 0}, 11, MatterFacilityChannel2D::Gas,
                     MatterFacilityDirection2D::Intake, 10}};
    layout.edges = {{10, 20, 20, 2}};
}
}

TEST_SUITE(MixtureFacilityLayoutCheckpoint2DTests)
TEST_CASE(checkpoint_restores_conduit_ports_valve_and_both_owners) {
    MatterMixture2D matter; FacilityNetwork2D facility;
    MixtureFacilityLayout2D layout;
    sample(matter, facility, layout);
    std::vector<std::uint8_t> bytes;
    CHECK(encodeMixtureFacilityLayoutCheckpoint2D(matter, facility,
          layout, bytes) == MixtureFacilityCheckpointStatus2D::None);
    MatterMixture2D restoredMatter; FacilityNetwork2D restoredFacility;
    MixtureFacilityLayout2D restoredLayout;
    CHECK(restoreMixtureFacilityLayoutCheckpoint2D(bytes, restoredMatter,
          restoredFacility, restoredLayout) ==
          MixtureFacilityCheckpointStatus2D::None);
    CHECK_INT_EQ(restoredMatter.checksum(), matter.checksum());
    CHECK_INT_EQ(restoredFacility.checksum(), facility.checksum());
    CHECK(restoredLayout.directed && restoredLayout.gravity.x == 0 &&
          restoredLayout.gravity.y == 1);
    CHECK(restoredLayout.ports.size() == 2 &&
          restoredLayout.ports[0].nodeId == 10 &&
          restoredLayout.ports[1].nodeId == 20);
    CHECK(restoredLayout.edges.size() == 1 &&
          restoredLayout.edges[0].resistance == 2);
    std::vector<std::uint8_t> repeated;
    CHECK(encodeMixtureFacilityLayoutCheckpoint2D(restoredMatter,
          restoredFacility, restoredLayout, repeated) ==
          MixtureFacilityCheckpointStatus2D::None);
    CHECK(repeated == bytes);
    const std::array<MixtureMembrane2D, 1> sealed{{
        {{0, 0}, {1, 0}, 0, 0, 0, 0, 0}}};
    MixtureFacilityOptions2D options;
    options.gravity = restoredLayout.gravity;
    options.directed = restoredLayout.directed;
    options.edges = restoredLayout.edges;
    options.membranes = sealed;
    const auto result = exchangeMixtureFacility2D(restoredMatter,
        restoredFacility, 1, restoredLayout.ports, options);
    CHECK(result.error == MatterFacilityError2D::None);
    CHECK_INT_EQ(result.intake[0], 10);
    CHECK_INT_EQ(result.outlet[0], 20);
    CHECK_INT_EQ(restoredFacility.node(10)->stored, 0);
}

TEST_CASE(invalid_layout_and_corrupt_bytes_leave_every_output_unchanged) {
    MatterMixture2D matter; FacilityNetwork2D facility;
    MixtureFacilityLayout2D layout;
    sample(matter, facility, layout);
    std::vector<std::uint8_t> bytes;
    CHECK(encodeMixtureFacilityLayoutCheckpoint2D(matter, facility,
          layout, bytes) == MixtureFacilityCheckpointStatus2D::None);
    auto invalid = layout;
    invalid.edges[0].toId = 99;
    const auto preserved = bytes;
    CHECK(encodeMixtureFacilityLayoutCheckpoint2D(matter, facility,
          invalid, bytes) == MixtureFacilityCheckpointStatus2D::InvalidState);
    CHECK(bytes == preserved);
    invalid = layout;
    invalid.ports[1].speciesId = 99;
    CHECK(encodeMixtureFacilityLayoutCheckpoint2D(matter, facility,
          invalid, bytes) == MixtureFacilityCheckpointStatus2D::InvalidState);
    invalid = layout;
    invalid.ports.erase(invalid.ports.begin() + 1);
    invalid.ports[0].speciesId = 11;
    auto unbound = *facility.node(10);
    unbound.resource = 22;
    CHECK(facility.upsert(unbound) == FacilityError2D::None);
    CHECK(encodeMixtureFacilityLayoutCheckpoint2D(matter, facility,
          invalid, bytes) == MixtureFacilityCheckpointStatus2D::InvalidState);
    unbound.resource = 11;
    CHECK(facility.upsert(unbound) == FacilityError2D::None);
    auto corrupt = bytes;
    corrupt[corrupt.size() - 12] ^= 1;
    const auto matterHash = matter.checksum(), facilityHash = facility.checksum();
    CHECK(restoreMixtureFacilityLayoutCheckpoint2D(corrupt, matter,
          facility, layout) == MixtureFacilityCheckpointStatus2D::InvalidBytes);
    CHECK_INT_EQ(matter.checksum(), matterHash);
    CHECK_INT_EQ(facility.checksum(), facilityHash);
    CHECK(layout.ports.size() == 2 && layout.edges.size() == 1);
    auto incompatible = bytes;
    std::uint32_t innerSize = 0;
    for (unsigned i = 0; i < 4; ++i)
        innerSize |= std::uint32_t(incompatible[8 + i]) << (8 * i);
    incompatible[28 + innerSize] = 99; // First port now names a missing node.
    std::uint64_t checksum = 14695981039346656037ull;
    for (std::size_t i = 0; i < incompatible.size() - 8; ++i) {
        checksum ^= incompatible[i];
        checksum *= 1099511628211ull;
    }
    for (unsigned i = 0; i < 8; ++i)
        incompatible[incompatible.size() - 8 + i] =
            std::uint8_t(checksum >> (8 * i));
    CHECK(restoreMixtureFacilityLayoutCheckpoint2D(incompatible, matter,
          facility, layout) == MixtureFacilityCheckpointStatus2D::InvalidState);
    CHECK_INT_EQ(matter.checksum(), matterHash);
    CHECK_INT_EQ(facility.checksum(), facilityHash);
    CHECK(layout.ports.size() == 2 && layout.edges.size() == 1);
}
TEST_SUITE_END
