#include <AY2D/ActionClip2D.h>
#include <AY2D/ActionTileBlockers2D.h>
#include <AY2DEditor/ActionClipDocument2D.h>
#include <AYTest.h>
#include <cmath>
#include <limits>

using namespace ayt::ay2d;

namespace {
ActionLibrary2D library() {
    ActionFrame2D windup;
    windup.durationTicks = 2;
    windup.enterEvents = {11};
    windup.hurtBoxes = {{-0.2f, -0.5f, 0.2f, 0.5f}};
    ActionFrame2D strike;
    strike.durationTicks = 2;
    strike.uv = {0.5f, 0.0f, 1.0f, 0.5f};
    strike.enterEvents = {12};
    strike.hitBoxes = {{0.2f, -0.2f, 1.0f, 0.2f}};
    strike.cancelable = true;
    ActionFrame2D idle;
    idle.durationTicks = 1;
    return {{{"slash", {windup, strike}, false}, {"idle", {idle}, true}}};
}
}

TEST_SUITE(ActionClip2DTests)
TEST_CASE(FrameEdgesHitsAndDedupe) {
    auto clips = library();
    ActionRuntime2D runtime(clips);
    const std::vector<ActionTarget2D> targets{{7, {{10.3f, -0.2f, 10.8f, 0.2f}}, true}};
    ActionStep2D step;
    CHECK(runtime.step(0, {"slash", true}, 10.0f, 0.0f, targets, step));
    CHECK_INT_EQ(0u, step.frame);
    CHECK_INT_EQ(1u, step.enterEvents.size());
    CHECK_INT_EQ(0u, step.hits.size());
    CHECK(runtime.step(1, {}, 10.0f, 0.0f, targets, step));
    CHECK_INT_EQ(0u, step.enterEvents.size());
    CHECK(runtime.step(2, {}, 10.0f, 0.0f, targets, step));
    CHECK_INT_EQ(1u, step.frame);
    CHECK_INT_EQ(12u, step.enterEvents.front());
    CHECK_INT_EQ(1u, step.hits.size());
    CHECK_INT_EQ(7u, step.hits.front().target);
    CHECK(runtime.step(3, {}, 10.0f, 0.0f, targets, step));
    CHECK_INT_EQ(0u, step.hits.size());
    CHECK(runtime.step(4, {}, 10.0f, 0.0f, targets, step));
    CHECK(!step.active);
}

TEST_CASE(AuthoredFrameCanStartAnotherHitWindowWithinOneAction) {
    ActionFrame2D first;
    first.durationTicks = 2;
    first.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    auto second = first;
    second.resetHitsOnEnter = true;
    auto third = first;
    ActionLibrary2D clips{{ActionClip2D{"chain", {first, second, third}, false}}};
    CHECK(clips.valid());
    const std::vector<ActionTarget2D> target{{7,
        {{0.25f, 0.25f, 0.75f, 0.75f}}, true}};
    ActionRuntime2D runtime(clips);
    ActionStep2D step;
    CHECK(runtime.step(0, {"chain", true}, 0.0f, 0.0f, target, step));
    CHECK_INT_EQ(1u, step.hits.size());
    CHECK_INT_EQ(0u, step.hitWindow);
    CHECK(runtime.step(1, {}, 0.0f, 0.0f, target, step));
    CHECK(step.hits.empty());
    CHECK(runtime.step(2, {}, 0.0f, 0.0f, target, step));
    CHECK_INT_EQ(1u, step.hits.size());
    CHECK_INT_EQ(1u, step.frame);
    CHECK_INT_EQ(1u, step.hitWindow);
    const auto saved = runtime.state();
    auto invalidWindow = saved;
    invalidWindow.hitWindow = 0;
    ActionRuntime2D invalid(clips);
    CHECK_FALSE(invalid.restore(invalidWindow));
    ActionRuntime2D resumed(clips);
    CHECK(resumed.restore(saved));
    CHECK(resumed.step(3, {}, 0.0f, 0.0f, target, step));
    CHECK(step.hits.empty());
    CHECK_INT_EQ(1u, step.hitWindow);
    CHECK(resumed.step(4, {}, 0.0f, 0.0f, target, step));
    CHECK(step.hits.empty());

    std::string json, error;
    CHECK(ayt::ay2d::editor::saveActionClipDocument2D(clips, json, error));
    CHECK(json.find("resetHitsOnEnter") != std::string::npos);
    ActionLibrary2D loaded;
    CHECK(ayt::ay2d::editor::loadActionClipDocument2D(json, loaded, error));
    CHECK(loaded.clips[0].frames[1].resetHitsOnEnter);
    CHECK(!loaded.clips[0].frames[0].resetHitsOnEnter);
    auto changed = clips;
    changed.clips[0].frames[1].resetHitsOnEnter = false;
    ActionRuntime2D incompatible(changed);
    CHECK_FALSE(incompatible.restore(saved));
}

TEST_CASE(BufferCancelAndRestore) {
    auto clips = library();
    ActionRuntime2D runtime(clips, 3);
    ActionStep2D step;
    CHECK(runtime.step(0, {"slash", false}, 0.0f, 0.0f, {}, step));
    CHECK(runtime.step(1, {"idle", false}, 0.0f, 0.0f, {}, step));
    CHECK_INT_EQ(0u, step.frame);
    const auto saved = runtime.state();
    ActionRuntime2D resumed(clips, 3);
    CHECK(resumed.restore(saved));
    CHECK(resumed.step(2, {}, 0.0f, 0.0f, {}, step));
    CHECK(step.clip == "idle");
    CHECK(!step.facingRight);
    CHECK(!resumed.step(4, {}, 0.0f, 0.0f, {}, step));
    CHECK_INT_EQ(3u, resumed.state().nextTick);
}

