#include "AY2D/MatterMixture2D.h"
#include "AYTest.h"

#include <array>

using namespace ayt::ay2d;

TEST_SUITE(MatterMixture2D)

TEST_CASE(two_substances_move_independently_and_conserve_heat) {
    MatterMixture2D grid;
    const std::array<std::uint32_t,2> ids{10,20};
    CHECK(grid.initialize(2,1,ids)==MatterError2D::None);
    MixtureCell2D left,right;
    left.gas={80,0,0,0}; left.liquid={40,0,0,0};
    left.heat=100; left.heatCapacity=2;
    right.gas={0,80,0,0}; right.liquid={0,40,0,0};
    CHECK(grid.setCell({0,0},left)==MatterError2D::None);
    CHECK(grid.setCell({1,0},right)==MatterError2D::None);
    const auto step=grid.step(1,{0,1});
    CHECK(step.error==MatterError2D::None);
    CHECK(step.gasMoved[0]==10 && step.gasMoved[1]==10);
    CHECK(step.liquidMoved[0]==5 && step.liquidMoved[1]==5);
    CHECK(step.heatMoved==6);
    CHECK(grid.cell({0,0})->gas[0]==70);
    CHECK(grid.cell({0,0})->gas[1]==10);
    CHECK(grid.cell({1,0})->gas[0]==10);
    CHECK(grid.cell({1,0})->gas[1]==70);
    CHECK(grid.cell({0,0})->heat==94);
    CHECK(grid.cell({1,0})->heat==6);
    CHECK(step.changedCells==2 && step.dirtyChunks.size()==1);
}

TEST_CASE(conduction_respects_signed_heat_storage_across_multiple_edges) {
    const std::uint32_t species[] = {11, 22};
    constexpr auto limit = MatterGrid2D::kMaxHeat;
    constexpr auto room = limit / 100;
    for (const std::int64_t sign : {-1, 1}) {
        MatterMixture2D grid;
        CHECK(grid.initialize(3, 1, species) == MatterError2D::None);
        MixtureCell2D edge;
        edge.heat = sign * limit;
        MixtureCell2D center = edge;
        center.heatCapacity = 2;
        CHECK(grid.setCell({0, 0}, edge) == MatterError2D::None);
        CHECK(grid.setCell({1, 0}, center) == MatterError2D::None);
        CHECK(grid.setCell({2, 0}, edge) == MatterError2D::None);

        CHECK(grid.step(1, {0, 1}).error == MatterError2D::None);
        CHECK(grid.tick() == 1);
        CHECK(grid.cell({1, 0})->heat == sign * limit);

        center.heat = sign * (limit - room);
        CHECK(grid.setCell({1, 0}, center) == MatterError2D::None);
        const auto step = grid.step(2, {0, 1});
        CHECK(step.error == MatterError2D::None);
        CHECK(step.heatMoved == room);
        CHECK(grid.cell({1, 0})->heat == sign * limit);
        CHECK(grid.cell({0, 0})->heat + grid.cell({1, 0})->heat
            + grid.cell({2, 0})->heat == sign * (3 * limit - room));
    }
}

TEST_CASE(phase_change_uses_heat_capacity_and_preserves_each_species_mass) {
    MatterMixture2D grid;
    const std::array<std::uint32_t,2> ids{1,2};
    CHECK(grid.initialize(1,1,ids)==MatterError2D::None);
    MixtureCell2D cell;
    cell.liquid={10,4,0,0}; cell.heat=100; cell.heatCapacity=2;
    CHECK(grid.setCell({0,0},cell)==MatterError2D::None);
    const std::array<MixturePhaseRule2D,2> rules{{
        {1,10,20,5,20}, {2,0,100,3,20}}};
    const auto result=grid.step(1,{0,1},rules);
    CHECK(result.error==MatterError2D::None);
    CHECK(result.evaporated[0]==10 && result.evaporated[1]==0);
    CHECK(grid.cell({0,0})->gas[0]==10);
    CHECK(grid.cell({0,0})->liquid[0]==0);
    CHECK(grid.cell({0,0})->liquid[1]==4);
    CHECK(grid.cell({0,0})->heat==50);
    CHECK(grid.cell({0,0})->heat + 5*grid.cell({0,0})->gas[0] == 100);
    cell=*grid.cell({0,0}); cell.heat=0;
    CHECK(grid.setCell({0,0},cell)==MatterError2D::None);
    const auto cooled=grid.step(2,{0,1},rules);
    CHECK(cooled.error==MatterError2D::None);
    CHECK(cooled.condensed[0]==4);
    CHECK(grid.cell({0,0})->gas[0]==6);
    CHECK(grid.cell({0,0})->liquid[0]==4);
    CHECK(grid.cell({0,0})->heat==20);
}

