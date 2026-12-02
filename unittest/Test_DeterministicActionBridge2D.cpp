#include <AY2D/DeterministicActionClipBridge2D.h>

#include <cassert>
#include <iostream>

using namespace ayt::ay2d;
using ayt::entity::DetAttackOwner2D;
using ayt::entity::DetAttackTarget2D;

int main() {
    ActionClip2D slash{"slash", {
        ActionFrame2D{.durationTicks=2},
        ActionFrame2D{.durationTicks=3, .hitBoxes={{0.5f, -0.5f, 1.5f, 0.5f}}},
        ActionFrame2D{.durationTicks=1, .hitBoxes={{0.5f, -0.5f, 1.5f, 0.5f}}},
        ActionFrame2D{.durationTicks=4}}, false};
    const std::vector<DetAttackTarget2D> targets{{20, 1, 3}, {30, 2, 3}};
    DetAttackOwner2D owner;
    assert(compileDetAttackOwner2D(slash, 10, targets, owner));
    assert(owner.actor == 10 && owner.warmupTicks == 2 && owner.activeTicks == 4
        && owner.recoveryTicks == 4 && owner.targets.size() == 2
        && owner.targets[0].actor == 20 && owner.targets[1].actor == 30);
    assert(owner.offset.x.toFloat() == 1.0f && owner.offset.y.toFloat() == 0.0f);
    assert(owner.halfExtent.x.toFloat() == 0.5f && owner.halfExtent.y.toFloat() == 0.5f);
    const auto unchanged = owner;
    slash.frames[2].hitBoxes[0].maxX = 2.0f;
    assert(!compileDetAttackOwner2D(slash, 10, targets, owner));
    assert(owner.activeTicks == unchanged.activeTicks && owner.offset == unchanged.offset);
    slash.frames[2].hitBoxes[0].maxX = 1.5f;
    slash.frames[0].enterEvents.push_back(42);
    assert(!compileDetAttackOwner2D(slash, 10, targets, owner));
    slash.frames[0].enterEvents.clear();
    slash.frames[3].invulnerable = true;
    assert(!compileDetAttackOwner2D(slash, 10, targets, owner));
    slash.frames[3].invulnerable = false;
    slash.frames[0].motionX = 0.25f;
    assert(!compileDetAttackOwner2D(slash, 10, targets, owner));
    slash.frames[0].motionX = 0.0f;
    slash.frames[3].motionY = -0.25f;
    assert(!compileDetAttackOwner2D(slash, 10, targets, owner));
    slash.frames[3].motionY = 0.0f;
    slash.frames[2].resetHitsOnEnter = true;
    assert(!compileDetAttackOwner2D(slash, 10, targets, owner));
    assert(owner.activeTicks == unchanged.activeTicks && owner.offset == unchanged.offset);
    slash.frames[2].resetHitsOnEnter = false;
    slash.loop = true;
    assert(!compileDetAttackOwner2D(slash, 10, targets, owner));
    slash.loop = false;
    assert(!compileDetAttackOwner2D(slash, 10, {{30, 2, 3}, {20, 1, 3}}, owner));
    assert(!compileDetAttackOwner2D(slash, 10, {{10, 1, 3}}, owner));
    slash.frames[2].durationTicks = 65535;
    assert(!compileDetAttackOwner2D(slash, 10, targets, owner));
    std::cout << "PASS authored finite attack conversion and rejection boundaries\n";
}