TEST_CASE(LeftFacingMirrorsAndRejectsInvalidTargetWithoutMutation) {
    auto clips = library();
    ActionRuntime2D runtime(clips);
    ActionStep2D step;
    const std::vector<ActionTarget2D> targets{{9, {{-0.8f, -0.1f, -0.3f, 0.1f}}, true}};
    CHECK(runtime.step(0, {"slash", false}, 0.0f, 0.0f, targets, step));
    CHECK(!runtime.step(1, {}, 0.0f, 0.0f, {{9, {}}, {9, {}}}, step));
    CHECK(!runtime.step(1, {}, 0.0f, 0.0f, {{10, {}}, {9, {}}}, step));
    CHECK_INT_EQ(1u, runtime.state().nextTick);
    CHECK(runtime.step(1, {}, 0.0f, 0.0f, targets, step));
    CHECK(runtime.step(2, {}, 0.0f, 0.0f, targets, step));
    CHECK_INT_EQ(1u, step.hits.size());
    CHECK(step.worldHitBoxes.front().minX == -1.0f);
    CHECK(step.worldHitBoxes.front().maxX == -0.2f);
}

TEST_CASE(DodgeInvulnerabilityWindowAndCancelableRecovery) {
    auto clips = library();
    ActionFrame2D evade;
    evade.durationTicks = 2;
    evade.invulnerable = true;
    evade.enterEvents = {21};
    ActionFrame2D recovery;
    recovery.durationTicks = 1;
    recovery.cancelable = true;
    clips.clips.push_back({"dodge", {evade, recovery}, false});
    ActionRuntime2D runtime(clips);
    ActionStep2D step;
    CHECK(runtime.step(0, {"dodge", true}, 0.0f, 0.0f, {}, step));
    CHECK(step.invulnerable);
    CHECK_INT_EQ(21u, step.enterEvents.front());
    CHECK(runtime.step(1, {"slash", true}, 0.0f, 0.0f, {}, step));
    CHECK(step.invulnerable);
    CHECK(runtime.step(2, {}, 0.0f, 0.0f, {}, step));
    CHECK(step.clip == "slash");
    CHECK(!step.invulnerable);
}

TEST_CASE(GroupUsesSameTickDodgeAndPublishesAllActorsTogether) {
    ActionFrame2D strike;
    strike.durationTicks = 1;
    strike.hitBoxes = {{0.2f, -0.2f, 1.0f, 0.2f}};
    strike.hurtBoxes = {{-0.2f, -0.5f, 0.2f, 0.5f}};
    ActionFrame2D evade = strike;
    evade.hitBoxes.clear();
    evade.invulnerable = true;
    ActionFrame2D recover = evade;
    recover.invulnerable = false;
    ActionLibrary2D clips{{{"strike", {strike}, true},
                           {"dodge", {evade, recover}, false}}};
    ActionRuntime2D left(clips), right(clips);
    std::vector<ActionStep2D> result;
    std::vector<ActionActor2D> actors{
        {1, &left, {"strike", true}, 0.0f, 0.0f},
        {2, &right, {"dodge", false}, 0.6f, 0.0f}};
    CHECK(stepActionGroup2D(0, actors, result));
    CHECK_INT_EQ(2u, result.size());
    CHECK(result[1].invulnerable);
    CHECK(result[0].hits.empty());
    CHECK_INT_EQ(1u, left.state().nextTick);
    CHECK_INT_EQ(1u, right.state().nextTick);

    actors[0].input = {};
    actors[1].input = {"missing", false};
    CHECK(!stepActionGroup2D(1, actors, result));
    CHECK_INT_EQ(1u, left.state().nextTick);
    CHECK_INT_EQ(1u, right.state().nextTick);
    CHECK(result[1].invulnerable);

    actors[1].input = {};
    CHECK(stepActionGroup2D(1, actors, result));
    CHECK(!result[1].invulnerable);
    CHECK_INT_EQ(1u, result[0].hits.size());
    CHECK_INT_EQ(2u, result[0].hits.front().target);
}

TEST_CASE(GroupKeepsSimultaneousTradesAndGamePermission) {
    ActionFrame2D strike;
    strike.durationTicks = 1;
    strike.hitBoxes = {{0.2f, -0.2f, 1.0f, 0.2f}};
    strike.hurtBoxes = {{-0.2f, -0.5f, 0.2f, 0.5f}};
    ActionLibrary2D clips{{{"strike", {strike}, true}}};
    ActionRuntime2D left(clips), right(clips);
    std::vector<ActionStep2D> result;
    std::vector<ActionActor2D> actors{
        {1, &left, {"strike", true}, 0.0f, 0.0f},
        {2, &right, {"strike", false}, 0.6f, 0.0f}};
    CHECK(stepActionGroup2D(0, actors, result));
    CHECK_INT_EQ(1u, result[0].hits.size());
    CHECK_INT_EQ(1u, result[1].hits.size());
    actors[0].input = {};
    actors[1].input = {};
    CHECK(stepActionGroup2D(1, actors, result,
        [](std::uint64_t source, std::uint64_t) { return source != 1; }));
    CHECK(result[0].hits.empty());
    CHECK_INT_EQ(1u, result[1].hits.size());
    const auto before = result.size();
    actors[1].runtime = &left;
    CHECK(!stepActionGroup2D(2, actors, result));
    CHECK_INT_EQ(before, result.size());
    CHECK_INT_EQ(2u, left.state().nextTick);
}