TEST_CASE(invalid_rules_capacity_and_snapshots_are_transactional) {
    MatterMixture2D grid;
    const std::array<std::uint32_t,2> ids{3,7};
    CHECK(grid.initialize(2,1,ids)==MatterError2D::None);
    MixtureCell2D cell; cell.gas={900000,100000,0,0}; cell.heat=80;
    CHECK(grid.setCell({0,0},cell)==MatterError2D::None);
    cell.gas={0,0,0,0}; cell.solid=true; cell.heat=0; cell.heatCapacity=4;
    CHECK(grid.setCell({1,0},cell)==MatterError2D::None);
    const auto before=grid.checksum();
    const std::array<MixturePhaseRule2D,2> wrong{{{7,0,10,5,2},{3,0,10,5,2}}};
    CHECK(grid.step(1,{0,1},wrong).error==MatterError2D::Invalid);
    CHECK(grid.step(2,{0,1}).error==MatterError2D::InvalidTick);
    CHECK(grid.checksum()==before && grid.tick()==0);
    const auto moved=grid.step(1,{0,1});
    CHECK(moved.error==MatterError2D::None);
    CHECK(grid.cell({0,0})->gas[0]==900000);
    CHECK(grid.cell({1,0})->gas[0]==0);
    CHECK(moved.heatMoved==10);
    auto saved=grid.snapshot();
    MatterMixture2D restored;
    CHECK(restored.restore(saved)==MatterError2D::None);
    CHECK(restored.checksum()==grid.checksum());
    saved.cells[0].gas[2]=1;
    CHECK(restored.restore(saved)==MatterError2D::Invalid);
    CHECK(restored.checksum()==grid.checksum());
    MixtureCell2D invalid; invalid.gas={900000,200000,0,0};
    CHECK(restored.setCell({0,0},invalid)==MatterError2D::Invalid);
    CHECK(restored.checksum()==grid.checksum());
}

TEST_CASE(authored_membrane_limits_directional_species_flow_and_heat) {
    MatterMixture2D grid;
    const std::array<std::uint32_t,1> ids{1};
    CHECK(grid.initialize(2,1,ids)==MatterError2D::None);
    MixtureCell2D source;
    source.gas[0]=1000; source.liquid[0]=100; source.heat=100;
    CHECK(grid.setCell({0,0},source)==MatterError2D::None);
    const std::array<MixtureMembrane2D,1> membrane{{
        {{0,0},{1,0},7,5,3,2,500}}};
    const auto result=grid.step(1,{0,1},{},membrane);
    CHECK(result.error==MatterError2D::None);
    CHECK(result.gasMoved[0]==7 && result.liquidMoved[0]==3);
    CHECK(result.heatMoved==6);
    CHECK(grid.cell({0,0})->gas[0]==993 &&
          grid.cell({1,0})->gas[0]==7);
    CHECK(grid.cell({0,0})->liquid[0]==97 &&
          grid.cell({1,0})->liquid[0]==3);
    CHECK(grid.cell({0,0})->heat==94 &&
          grid.cell({1,0})->heat==6);

    MatterMixture2D reverse;
    CHECK(reverse.initialize(2,1,ids)==MatterError2D::None);
    CHECK(reverse.setCell({1,0},source)==MatterError2D::None);
    const auto back=reverse.step(1,{0,1},{},membrane);
    CHECK(back.error==MatterError2D::None);
    CHECK(back.gasMoved[0]==5 && back.liquidMoved[0]==2);
    CHECK(reverse.cell({0,0})->gas[0]==5 &&
          reverse.cell({0,0})->liquid[0]==2);
}

