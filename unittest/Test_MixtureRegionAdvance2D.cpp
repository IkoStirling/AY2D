#include "AY2D/MixtureRegionAdvance2D.h"
#include "AYTest.h"

#include <array>

using namespace ayt::ay2d;

namespace {
void initializeRegion(MatterMixture2D& grid, bool filled=false) {
    const std::array<std::uint32_t,1> ids{1};
    CHECK(grid.initialize(2,1,ids)==MatterError2D::None);
    if (filled) {
        MixtureCell2D source;
        source.gas[0]=100;
        CHECK(grid.setCell({0,0},source)==MatterError2D::None);
    }
}
}

TEST_SUITE(MixtureRegionAdvance2DTests)

TEST_CASE(priority_budget_and_lagged_regions_have_deterministic_progress) {
    MatterMixture2D high,medium,low;
    initializeRegion(high,true);
    initializeRegion(medium);
    initializeRegion(low);
    std::array<MixtureRegionAdvanceRequest2D,3> requests{};
    requests[0].id=30; requests[0].grid=&low;
    requests[0].desiredTick=1; requests[0].priority=10;
    requests[1].id=20; requests[1].grid=&high;
    requests[1].desiredTick=2; requests[1].priority=200;
    requests[2].id=10; requests[2].grid=&medium;
    requests[2].desiredTick=1; requests[2].priority=100;
    const auto first=advanceMixtureRegions2D(requests,5,2);
    CHECK(first.error==MixtureRegionAdvanceError2D::None);
    CHECK(first.advanced.size()==1 && first.advanced[0].id==20);
    CHECK(first.advanced[0].steps==2 && first.advanced[0].toTick==2);
    CHECK(first.advanced[0].dirtyChunks.size()==1);
    CHECK(first.spentCellTicks==4 && first.deferredRegions==2);
    CHECK(high.tick()==2 && medium.tick()==0 && low.tick()==0);
    const auto second=advanceMixtureRegions2D(requests,4,2);
    CHECK(second.error==MixtureRegionAdvanceError2D::None);
    CHECK(second.advanced.size()==2);
    CHECK(second.advanced[0].id==10 && second.advanced[1].id==30);
    CHECK(second.spentCellTicks==4 && second.deferredRegions==0);
    CHECK(high.tick()==2 && medium.tick()==1 && low.tick()==1);
}

TEST_CASE(failed_selected_step_rolls_back_other_regions) {
    MatterMixture2D first,second;
    initializeRegion(first,true);
    initializeRegion(second,true);
    const auto checksumFirst=first.checksum();
    const auto checksumSecond=second.checksum();
    std::array<MixtureRegionAdvanceRequest2D,2> requests{};
    requests[0].id=1; requests[0].grid=&first;
    requests[0].desiredTick=1; requests[0].priority=2;
    requests[1].id=2; requests[1].grid=&second;
    requests[1].desiredTick=1; requests[1].priority=1;
    requests[1].gasFlow.bulkPermille=1001;
    const auto failed=advanceMixtureRegions2D(requests,4,1);
    CHECK(failed.error==MixtureRegionAdvanceError2D::StepFailed);
    CHECK(failed.stepError==MatterError2D::Invalid &&
          failed.failingRegionId==2);
    CHECK(failed.advanced.empty() && failed.spentCellTicks==0);
    CHECK(first.tick()==0 && second.tick()==0);
    CHECK(first.checksum()==checksumFirst && second.checksum()==checksumSecond);
    requests[1].gasFlow.bulkPermille=0;
    const auto accepted=advanceMixtureRegions2D(requests,4,1);
    CHECK(accepted.error==MixtureRegionAdvanceError2D::None);
    CHECK(first.tick()==1 && second.tick()==1);
}

TEST_CASE(duplicate_owner_and_insufficient_budget_reject_without_progress) {
    MatterMixture2D grid;
    initializeRegion(grid);
    std::array<MixtureRegionAdvanceRequest2D,2> requests{};
    requests[0].id=1; requests[0].grid=&grid; requests[0].desiredTick=1;
    requests[1].id=2; requests[1].grid=&grid; requests[1].desiredTick=1;
    CHECK(advanceMixtureRegions2D(requests,4,1).error==
          MixtureRegionAdvanceError2D::Invalid);
    CHECK(grid.tick()==0);
    const auto deferred=advanceMixtureRegions2D(
        std::span<const MixtureRegionAdvanceRequest2D>(requests.data(),1),1,1);
    CHECK(deferred.error==MixtureRegionAdvanceError2D::Budget);
    CHECK(deferred.deferredRegions==1 && deferred.advanced.empty());
    CHECK(grid.tick()==0);
}

TEST_CASE(region_advance_passes_optional_heat_advection_to_simulation) {
    MatterMixture2D grid;
    initializeRegion(grid,true);
    auto hot=*grid.cell({0,0});
    hot.heat=800;
    CHECK(grid.setCell({0,0},hot)==MatterError2D::None);
    MixtureMembrane2D noConduction;
    noConduction.a={0,0}; noConduction.b={1,0};
    noConduction.heatPermille=0;
    const std::array membranes{noConduction};
    MixtureRegionAdvanceRequest2D request;
    request.id=1; request.grid=&grid; request.desiredTick=1;
    request.membranes=membranes;
    request.heatAdvection.permille=1000;
    const std::array requests{request};
    const auto result=advanceMixtureRegions2D(requests,2,1);
    CHECK(result.error==MixtureRegionAdvanceError2D::None);
    CHECK(grid.cell({0,0})->heat==704);
    CHECK(grid.cell({1,0})->heat==96);
}

TEST_SUITE_END