TEST_CASE(BufferedRequestExpiresAndSameTickCancelStartsFreshCycle) {
    auto clips = library();
    clips.clips[0].frames[0].durationTicks = 3;
    ActionRuntime2D runtime(clips, 1);
    ActionStep2D step;
    CHECK(runtime.step(0, {"slash", true}, 0.0f, 0.0f, {}, step));
    CHECK(runtime.step(1, {"idle", true}, 0.0f, 0.0f, {}, step));
    CHECK(runtime.step(2, {}, 0.0f, 0.0f, {}, step));
    CHECK(step.clip == "slash");
    CHECK_INT_EQ(0u, step.frame);
    CHECK(runtime.step(3, {"idle", true}, 0.0f, 0.0f, {}, step));
    CHECK(step.clip == "idle");
    CHECK_INT_EQ(2u, step.cycle);
}

TEST_CASE(LoopStartsNewHitCycleAndRestoreRejectsMalformedState) {
    ActionFrame2D contact;
    contact.durationTicks = 1;
    contact.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionLibrary2D clips{{{"loop", {contact}, true}}};
    ActionRuntime2D runtime(clips);
    ActionStep2D step;
    const std::vector<ActionTarget2D> targets{{1, {{0.2f, 0.2f, 0.8f, 0.8f}}, true}};
    CHECK(runtime.step(0, {"loop", true}, 0.0f, 0.0f, targets, step));
    CHECK_INT_EQ(1u, step.hits.size());
    const auto state = runtime.state();
    CHECK(runtime.step(1, {}, 0.0f, 0.0f, targets, step));
    CHECK_INT_EQ(1u, step.hits.size());
    CHECK_INT_EQ(2u, step.cycle);
    auto malformed = state;
    malformed.hitTargets = {2, 1};
    CHECK(!runtime.restore(malformed));
    CHECK_INT_EQ(2u, runtime.state().nextTick);
    CHECK(runtime.restore(state));
    CHECK_INT_EQ(1u, runtime.state().nextTick);
}

TEST_CASE(RestoreRejectsChangedAuthoredClipsAndResetRetainsIdentity) {
    auto original = library();
    ActionRuntime2D first(original);
    ActionStep2D step;
    CHECK(first.step(0, {"slash", true}, 0.0f, 0.0f, {}, step));
    const auto saved = first.state();
    CHECK(saved.contentFingerprint != 0);

    auto changed = library();
    changed.clips[0].frames[1].hitBoxes[0].maxX += 0.25f;
    ActionRuntime2D second(changed);
    const auto before = second.state();
    CHECK(!second.restore(saved));
    CHECK(second.state().nextTick == before.nextTick);
    CHECK(second.state().contentFingerprint == before.contentFingerprint);

    ActionRuntime2D same(original);
    CHECK(same.restore(saved));
    same.reset();
    CHECK(same.state().nextTick == 0);
    CHECK(same.state().contentFingerprint == saved.contentFingerprint);
    CHECK(same.restore(saved));
}

TEST_CASE(AuthoritativeInterruptOverridesCancelWindowAndClearsBuffer) {
    auto clips = library();
    ActionRuntime2D runtime(clips, 3);
    ActionStep2D step;
    CHECK(runtime.step(0, {"slash", true}, 0.0f, 0.0f, {}, step));
    CHECK(runtime.step(1, {"idle", false}, 0.0f, 0.0f, {}, step));
    CHECK(step.clip == "slash");
    CHECK(runtime.state().pendingClip == clips.find("idle"));
    CHECK(runtime.step(2, {"idle", true, true}, 0.0f, 0.0f, {}, step));
    CHECK(step.clip == "idle");
    CHECK(runtime.state().pendingClip == kInvalidActionClip2D);
    CHECK(runtime.state().nextTick == 3);
    CHECK(!runtime.step(3, {"missing", true, true}, 0.0f, 0.0f, {}, step));
    CHECK(runtime.state().nextTick == 3);
    CHECK(runtime.step(3, {"", false, true}, 0.0f, 0.0f, {}, step));
    CHECK(!step.active);
    CHECK(runtime.state().nextTick == 4);
    CHECK(runtime.step(4, {"slash", false}, 0.0f, 0.0f, {}, step));
    CHECK(step.active);
    CHECK(step.clip == "slash");
    CHECK(!step.facingRight);
}

