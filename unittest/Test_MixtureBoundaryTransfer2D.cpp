#include "AY2D/MixtureBoundaryTransfer2D.h"
#include "AYTest.h"

#include <array>

using namespace ayt::ay2d;

TEST_SUITE(MixtureBoundaryTransfer2D)

TEST_CASE(two_regions_transfer_each_species_and_heat_atomically) {
    MatterMixture2D first,second;
    const std::array<std::uint32_t,2> ids{2,5};
    CHECK(first.initialize(2,1,ids)==MatterError2D::None);
    CHECK(second.initialize(2,1,ids)==MatterError2D::None);
    MixtureCell2D source; source.gas={30,20,0,0};
    source.liquid={15,25,0,0}; source.heat=90;
    MixtureCell2D destination; destination.gas={1,2,0,0};
    destination.liquid={3,4,0,0}; destination.heat=10;
    CHECK(first.setCell({1,0},source)==MatterError2D::None);
    CHECK(second.setCell({0,0},destination)==MatterError2D::None);
    MixtureBoundaryTransfer2D request;
    request.source={1,0}; request.destination={0,0};
    request.gas={7,9,0,0}; request.liquid={5,11,0,0}; request.heat=17;
    const auto report=transferMixtureBoundary2D(first,second,std::array{request});
    CHECK(report.error==MatterError2D::None);
    CHECK(report.gasMoved[0]==7 && report.gasMoved[1]==9);
    CHECK(report.liquidMoved[0]==5 && report.liquidMoved[1]==11);
    CHECK(report.heatMoved==17);
    CHECK(first.cell({1,0})->gas[0]==23 && first.cell({1,0})->liquid[1]==14);
    CHECK(second.cell({0,0})->gas[1]==11 && second.cell({0,0})->liquid[0]==8);
    CHECK(first.cell({1,0})->heat==73 && second.cell({0,0})->heat==27);
    CHECK(report.firstDirtyChunks.size()==1 && report.secondDirtyChunks.size()==1);
    CHECK(first.tick()==0 && second.tick()==0);
}

TEST_CASE(late_failure_rolls_back_both_regions_and_cumulative_capacity) {
    MatterMixture2D first,second;
    const std::array<std::uint32_t,2> ids{1,2};
    CHECK(first.initialize(1,1,ids)==MatterError2D::None);
    CHECK(second.initialize(1,1,ids)==MatterError2D::None);
    MixtureCell2D source; source.gas={20,20,0,0};
    MixtureCell2D target; target.gas={999980,0,0,0};
    CHECK(first.setCell({0,0},source)==MatterError2D::None);
    CHECK(second.setCell({0,0},target)==MatterError2D::None);
    const auto beforeFirst=first.checksum(), beforeSecond=second.checksum();
    MixtureBoundaryTransfer2D firstRequest,secondRequest;
    firstRequest.gas={10,0,0,0};
    secondRequest.gas={0,11,0,0};
    const auto failed=transferMixtureBoundary2D(first,second,
        std::array{firstRequest,secondRequest});
    CHECK(failed.error==MatterError2D::Capacity);
    CHECK(first.checksum()==beforeFirst && second.checksum()==beforeSecond);
    CHECK(failed.gasMoved[0]==0 && failed.firstDirtyChunks.empty());
    secondRequest.gas={0,10,0,0};
    const auto success=transferMixtureBoundary2D(first,second,
        std::array{firstRequest,secondRequest});
    CHECK(success.error==MatterError2D::None);
    CHECK(second.cell({0,0})->gas[0]==999990);
    CHECK(second.cell({0,0})->gas[1]==10);
    CHECK(first.cell({0,0})->gas[0]==10 && first.cell({0,0})->gas[1]==10);
}

TEST_CASE(mismatched_catalog_or_tick_and_unsafe_endpoints_are_rejected) {
    MatterMixture2D first,second;
    const std::array<std::uint32_t,2> ids{1,2}, other{1,3};
    CHECK(first.initialize(1,1,ids)==MatterError2D::None);
    CHECK(second.initialize(1,1,other)==MatterError2D::None);
    MixtureBoundaryTransfer2D request; request.gas[0]=1;
    CHECK(transferMixtureBoundary2D(first,second,std::array{request}).error==
          MatterError2D::Invalid);
    CHECK(second.initialize(1,1,ids)==MatterError2D::None);
    CHECK(second.step(1,{0,1}).error==MatterError2D::None);
    CHECK(transferMixtureBoundary2D(first,second,std::array{request}).error==
          MatterError2D::Invalid);
    CHECK(first.step(1,{0,1}).error==MatterError2D::None);
    request.source={-1,0};
    CHECK(transferMixtureBoundary2D(first,second,std::array{request}).error==
          MatterError2D::Invalid);
    request.source={0,0}; request.gas={0,0,1,0};
    CHECK(transferMixtureBoundary2D(first,second,std::array{request}).error==
          MatterError2D::Invalid);
    CHECK(transferMixtureBoundary2D(first,first,std::array{request}).error==
          MatterError2D::Invalid);
}

TEST_SUITE_END