TEST_CASE(optional_bulk_gas_transport_carries_donor_composition_and_respects_membranes) {
    const std::array<std::uint32_t,2> ids{10,20};
    MatterMixture2D grid;
    CHECK(grid.initialize(2,1,ids)==MatterError2D::None);
    MixtureCell2D left,right;
    left.gas={800,200,0,0};
    right.gas={800,0,0,0};
    CHECK(grid.setCell({0,0},left)==MatterError2D::None);
    CHECK(grid.setCell({1,0},right)==MatterError2D::None);
    const MixtureGasFlow2D bulkOnly{1000,0};
    const std::array membrane{MixtureMembrane2D{
        {0,0},{1,0},7,0,3,0,1000}};
    const auto constrained=grid.step(1,{0,1},{},membrane,{},bulkOnly);
    CHECK(constrained.error==MatterError2D::None);
    CHECK(constrained.gasMoved[0]==7 && constrained.gasMoved[1]==5);
    CHECK(grid.cell({0,0})->gas[0]==793 && grid.cell({0,0})->gas[1]==195);
    CHECK(grid.cell({1,0})->gas[0]==807 && grid.cell({1,0})->gas[1]==5);
    CHECK(grid.cell({0,0})->gas[0]+grid.cell({1,0})->gas[0]==1600);
    CHECK(grid.cell({0,0})->gas[1]+grid.cell({1,0})->gas[1]==200);

    MatterMixture2D open;
    CHECK(open.initialize(2,1,ids)==MatterError2D::None);
    CHECK(open.setCell({0,0},left)==MatterError2D::None);
    CHECK(open.setCell({1,0},right)==MatterError2D::None);
    const auto moved=open.step(1,{0,1},{},{},{},bulkOnly);
    CHECK(moved.error==MatterError2D::None);
    CHECK(moved.gasMoved[0]==20 && moved.gasMoved[1]==5);
    CHECK(open.cell({0,0})->gas[0]==780 && open.cell({1,0})->gas[0]==820);
    CHECK(open.cell({0,0})->gas[1]==195 && open.cell({1,0})->gas[1]==5);
}

TEST_CASE(gas_flow_rates_validate_atomically_and_default_keeps_diffusion) {
    const std::array<std::uint32_t,2> ids{10,20};
    MatterMixture2D grid;
    CHECK(grid.initialize(2,1,ids)==MatterError2D::None);
    MixtureCell2D left,right;
    left.gas={100,0,0,0}; right.gas={0,100,0,0};
    CHECK(grid.setCell({0,0},left)==MatterError2D::None);
    CHECK(grid.setCell({1,0},right)==MatterError2D::None);
    const auto before=grid.checksum();
    CHECK(grid.step(1,{0,1},{},{},{},{1001,0}).error==MatterError2D::Invalid);
    CHECK(grid.step(1,{0,1},{},{},{},{0,1001}).error==MatterError2D::Invalid);
    CHECK(grid.tick()==0 && grid.checksum()==before);
    CHECK(grid.step(1,{0,1},{},{},{},{0,0}).error==MatterError2D::None);
    CHECK(grid.cell({0,0})->gas[0]==100 && grid.cell({1,0})->gas[0]==0);
    MatterMixture2D normal;
    CHECK(normal.initialize(2,1,ids)==MatterError2D::None);
    CHECK(normal.setCell({0,0},left)==MatterError2D::None);
    CHECK(normal.setCell({1,0},right)==MatterError2D::None);
    CHECK(normal.step(1,{0,1}).error==MatterError2D::None);
    CHECK(normal.cell({0,0})->gas[0]==88 && normal.cell({0,0})->gas[1]==12);
}

TEST_CASE(invalid_membrane_keeps_entire_mixture_tick_unchanged) {
    MatterMixture2D grid;
    const std::array<std::uint32_t,1> ids{1};
    CHECK(grid.initialize(2,1,ids)==MatterError2D::None);
    MixtureCell2D source; source.gas[0]=80;
    CHECK(grid.setCell({0,0},source)==MatterError2D::None);
    const auto before=grid.checksum();
    const std::array<MixtureMembrane2D,2> duplicate{{
        {{0,0},{1,0},0,0,0,0,0},
        {{0,0},{1,0},0,0,0,0,0}}};
    CHECK(grid.step(1,{0,1},{},duplicate).error==MatterError2D::Invalid);
    const std::array<MixtureMembrane2D,1> reversed{{
        {{1,0},{0,0},0,0,0,0,0}}};
    CHECK(grid.step(1,{0,1},{},reversed).error==MatterError2D::Invalid);
    CHECK(grid.checksum()==before && grid.tick()==0);
}