TEST_CASE(SweptHitCatchesLungeWithoutFalseDiagonalHitOrDoubleHit) {
    ActionFrame2D strike;
    strike.durationTicks = 3;
    strike.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionLibrary2D clips{{{"lunge", {strike}, false}}};
    ActionRuntime2D runtime(clips);
    ActionStep2D result;
    const std::vector<ActionTarget2D> targets{
        {2, {{4.0f, 4.0f, 5.0f, 5.0f}}, true},
        {3, {{4.0f, 0.0f, 5.0f, 1.0f}}, true}};
    CHECK(runtime.stepSwept(0, {"lunge", true}, 0.0f, 0.0f,
                            10.0f, 0.0f, targets, result));
    CHECK_INT_EQ(1u, result.hits.size());
    CHECK_INT_EQ(3u, result.hits.front().target);
    CHECK_INT_EQ(1u, result.worldHitBoxes.size());
    CHECK(result.worldHitBoxes.front().minX == 10.0f);
    CHECK(runtime.stepSwept(1, {}, 0.0f, 0.0f,
                            10.0f, 10.0f, targets, result));
    CHECK_INT_EQ(1u, result.hits.size());
    CHECK_INT_EQ(2u, result.hits.front().target);
    CHECK(runtime.stepSwept(2, {}, 0.0f, 0.0f,
                            10.0f, 10.0f, targets, result));
    CHECK(result.hits.empty());
    ActionRuntime2D diagonal(clips);
    CHECK(diagonal.stepSwept(0, {"lunge", true}, 0.0f, 0.0f,
                             10.0f, 10.0f,
                             {{4, {{4.0f, 0.0f, 5.0f, 1.0f}}, true}}, result));
    CHECK(result.hits.empty());
}

TEST_CASE(SweptHitRejectsInvalidPathWithoutPublishing) {
    ActionFrame2D strike;
    strike.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionLibrary2D clips{{{"lunge", {strike}, true}}};
    ActionRuntime2D runtime(clips);
    ActionStep2D result;
    result.clip = "unchanged";
    CHECK(!runtime.stepSwept(0, {"lunge", true},
                             std::numeric_limits<float>::infinity(), 0.0f,
                             1.0f, 0.0f, {}, result));
    CHECK_INT_EQ(0u, runtime.state().nextTick);
    CHECK(result.clip == "unchanged");
    CHECK(!runtime.stepSwept(0, {"lunge", true}, 0.0f, 0.0f,
                             1.0f, 0.0f, {{3, {}}, {2, {}}}, result));
    CHECK_INT_EQ(0u, runtime.state().nextTick);
    CHECK(result.clip == "unchanged");
}

TEST_CASE(SweptHitReportsEarliestContactAcrossTargetHurtBoxes) {
    ActionFrame2D strike;
    strike.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionLibrary2D clips{{{"strike", {strike}, false}}};
    const std::vector<ActionTarget2D> target{{5,
        {{7.0f, 0.0f, 8.0f, 1.0f}, {3.0f, 0.0f, 4.0f, 1.0f}}, true}};
    ActionRuntime2D swept(clips), endpoint(clips);
    ActionStep2D result;
    CHECK(swept.stepSwept(0, {"strike", true}, 0.0f, 0.0f,
        10.0f, 0.0f, target, result));
    CHECK_INT_EQ(1u, result.hits.size());
    CHECK(std::abs(result.hits[0].contactTime - 0.2f) < 0.0001f);
    CHECK(endpoint.step(0, {"strike", true}, 3.0f, 0.0f,
        target, result));
    CHECK_INT_EQ(1u, result.hits.size());
    CHECK(result.hits[0].contactTime == 1.0f);
}

TEST_CASE(PiecewiseHitFollowsResolvedCornerAndMovingTarget) {
    ActionFrame2D strike;
    strike.durationTicks = 2;
    strike.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionLibrary2D clips{{{"corner", {strike}, false}}};
    const std::vector<ActionPathPoint2D> corner{
        {0.0f, {0.0f, 0.0f}},
        {0.5f, {8.0f, 0.0f}},
        {1.0f, {8.0f, 8.0f}}};
    ActionRuntime2D curved(clips), diagonal(clips);
    ActionStep2D result;
    const std::vector<ActionTarget2D> atCorner{
        {7, {{4.0f, 0.0f, 5.0f, 1.0f}}, true}};
    CHECK(curved.stepPath(0, {"corner", true}, corner, atCorner, result));
    CHECK_INT_EQ(1u, result.hits.size());
    CHECK_INT_EQ(7u, result.hits.front().target);
    CHECK(std::abs(result.hits.front().contactTime - 0.1875f) < 0.0001f);
    CHECK(result.worldHitBoxes.front().minX == 8.0f);
    CHECK(diagonal.stepSwept(0, {"corner", true},
          0.0f, 0.0f, 8.0f, 8.0f, atCorner, result));
    CHECK(result.hits.empty());

    ActionRuntime2D stationary(clips);
    const std::vector<ActionTarget2D> turningTarget{
        {9, {{4.0f, 4.0f, 5.0f, 5.0f}}, true, {},
            {{0.0f, {-4.0f, 4.0f}},
             {0.5f, {0.0f, 0.0f}},
             {1.0f, {4.0f, 4.0f}}}}};
    CHECK(stationary.stepPath(0, {"corner", true},
          {{0.0f, {0.0f, 0.0f}}, {1.0f, {0.0f, 0.0f}}},
          turningTarget, result));
    CHECK_INT_EQ(1u, result.hits.size());
    CHECK_INT_EQ(9u, result.hits.front().target);
}

