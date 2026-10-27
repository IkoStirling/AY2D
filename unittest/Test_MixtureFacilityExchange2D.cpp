#include "AY2D/MixtureFacilityExchange2D.h"
#include "AYTest.h"
#include <array>

using namespace ayt::ay2d;
namespace {
FacilityNode2D conduit(std::uint64_t id,std::int32_t x,
                       std::uint32_t resource,std::uint8_t ports) {
    FacilityNode2D node;
    node.id=id; node.cell={x,0}; node.resource=resource; node.ports=ports;
    return node;
}
std::array<MixtureFacilityPort2D,4> ports(std::uint32_t firstOutlet=20) {
    return {{{10,{0,0},11,MatterFacilityChannel2D::Gas,
                 MatterFacilityDirection2D::Intake,20},
             {20,{1,0},11,MatterFacilityChannel2D::Gas,
                 MatterFacilityDirection2D::Outlet,firstOutlet},
             {30,{2,0},22,MatterFacilityChannel2D::Liquid,
                 MatterFacilityDirection2D::Intake,10},
             {40,{3,0},22,MatterFacilityChannel2D::Liquid,
                 MatterFacilityDirection2D::Outlet,10}}};
}
void setup(MatterMixture2D& matter,FacilityNetwork2D& facility) {
    const std::array<std::uint32_t,2> species{11,22};
    CHECK(matter.initialize(4,1,species)==MatterError2D::None);
    CHECK(facility.initialize(4,1)==FacilityError2D::None);
    MixtureCell2D gas; gas.gas[0]=100; gas.heat=200;
    MixtureCell2D liquid; liquid.liquid[1]=80; liquid.heat=100;
    CHECK(matter.setCell({0,0},gas)==MatterError2D::None);
    CHECK(matter.setCell({2,0},liquid)==MatterError2D::None);
    CHECK(facility.upsert(conduit(10,0,11,2))==FacilityError2D::None);
    CHECK(facility.upsert(conduit(20,1,11,8))==FacilityError2D::None);
    CHECK(facility.upsert(conduit(30,2,22,2))==FacilityError2D::None);
    CHECK(facility.upsert(conduit(40,3,22,8))==FacilityError2D::None);
}
}
TEST_SUITE(MixtureFacilityExchange2DSuite)
TEST_CASE(two_substances_route_without_cross_contamination_or_partial_commit) {
    MatterMixture2D matter; FacilityNetwork2D facility;
    setup(matter,facility);
    const auto oldMatter=matter.checksum(),oldFacility=facility.checksum();
    const auto shortOutlet=ports(5);
    const auto failed=exchangeMixtureFacility2D(matter,facility,1,shortOutlet);
    CHECK(failed.error==MatterFacilityError2D::Imbalanced);
    CHECK(matter.checksum()==oldMatter && facility.checksum()==oldFacility);
    MixtureFacilityOptions2D options; options.heatPerUnit=3;
    const auto balanced=ports();
    const auto result=exchangeMixtureFacility2D(matter,facility,1,balanced,options);
    CHECK(result.error==MatterFacilityError2D::None);
    CHECK(result.intake[0]==20 && result.outlet[0]==20);
    CHECK(result.intake[1]==10 && result.outlet[1]==10);
    CHECK(result.conduitHeatMoved==90);
    CHECK(matter.tick()==1 && facility.tick()==1);
    std::uint64_t gas=0,liquid=0; std::int64_t heat=0;
    for (int x=0;x<4;++x) {
        const auto& cell=*matter.cell({x,0});
        gas+=cell.gas[0]; liquid+=cell.liquid[1]; heat+=cell.heat;
        CHECK(cell.gas[1]==0 && cell.liquid[0]==0);
    }
    CHECK(gas==100 && liquid==80 && heat==300);
    CHECK(facility.node(10)->production==0 && facility.node(20)->demand==0);
    CHECK(result.dirtyChunks.size()==1);
    CHECK(exchangeMixtureFacility2D(matter,facility,1,balanced).error==
          MatterFacilityError2D::InvalidTick);
    MatterMixture2D restoredMatter; FacilityNetwork2D restoredFacility;
    CHECK(restoredMatter.restore(matter.snapshot())==MatterError2D::None);
    CHECK(restoredFacility.restore(facility.snapshot())==FacilityError2D::None);
    CHECK(exchangeMixtureFacility2D(matter,facility,2,balanced,options).error==
          MatterFacilityError2D::None);
    CHECK(exchangeMixtureFacility2D(restoredMatter,restoredFacility,2,balanced,options).error==
          MatterFacilityError2D::None);
    CHECK(restoredMatter.checksum()==matter.checksum());
    CHECK(restoredFacility.checksum()==facility.checksum());
}
TEST_CASE(gas_flow_option_reaches_joint_matter_step) {
    MatterMixture2D matter; FacilityNetwork2D facility;
    setup(matter,facility);
    MixtureCell2D equalPressure;
    equalPressure.gas[1]=100;
    CHECK(matter.setCell({1,0},equalPressure)==MatterError2D::None);
    auto third=*matter.cell({2,0});
    third.gas[1]=100;
    CHECK(matter.setCell({2,0},third)==MatterError2D::None);
    CHECK(matter.setCell({3,0},equalPressure)==MatterError2D::None);
    MixtureFacilityOptions2D options;
    options.gasFlow={1000,0};
    const auto result=exchangeMixtureFacility2D(matter,facility,1,ports(),options);
    CHECK(result.error==MatterFacilityError2D::None);
    CHECK(result.matter.gasMoved[0]==0 && result.matter.gasMoved[1]==0);
    CHECK(matter.cell({0,0})->gas[0]==80);
    CHECK(matter.cell({1,0})->gas[0]==20 && matter.cell({1,0})->gas[1]==100);
}
TEST_CASE(heat_advection_option_reaches_joint_natural_step) {
    MatterMixture2D matter; FacilityNetwork2D facility;
    setup(matter,facility);
    std::array<MixtureMembrane2D,3> membranes{};
    for (int x=0;x<3;++x) {
        membranes[x].a={x,0}; membranes[x].b={x+1,0};
        membranes[x].heatPermille=0;
    }
    MixtureFacilityOptions2D options;
    options.membranes=membranes;
    options.heatAdvection.permille=1000;
    const auto result=exchangeMixtureFacility2D(matter,facility,1,ports(),options);
    CHECK(result.error==MatterFacilityError2D::None);
    CHECK(result.matter.gasMoved[0]==12);
    CHECK(result.matter.liquidMoved[1]==20);
    CHECK(result.matter.heatMoved==49);
}
TEST_CASE(invalid_species_resource_and_heat_cannot_mutate_owners) {
    MatterMixture2D matter; FacilityNetwork2D facility;
    setup(matter,facility);
    const auto oldMatter=matter.checksum();
    auto bad=ports(); bad[2].speciesId=99;
    CHECK(exchangeMixtureFacility2D(matter,facility,1,bad).error==
          MatterFacilityError2D::Invalid);
    bad=ports(); bad[2].cell={1,0};
    CHECK(exchangeMixtureFacility2D(matter,facility,1,bad).error==
          MatterFacilityError2D::Invalid);
    auto second=*facility.node(30); second.resource=11;
    CHECK(facility.upsert(second)==FacilityError2D::None);
    const auto revisedFacility=facility.checksum();
    CHECK(exchangeMixtureFacility2D(matter,facility,1,ports()).error==
          MatterFacilityError2D::Invalid);
    CHECK(matter.checksum()==oldMatter && facility.checksum()==revisedFacility);
    second.resource=22;
    CHECK(facility.upsert(second)==FacilityError2D::None);
    const auto restoredFacility=facility.checksum();
    MixtureFacilityOptions2D options; options.heatPerUnit=1'000'001;
    CHECK(exchangeMixtureFacility2D(matter,facility,1,ports(),options).error==
          MatterFacilityError2D::Invalid);
    CHECK(matter.checksum()==oldMatter && facility.checksum()==restoredFacility);
    options.heatPerUnit=0;
    options.gasFlow.bulkPermille=1001;
    const auto invalidGas=exchangeMixtureFacility2D(matter,facility,1,ports(),options);
    CHECK(invalidGas.error==MatterFacilityError2D::Matter);
    CHECK(invalidGas.matter.error==MatterError2D::Invalid);
    CHECK(matter.checksum()==oldMatter && facility.checksum()==restoredFacility);
}
TEST_CASE(directed_valves_gate_each_substance_before_atomic_publication) {
    MatterMixture2D matter; FacilityNetwork2D facility;
    setup(matter,facility);
    const auto oldMatter=matter.checksum(),oldFacility=facility.checksum();
    const std::array reverse{FacilityTransportEdge2D{20,10,20},
                             FacilityTransportEdge2D{40,30,10}};
    MixtureFacilityOptions2D options;
    options.directed=true; options.edges=reverse;
    CHECK(exchangeMixtureFacility2D(matter,facility,1,ports(),options).error==
          MatterFacilityError2D::Imbalanced);
    CHECK(matter.checksum()==oldMatter && facility.checksum()==oldFacility);
    const std::array forward{FacilityTransportEdge2D{10,20,20},
                             FacilityTransportEdge2D{30,40,10}};
    options.edges=forward;
    const auto accepted=exchangeMixtureFacility2D(matter,facility,1,ports(),options);
    CHECK(accepted.error==MatterFacilityError2D::None);
    CHECK(accepted.intake[0]==20 && accepted.intake[1]==10);
    CHECK(matter.tick()==1 && facility.tick()==1);
}
TEST_CASE(membranes_block_natural_leakage_while_conduit_pumps) {
    MatterMixture2D matter; FacilityNetwork2D facility;
    setup(matter,facility);
    const std::array<MixtureMembrane2D,3> barriers{{
        {{0,0},{1,0},0,0,0,0,0},
        {{1,0},{2,0},0,0,0,0,0},
        {{2,0},{3,0},0,0,0,0,0}}};
    MixtureFacilityOptions2D options;
    options.membranes=barriers;
    const auto result=exchangeMixtureFacility2D(
        matter,facility,1,ports(),options);
    CHECK(result.error==MatterFacilityError2D::None);
    CHECK(result.matter.gasMoved[0]==0 &&
          result.matter.liquidMoved[1]==0);
    CHECK(result.intake[0]==20 && result.outlet[0]==20);
    CHECK(result.intake[1]==10 && result.outlet[1]==10);
    CHECK(matter.cell({1,0})->gas[0]==20);
    CHECK(matter.cell({3,0})->liquid[1]==10);
}
TEST_CASE(reaction_and_facility_route_share_one_atomic_tick) {
    MatterMixture2D matter; FacilityNetwork2D facility;
    setup(matter,facility);
    const std::array<MixtureMembrane2D,3> barriers{{
        {{0,0},{1,0},0,0,0,0,0},
        {{1,0},{2,0},0,0,0,0,0},
        {{2,0},{3,0},0,0,0,0,0}}};
    MixtureReactionRule2D recipe;
    recipe.id=1;
    recipe.inputs={MixtureReactionTerm2D{11,MixturePhase2D::Gas,1},{}};
    recipe.outputs={MixtureReactionTerm2D{22,MixturePhase2D::Liquid,1},{}};
    recipe.maxReactionsPerCell=5;
    const std::array reactions{recipe};
    MixtureFacilityOptions2D options;
    options.membranes=barriers;
    options.reactions=reactions;
    const auto beforeMatter=matter.checksum(), beforeFacility=facility.checksum();
    CHECK(exchangeMixtureFacility2D(matter,facility,1,ports(5),options).error==
          MatterFacilityError2D::Imbalanced);
    CHECK(matter.checksum()==beforeMatter && facility.checksum()==beforeFacility);
    const auto result=exchangeMixtureFacility2D(matter,facility,1,ports(),options);
    CHECK(result.error==MatterFacilityError2D::None);
    CHECK(result.matter.reacted[0]==5 && result.matter.speciesDelta[0]==-5 &&
          result.matter.speciesDelta[1]==5);
    CHECK(matter.cell({0,0})->gas[0]==75 &&
          matter.cell({0,0})->liquid[1]==5);
    CHECK(matter.cell({1,0})->gas[0]==20 &&
          matter.cell({3,0})->liquid[1]==10);
}
TEST_CASE(buffered_conduit_survives_closed_outlet_and_later_drains) {
    MatterMixture2D matter; FacilityNetwork2D facility;
    const std::array<std::uint32_t,1> species{11};
    CHECK(matter.initialize(2,1,species)==MatterError2D::None);
    CHECK(facility.initialize(2,1)==FacilityError2D::None);
    MixtureCell2D source; source.gas[0]=40;
    CHECK(matter.setCell({0,0},source)==MatterError2D::None);
    auto inlet=conduit(10,0,11,2);
    inlet.storageCapacity=20;
    CHECK(facility.upsert(inlet)==FacilityError2D::None);
    CHECK(facility.upsert(conduit(20,1,11,8))==FacilityError2D::None);
    const std::array<MixtureMembrane2D,1> barriers{{
        {{0,0},{1,0},0,0,0,0,0}}};
    MixtureFacilityOptions2D options; options.membranes=barriers;
    const std::array firstPorts{
        MixtureFacilityPort2D{10,{0,0},11,MatterFacilityChannel2D::Gas,
                              MatterFacilityDirection2D::Intake,20},
        MixtureFacilityPort2D{20,{1,0},11,MatterFacilityChannel2D::Gas,
                              MatterFacilityDirection2D::Outlet,0}};
    const auto first=exchangeMixtureFacility2D(matter,facility,1,firstPorts,options);
    CHECK(first.error==MatterFacilityError2D::None);
    CHECK_INT_EQ(first.intake[0],20);
    CHECK_INT_EQ(first.outlet[0],0);
    CHECK_INT_EQ(first.storedBefore[0],0);
    CHECK_INT_EQ(first.storedAfter[0],20);
    CHECK_INT_EQ(facility.node(10)->stored,20);
    CHECK_INT_EQ(matter.cell({0,0})->gas[0],20);
    const std::array secondPorts{
        MixtureFacilityPort2D{10,{0,0},11,MatterFacilityChannel2D::Gas,
                              MatterFacilityDirection2D::Intake,0},
        MixtureFacilityPort2D{20,{1,0},11,MatterFacilityChannel2D::Gas,
                              MatterFacilityDirection2D::Outlet,20}};
    const auto second=exchangeMixtureFacility2D(matter,facility,2,secondPorts,options);
    CHECK(second.error==MatterFacilityError2D::None);
    CHECK_INT_EQ(second.storedBefore[0],20);
    CHECK_INT_EQ(second.storedAfter[0],0);
    CHECK_INT_EQ(second.outlet[0],20);
    CHECK_INT_EQ(matter.cell({1,0})->gas[0],20);
    CHECK_INT_EQ(facility.node(10)->stored,0);
}
TEST_CASE(buffered_conduit_rejects_spill_and_untracked_heat_atomically) {
    MatterMixture2D matter; FacilityNetwork2D facility;
    const std::array<std::uint32_t,1> species{11};
    CHECK(matter.initialize(2,1,species)==MatterError2D::None);
    CHECK(facility.initialize(2,1)==FacilityError2D::None);
    MixtureCell2D source; source.gas[0]=40;
    CHECK(matter.setCell({0,0},source)==MatterError2D::None);
    auto inlet=conduit(10,0,11,2); inlet.storageCapacity=20;
    CHECK(facility.upsert(inlet)==FacilityError2D::None);
    CHECK(facility.upsert(conduit(20,1,11,8))==FacilityError2D::None);
    const std::array supplied{
        MixtureFacilityPort2D{10,{0,0},11,MatterFacilityChannel2D::Gas,
                              MatterFacilityDirection2D::Intake,30},
        MixtureFacilityPort2D{20,{1,0},11,MatterFacilityChannel2D::Gas,
                              MatterFacilityDirection2D::Outlet,0}};
    const std::array<MixtureMembrane2D,1> barriers{{
        {{0,0},{1,0},0,0,0,0,0}}};
    MixtureFacilityOptions2D options; options.heatPerUnit=1;
    options.membranes=barriers;
    const auto originalMatter=matter.checksum();
    const auto originalFacility=facility.checksum();
    CHECK(exchangeMixtureFacility2D(matter,facility,1,supplied,options).error==
          MatterFacilityError2D::Invalid);
    options.heatPerUnit=0;
    CHECK(exchangeMixtureFacility2D(matter,facility,1,supplied,options).error==
          MatterFacilityError2D::Imbalanced);
    CHECK(matter.checksum()==originalMatter);
    CHECK(facility.checksum()==originalFacility);
}
TEST_SUITE_END