TEST_CASE(stoichiometric_reaction_converts_species_and_accounts_for_chemical_and_latent_heat) {
    MatterMixture2D grid;
    const std::array<std::uint32_t,3> ids{10,20,30};
    CHECK(grid.initialize(1,1,ids)==MatterError2D::None);
    MixtureCell2D initial;
    initial.gas[0]=6; initial.liquid[1]=4;
    CHECK(grid.setCell({0,0},initial)==MatterError2D::None);
    const std::array<MixturePhaseRule2D,3> phase{{
        {10,-100,100,5,1},{20,-100,100,1,1},{30,-100,100,1,1}}};
    MixtureReactionRule2D reaction;
    reaction.id=7;
    reaction.inputs={MixtureReactionTerm2D{10,MixturePhase2D::Gas,1},
                     MixtureReactionTerm2D{20,MixturePhase2D::Liquid,1}};
    reaction.outputs={MixtureReactionTerm2D{30,MixturePhase2D::Gas,2},{}};
    reaction.maxReactionsPerCell=5;
    reaction.heatPerReaction=3;
    const std::array reactions{reaction};
    const auto step=grid.step(1,{0,1},phase,{},reactions);
    CHECK(step.error==MatterError2D::None);
    CHECK(step.reacted[0]==4 && step.reactionHeat==12);
    CHECK(step.speciesDelta[0]==-4 && step.speciesDelta[1]==-4 &&
          step.speciesDelta[2]==8);
    const auto& cell=*grid.cell({0,0});
    CHECK(cell.gas[0]==2 && cell.liquid[1]==0 && cell.gas[2]==8);
    CHECK(cell.heat==24); // 3 chemical + 3 released latent units per run.
    CHECK(step.changedCells==1 && step.dirtyChunks.size()==1);
}

TEST_CASE(reactions_are_bounded_by_inputs_capacity_heat_and_stable_rule_order) {
    MatterMixture2D grid;
    const std::array<std::uint32_t,3> ids{1,2,3};
    CHECK(grid.initialize(1,1,ids)==MatterError2D::None);
    MixtureCell2D initial;
    initial.gas[0]=4;
    initial.heat=MatterGrid2D::kMaxHeat-3;
    CHECK(grid.setCell({0,0},initial)==MatterError2D::None);
    MixtureReactionRule2D first;
    first.id=1;
    first.inputs={MixtureReactionTerm2D{1,MixturePhase2D::Gas,1},{}};
    first.outputs={MixtureReactionTerm2D{2,MixturePhase2D::Gas,1},{}};
    first.maxReactionsPerCell=4;
    first.heatPerReaction=2;
    MixtureReactionRule2D second=first;
    second.id=2;
    second.inputs={MixtureReactionTerm2D{2,MixturePhase2D::Gas,1},{}};
    second.outputs={MixtureReactionTerm2D{3,MixturePhase2D::Gas,1},{}};
    second.heatPerReaction=0;
    const std::array reactions{first,second};
    const auto step=grid.step(1,{0,1},{},{},reactions);
    CHECK(step.error==MatterError2D::None);
    CHECK(step.reacted[0]==1 && step.reacted[1]==1);
    CHECK(grid.cell({0,0})->gas[0]==3 && grid.cell({0,0})->gas[1]==0 &&
          grid.cell({0,0})->gas[2]==1);
    CHECK(grid.cell({0,0})->heat==MatterGrid2D::kMaxHeat-1);
    CHECK(step.speciesDelta[0]==-1 && step.speciesDelta[2]==1);
}

TEST_CASE(invalid_reaction_recipe_preserves_grid_and_tick) {
    MatterMixture2D grid;
    const std::array<std::uint32_t,2> ids{1,2};
    CHECK(grid.initialize(1,1,ids)==MatterError2D::None);
    MixtureCell2D initial; initial.gas[0]=10;
    CHECK(grid.setCell({0,0},initial)==MatterError2D::None);
    MixtureReactionRule2D recipe;
    recipe.id=1;
    recipe.inputs={MixtureReactionTerm2D{1,MixturePhase2D::Gas,1},{}};
    recipe.outputs={MixtureReactionTerm2D{2,MixturePhase2D::Gas,2},{}};
    recipe.maxReactionsPerCell=10;
    const auto before=grid.checksum();
    const std::array badMass{recipe};
    CHECK(grid.step(1,{0,1},{},{},badMass).error==MatterError2D::Invalid);
    recipe.outputs[0].units=1;
    recipe.inputs[0].speciesId=99;
    const std::array badId{recipe};
    CHECK(grid.step(1,{0,1},{},{},badId).error==MatterError2D::Invalid);
    CHECK(grid.checksum()==before && grid.tick()==0);
}