TEST_CASE(StaticBlockerStopsSweptHitButAllowsEarlierOrRoutedHits) {
    ActionFrame2D strike;
    strike.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionLibrary2D clips{{{"strike", {strike}, true}}};
    const std::vector<ActionBox2D> wall{{5.0f, 0.0f, 5.5f, 1.0f}};
    const std::vector<ActionTarget2D> targets{
        {2, {{3.0f, 0.0f, 4.0f, 1.0f}}, true},
        {3, {{7.0f, 0.0f, 8.0f, 1.0f}}, true}};
    ActionStep2D result;
    ActionRuntime2D blocked(clips), open(clips), routed(clips);
    CHECK(blocked.stepSwept(0, {"strike", true}, 0.0f, 0.0f,
                            10.0f, 0.0f, targets, result, wall));
    CHECK_INT_EQ(1u, result.hits.size());
    CHECK_INT_EQ(2u, result.hits.front().target);
    CHECK(open.stepSwept(0, {"strike", true}, 0.0f, 0.0f,
                         10.0f, 0.0f, targets, result));
    CHECK_INT_EQ(2u, result.hits.size());
    CHECK(routed.stepPath(0, {"strike", true},
        {{0.0f, {0.0f, 0.0f}}, {0.3f, {0.0f, 2.0f}},
         {0.7f, {10.0f, 2.0f}}, {1.0f, {10.0f, 0.0f}}},
        {{4, {{9.5f, 0.1f, 10.2f, 0.9f}}, true}}, result, wall));
    CHECK_INT_EQ(1u, result.hits.size());
    CHECK_INT_EQ(4u, result.hits.front().target);

    ActionRuntime2D sameContact(clips);
    CHECK(sameContact.stepSwept(0, {"strike", true}, 0.0f, 0.0f,
        10.0f, 0.0f, {{5, {{5.0f, 0.0f, 5.5f, 1.0f}}, true}},
        result, wall));
    CHECK(result.hits.empty());

    auto twoLanes = clips;
    twoLanes.clips[0].frames[0].hitBoxes.push_back(
        {0.0f, 2.0f, 1.0f, 3.0f});
    ActionRuntime2D independent(twoLanes);
    CHECK(independent.stepSwept(0, {"strike", true}, 0.0f, 0.0f,
        10.0f, 0.0f, {{6, {{7.0f, 2.0f, 8.0f, 3.0f}}, true}},
        result, wall));
    CHECK_INT_EQ(1u, result.hits.size());
    CHECK_INT_EQ(1u, result.hits.front().hitBox);

    ActionRuntime2D invalid(clips);
    result.clip = "unchanged";
    const std::vector<ActionBox2D> badWall{{0.0f, 0.0f,
        std::numeric_limits<float>::infinity(), 1.0f}};
    CHECK(!invalid.stepSwept(0, {"strike", true}, 0.0f, 0.0f,
                             10.0f, 0.0f, targets, result, badWall));
    CHECK_INT_EQ(0u, invalid.state().nextTick);
    CHECK(result.clip == "unchanged");
}

TEST_CASE(MovingBlockerStopsOnlyHitsAfterActualPiecewiseContact) {
    ActionFrame2D strike;
    strike.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionLibrary2D clips{{{"strike", {strike}, true}}};
    const std::vector<ActionTarget2D> targets{
        {2, {{3.0f, 0.0f, 4.0f, 1.0f}}, true},
        {3, {{8.0f, 0.0f, 9.0f, 1.0f}}, true}};
    const std::vector<ActionMovingBlocker2D> closing{{
        {20.0f, 0.0f, 20.5f, 1.0f},
        {{0.0f, {20.0f, 0.0f}}, {0.5f, {5.0f, 0.0f}},
         {1.0f, {20.0f, 0.0f}}}}};
    ActionStep2D result;
    ActionRuntime2D blocked(clips), open(clips);
    CHECK(blocked.stepSwept(0, {"strike", true}, 0.0f, 0.0f,
                            10.0f, 0.0f, targets, result, {}, closing));
    CHECK_INT_EQ(1u, result.hits.size());
    CHECK_INT_EQ(2u, result.hits.front().target);

    const std::vector<ActionMovingBlocker2D> opening{{
        {20.0f, 0.0f, 20.5f, 1.0f},
        {{0.0f, {5.0f, 0.0f}}, {0.5f, {20.0f, 0.0f}},
         {1.0f, {20.0f, 0.0f}}}}};
    CHECK(open.stepSwept(0, {"strike", true}, 0.0f, 0.0f,
                         10.0f, 0.0f, targets, result, {}, opening));
    CHECK_INT_EQ(2u, result.hits.size());

    ActionRuntime2D invalid(clips);
    result.clip = "unchanged";
    auto bad = closing;
    bad[0].path[1].t = 0.0f;
    CHECK(!invalid.stepSwept(0, {"strike", true}, 0.0f, 0.0f,
                             10.0f, 0.0f, targets, result, {}, bad));
    CHECK_INT_EQ(0u, invalid.state().nextTick);
    CHECK(result.clip == "unchanged");
}

TEST_CASE(GroupMovingBlockerUsesSameTickPathsAtomically) {
    ActionFrame2D strike;
    strike.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionFrame2D idle;
    idle.hurtBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionLibrary2D clips{{{"strike", {strike}, true},
                           {"idle", {idle}, true}}};
    ActionRuntime2D attacker(clips), target(clips);
    std::vector<ActionActor2D> actors{
        {1, &attacker, {"strike", true}, 10.0f, 0.0f,
            ActionPosition2D{0.0f, 0.0f}},
        {2, &target, {"idle", true}, 8.0f, 0.0f}};
    std::vector<ActionStep2D> result;
    const std::vector<ActionMovingBlocker2D> moving{{
        {20.0f, 0.0f, 20.5f, 1.0f},
        {{0.0f, {20.0f, 0.0f}}, {0.5f, {5.0f, 0.0f}},
         {1.0f, {20.0f, 0.0f}}}}};
    CHECK(stepActionGroup2D(0, actors, result, {}, {}, moving));
    CHECK(result[0].hits.empty());
    CHECK_INT_EQ(1u, attacker.state().nextTick);
    CHECK_INT_EQ(1u, target.state().nextTick);
    const auto before = result;
    auto bad = moving;
    bad[0].worldBox.maxX = bad[0].worldBox.minX;
    CHECK(!stepActionGroup2D(1, actors, result, {}, {}, bad));
    CHECK_INT_EQ(1u, attacker.state().nextTick);
    CHECK_INT_EQ(1u, target.state().nextTick);
    CHECK_INT_EQ(before[0].hits.size(), result[0].hits.size());
}

TEST_CASE(GroupStaticBlockerKeepsStagedExchangeAtomic) {
    ActionFrame2D strike;
    strike.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionFrame2D idle;
    idle.hurtBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionLibrary2D clips{{{"strike", {strike}, true},
                           {"idle", {idle}, true}}};
    ActionRuntime2D attacker(clips), target(clips);
    std::vector<ActionActor2D> actors{
        {1, &attacker, {"strike", true}, 10.0f, 0.0f,
            ActionPosition2D{0.0f, 0.0f}},
        {2, &target, {"idle", true}, 7.0f, 0.0f}};
    std::vector<ActionStep2D> result;
    const std::vector<ActionBox2D> wall{{5.0f, 0.0f, 5.5f, 1.0f}};
    CHECK(stepActionGroup2D(0, actors, result, {}, wall));
    CHECK(result[0].hits.empty());
    CHECK_INT_EQ(1u, attacker.state().nextTick);
    CHECK_INT_EQ(1u, target.state().nextTick);
    const std::vector<ActionBox2D> invalid{{2.0f, 0.0f, 1.0f, 1.0f}};
    CHECK(!stepActionGroup2D(1, actors, result, {}, invalid));
    CHECK_INT_EQ(1u, attacker.state().nextTick);
    CHECK_INT_EQ(1u, target.state().nextTick);
    CHECK(result[0].hits.empty());
}

TEST_CASE(TileBlockerCollectionUsesCurrentFrameAndCollisionMask) {
    ActionFrame2D strike;
    strike.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionLibrary2D clips{{{"strike", {strike}, true}}};
    ActionRuntime2D runtime(clips);
    Tilemap map;
    map.cols = 12;
    map.rows = 2;
    map.tileWidth = map.tileHeight = 1;
    map.setTile(TileCoord{2, 0}, 8);
    map.setTile(TileCoord{5, 0}, 7);
    map.tileCollisionFlags[7] = CollisionFlags::Solid;
    map.tileCollisionFlags[8] = CollisionFlags::Hazard;
    TilemapCollisionQueryAdapter tiles(map);
    const std::vector<ActionPathPoint2D> path{
        {0.0f, {0.0f, 0.0f}}, {1.0f, {10.0f, 0.0f}}};
    std::vector<ActionBox2D> blockers;
    CHECK(collectActionTileBlockers2D(runtime, 0, {"strike", true},
                                      path, tiles, blockers));
    CHECK_INT_EQ(1u, blockers.size());
    CHECK(blockers.front().minX == 5.0f);
    CHECK_INT_EQ(0u, runtime.state().nextTick);
    std::vector<ActionBox2D> hazards;
    CHECK(collectActionTileBlockers2D(runtime, 0, {"strike", true},
        path, tiles, hazards, CollisionFlags::Hazard));
    CHECK_INT_EQ(1u, hazards.size());
    CHECK(hazards.front().minX == 2.0f);
    ActionStep2D result;
    CHECK(runtime.stepPath(0, {"strike", true}, path,
        {{2, {{3.0f, 0.0f, 4.0f, 1.0f}}, true},
         {3, {{7.0f, 0.0f, 8.0f, 1.0f}}, true}},
        result, blockers));
    CHECK_INT_EQ(1u, result.hits.size());
    CHECK_INT_EQ(2u, result.hits.front().target);

    const auto saved = blockers;
    CHECK(!collectActionTileBlockers2D(runtime, 1, {},
        {{0.0f, {0.0f, 0.0f}}, {0.0f, {1.0f, 0.0f}}},
        tiles, blockers));
    CHECK_INT_EQ(saved.size(), blockers.size());
    CHECK(blockers.front().minX == saved.front().minX);
    ActionStep2D preview;
    preview.clip = "untouched";
    CHECK(!runtime.previewStep(3, {}, 0.0f, 0.0f, preview));
    CHECK(preview.clip == "untouched");

    Tilemap dense;
    dense.cols = 260;
    dense.rows = 1;
    dense.tileWidth = dense.tileHeight = 1;
    for (int x = 0; x < 260; ++x)
        dense.setTile(TileCoord{x, 0}, 7);
    dense.tileCollisionFlags[7] = CollisionFlags::Solid;
    TilemapCollisionQueryAdapter denseTiles(dense);
    ActionRuntime2D limited(clips);
    CHECK(!collectActionTileBlockers2D(limited, 0, {"strike", true},
        {{0.0f, {0.0f, 0.0f}}, {1.0f, {259.0f, 0.0f}}},
        denseTiles, blockers));
    CHECK_INT_EQ(saved.size(), blockers.size());
    CHECK(blockers.front().minX == saved.front().minX);
    CHECK_INT_EQ(0u, limited.state().nextTick);
}