TEST_CASE(reaction_respects_destination_phase_capacity) {
    MatterMixture2D grid;
    const std::array<std::uint32_t,2> ids{1,2};
    CHECK(grid.initialize(1,1,ids)==MatterError2D::None);
    MixtureCell2D initial;
    initial.gas[0]=MatterGrid2D::kMaxMass;
    initial.liquid[1]=8;
    CHECK(grid.setCell({0,0},initial)==MatterError2D::None);
    MixtureReactionRule2D recipe;
    recipe.id=1;
    recipe.inputs={MixtureReactionTerm2D{2,MixturePhase2D::Liquid,1},{}};
    recipe.outputs={MixtureReactionTerm2D{1,MixturePhase2D::Gas,1},{}};
    recipe.maxReactionsPerCell=8;
    const std::array reactions{recipe};
    CHECK(grid.step(1,{0,1},{},{},reactions).reacted[0]==0);
    initial.gas[0]-=2;
    CHECK(grid.setCell({0,0},initial)==MatterError2D::None);
    const auto accepted=grid.step(2,{0,1},{},{},reactions);
    CHECK(accepted.error==MatterError2D::None && accepted.reacted[0]==2);
    CHECK(grid.cell({0,0})->gas[0]==MatterGrid2D::kMaxMass);
    CHECK(grid.cell({0,0})->liquid[1]==6);
}

TEST_CASE(optional_advection_carries_heat_with_actual_gas_and_liquid_mass) {
    const std::array<std::uint32_t,1> ids{7};
    MixtureMembrane2D noConduction;
    noConduction.a={0,0}; noConduction.b={1,0};
    noConduction.heatPermille=0;
    const std::array membranes{noConduction};
    MatterMixture2D gas;
    CHECK(gas.initialize(2,1,ids)==MatterError2D::None);
    MixtureCell2D hot;
    hot.gas[0]=100; hot.heat=800;
    CHECK(gas.setCell({0,0},hot)==MatterError2D::None);
    const auto gasStep=gas.step(1,{0,1},{},membranes,{}, {},{1000});
    CHECK(gasStep.error==MatterError2D::None);
    CHECK(gasStep.gasMoved[0]==12 && gasStep.heatMoved==96);
    CHECK(gas.cell({0,0})->heat==704 && gas.cell({1,0})->heat==96);
    CHECK(gas.cell({0,0})->gas[0]==88 && gas.cell({1,0})->gas[0]==12);
    MatterMixture2D liquid;
    CHECK(liquid.initialize(2,1,ids)==MatterError2D::None);
    hot.gas[0]=0; hot.liquid[0]=80;
    CHECK(liquid.setCell({0,0},hot)==MatterError2D::None);
    const auto liquidStep=liquid.step(1,{1,0},{},membranes,{}, {},{1000});
    CHECK(liquidStep.error==MatterError2D::None);
    CHECK(liquidStep.liquidMoved[0]==20 && liquidStep.heatMoved==200);
    CHECK(liquid.cell({0,0})->heat==600 && liquid.cell({1,0})->heat==200);
    CHECK(liquid.cell({0,0})->liquid[0]==60 &&
          liquid.cell({1,0})->liquid[0]==20);
}

TEST_CASE(invalid_advection_rate_rejects_without_changing_grid) {
    MatterMixture2D grid;
    const std::array<std::uint32_t,1> ids{1};
    CHECK(grid.initialize(2,1,ids)==MatterError2D::None);
    MixtureCell2D cell;
    cell.gas[0]=100; cell.heat=800;
    CHECK(grid.setCell({0,0},cell)==MatterError2D::None);
    const auto before=grid.checksum();
    CHECK(grid.step(1,{0,1},{},{},{},{},{1001}).error==MatterError2D::Invalid);
    CHECK(grid.checksum()==before && grid.tick()==0);
}

TEST_CASE(advection_splits_signed_source_heat_over_multiple_outgoing_edges) {
    MatterMixture2D grid;
    const std::array<std::uint32_t,1> ids{1};
    CHECK(grid.initialize(3,1,ids)==MatterError2D::None);
    MixtureCell2D center;
    center.gas[0]=100; center.heat=-100;
    CHECK(grid.setCell({1,0},center)==MatterError2D::None);
    std::array<MixtureMembrane2D,2> membranes{};
    membranes[0].a={0,0}; membranes[0].b={1,0};
    membranes[1].a={1,0}; membranes[1].b={2,0};
    membranes[0].heatPermille=0;
    membranes[1].heatPermille=0;
    const auto moved=grid.step(1,{0,1},{},membranes,{}, {},{1000});
    CHECK(moved.error==MatterError2D::None);
    CHECK(moved.gasMoved[0]==24 && moved.heatMoved==24);
    CHECK(grid.cell({0,0})->heat==-12);
    CHECK(grid.cell({1,0})->heat==-76);
    CHECK(grid.cell({2,0})->heat==-12);
}

TEST_SUITE_END