TEST_CASE(TileBlockerCollectionFollowsCornerWithoutBoundingBoxFalseBudget) {
    ActionFrame2D strike;
    strike.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionLibrary2D clips{{{"strike", {strike}, true}}};
    ActionRuntime2D runtime(clips);
    Tilemap map;
    map.cols = map.rows = 12;
    map.tileWidth = map.tileHeight = 1;
    map.tileCollisionFlags[7] = CollisionFlags::Solid;
    map.setTile(TileCoord{0, 5}, 7);
    map.setTile(TileCoord{5, 5}, 7);
    TilemapCollisionQueryAdapter tiles(map);
    std::vector<ActionBox2D> blockers;
    CHECK(collectActionTileBlockers2D(runtime, 0, {"strike", true},
        {{0.0f, {0.0f, 0.0f}}, {0.5f, {0.0f, 10.0f}},
         {1.0f, {10.0f, 10.0f}}}, tiles, blockers));
    CHECK_INT_EQ(1u, blockers.size());
    CHECK(blockers.front().minX == 0.0f);
    CHECK(blockers.front().minY == 5.0f);
}

TEST_CASE(PiecewisePathValidationPreservesActionAndGroupState) {
    ActionFrame2D strike;
    strike.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    strike.hurtBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionLibrary2D clips{{{"strike", {strike}, true}}};
    ActionRuntime2D attacker(clips), defender(clips);
    ActionStep2D result;
    result.clip = "unchanged";
    CHECK(!attacker.stepPath(0, {"strike", true},
          {{0.0f, {0.0f, 0.0f}}, {0.5f, {1.0f, 0.0f}},
           {0.5f, {2.0f, 0.0f}}, {1.0f, {3.0f, 0.0f}}}, {}, result));
    CHECK_INT_EQ(0u, attacker.state().nextTick);
    CHECK(result.clip == "unchanged");
    std::vector<ActionActor2D> actors{
        {1, &attacker, {"strike", true}, 3.0f, 0.0f, {},
            {{0.0f, {0.0f, 0.0f}}, {1.0f, {3.0f, 0.0f}}}},
        {2, &defender, {"strike", true}, 2.5f, 0.0f}};
    std::vector<ActionStep2D> group;
    CHECK(stepActionGroup2D(0, actors, group));
    CHECK_INT_EQ(1u, group[0].hits.size());
    const auto before = group;
    actors[0].path.back().position.x = 4.0f;
    CHECK(!stepActionGroup2D(1, actors, group));
    CHECK_INT_EQ(1u, attacker.state().nextTick);
    CHECK_INT_EQ(1u, defender.state().nextTick);
    CHECK_INT_EQ(before[0].hits.size(), group[0].hits.size());
}

TEST_CASE(GroupUsesActualCornerPathInsteadOfDiagonalShortcut) {
    ActionFrame2D strike;
    strike.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionFrame2D idle;
    idle.hurtBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionLibrary2D clips{{{"strike", {strike}, true},
                           {"idle", {idle}, true}}};
    ActionRuntime2D attacker(clips), target(clips);
    std::vector<ActionActor2D> actors{
        {1, &attacker, {"strike", true}, 8.0f, 8.0f, {},
            {{0.0f, {0.0f, 0.0f}}, {0.5f, {8.0f, 0.0f}},
             {1.0f, {8.0f, 8.0f}}}},
        {2, &target, {"idle", true}, 4.0f, 0.0f}};
    std::vector<ActionStep2D> result;
    CHECK(stepActionGroup2D(0, actors, result));
    CHECK_INT_EQ(1u, result[0].hits.size());
    CHECK_INT_EQ(2u, result[0].hits.front().target);
    ActionRuntime2D diagonal(clips), diagonalTarget(clips);
    actors[0].runtime = &diagonal;
    actors[1].runtime = &diagonalTarget;
    actors[0].path.clear();
    actors[0].previousPosition = {0.0f, 0.0f};
    CHECK(stepActionGroup2D(0, actors, result));
    CHECK(result[0].hits.empty());
}

TEST_CASE(GroupSweepsOnlyActorsWithPreviousPosition) {
    ActionFrame2D strike;
    strike.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionFrame2D idle;
    idle.hurtBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionLibrary2D clips{{{"lunge", {strike}, true}, {"idle", {idle}, true}}};
    ActionRuntime2D attacker(clips), target(clips);
    std::vector<ActionActor2D> actors{
        {1, &attacker, {"lunge", true}, 10.0f, 0.0f, ActionPosition2D{0.0f, 0.0f}},
        {2, &target, {"idle", true}, 4.0f, 0.0f}};
    std::vector<ActionStep2D> result;
    CHECK(stepActionGroup2D(0, actors, result));
    CHECK_INT_EQ(1u, result[0].hits.size());
    CHECK_INT_EQ(2u, result[0].hits.front().target);
    actors[0].previousPosition = {std::numeric_limits<float>::infinity(), 0.0f};
    CHECK(!stepActionGroup2D(1, actors, result));
    CHECK_INT_EQ(1u, attacker.state().nextTick);
    CHECK_INT_EQ(1u, target.state().nextTick);
    CHECK_INT_EQ(1u, result[0].hits.size());
}

TEST_CASE(GroupSweepsMovingTargetsAgainstStationaryHitBoxes) {
    ActionFrame2D strike;
    strike.durationTicks = 3;
    strike.hitBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionFrame2D idle;
    idle.hurtBoxes = {{0.0f, 0.0f, 1.0f, 1.0f}};
    ActionLibrary2D clips{{{"strike", {strike}, true}, {"idle", {idle}, true}}};
    ActionRuntime2D attacker(clips), target(clips);
    std::vector<ActionActor2D> actors{
        {1, &attacker, {"strike", true}, 0.0f, 0.0f},
        {2, &target, {"idle", true}, 3.0f, 0.0f,
            ActionPosition2D{-3.0f, 0.0f}}};
    std::vector<ActionStep2D> result;
    CHECK(stepActionGroup2D(0, actors, result));
    CHECK_INT_EQ(1u, result[0].hits.size());
    CHECK_INT_EQ(2u, result[0].hits.front().target);
    CHECK(stepActionGroup2D(1, actors, result));
    CHECK(result[0].hits.empty());

    ActionRuntime2D separatedAttacker(clips), separatedTarget(clips);
    actors[0].runtime = &separatedAttacker;
    actors[1].runtime = &separatedTarget;
    actors[1].y = 2.0f;
    actors[1].previousPosition = {-3.0f, 2.0f};
    CHECK(stepActionGroup2D(0, actors, result));
    CHECK(result[0].hits.empty());

    actors[1].previousPosition = {std::numeric_limits<float>::infinity(), 2.0f};
    const auto oldResult = result;
    CHECK(!stepActionGroup2D(1, actors, result));
    CHECK_INT_EQ(1u, separatedAttacker.state().nextTick);
    CHECK_INT_EQ(1u, separatedTarget.state().nextTick);
    CHECK_INT_EQ(oldResult[0].hits.size(), result[0].hits.size());
}

TEST_CASE(DocumentRoundTripAndInvalidInputAreTransactional) {
    auto clips = library();
    std::string json, error;
    CHECK(ayt::ay2d::editor::saveActionClipDocument2D(clips, json, error));
    ActionLibrary2D loaded;
    CHECK(ayt::ay2d::editor::loadActionClipDocument2D(json, loaded, error));
    CHECK(loaded.valid());
    CHECK_INT_EQ(2u, loaded.clips.size());
    CHECK_INT_EQ(2u, loaded.clips[0].frames[1].durationTicks);
    CHECK(!ayt::ay2d::editor::loadActionClipDocument2D("{\"version\":2,\"clips\":[]}", loaded, error));
    CHECK_INT_EQ(2u, loaded.clips.size());
    loaded.clips[0].frames[0].durationTicks = 0;
    CHECK(!ayt::ay2d::editor::saveActionClipDocument2D(loaded, json, error));
}

TEST_CASE(AuthoredMotionPreviewsBeforePhysicsAndUsesActualSweep) {
    ActionFrame2D dash;
    dash.durationTicks = 2;
    dash.motionX = 2.0f;
    dash.motionY = 0.25f;
    dash.hitBoxes = {{0.0f, -0.5f, 0.4f, 0.5f}};
    ActionLibrary2D clips{{ActionClip2D{"dash", {dash}, false}}};
    CHECK(clips.valid());
    ActionRuntime2D runtime(clips);
    float dx = -99.f, dy = -99.f;
    ActionInput2D input{"dash", true, false};
    CHECK(runtime.previewMotion(0, input, dx, dy));
    CHECK(dx == 2.0f && dy == 0.25f);
    CHECK(runtime.state().nextTick == 0u);
    const std::vector<ActionTarget2D> targets{{1,
        {{0.6f, -0.4f, 0.9f, 0.4f}}, true}};
    ActionStep2D actual;
    CHECK(runtime.stepSwept(0, input, 0.f, 0.f, 1.f, 0.f, targets, actual));
    CHECK(actual.motionX == dx && actual.motionY == dy);
    CHECK_INT_EQ(1u, actual.hits.size());
    CHECK(runtime.state().nextTick == 1u);
    dx = -99.f; dy = -99.f;
    CHECK_FALSE(runtime.previewMotion(0, input, dx, dy));
    CHECK(dx == -99.f && dy == -99.f);

    ActionRuntime2D left(clips);
    ActionInput2D leftInput{"dash", false, false};
    CHECK(left.previewMotion(0, leftInput, dx, dy));
    CHECK(dx == -2.0f && dy == 0.25f);
    ActionStep2D leftStep;
    CHECK(left.step(0, leftInput, -0.5f, 0.f, {}, leftStep));
    CHECK(leftStep.motionX == dx && leftStep.motionY == dy);

    std::string json, error;
    CHECK(ayt::ay2d::editor::saveActionClipDocument2D(clips, json, error));
    CHECK(json.find("motion") != std::string::npos);
    ActionLibrary2D restored;
    CHECK(ayt::ay2d::editor::loadActionClipDocument2D(json, restored, error));
    CHECK(restored.clips[0].frames[0].motionX == 2.0f);
    CHECK(restored.clips[0].frames[0].motionY == 0.25f);
    CHECK_FALSE(ayt::ay2d::editor::loadActionClipDocument2D(
        R"({"version":1,"clips":[{"name":"dash","frames":[{"uv":[0,0,1,1],"ticks":1,"motion":[1]}]}]})",
        restored, error));
    CHECK(restored.clips[0].frames[0].motionX == 2.0f);

    auto changed = clips;
    changed.clips[0].frames[0].motionX = 3.0f;
    ActionRuntime2D changedRuntime(changed);
    CHECK_FALSE(changedRuntime.restore(runtime.state()));
    changed.clips[0].frames[0].motionX = std::numeric_limits<float>::infinity();
    CHECK_FALSE(changed.valid());
}
TEST_SUITE_END
