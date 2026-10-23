#include <AY2D/ActionClip2D.h>

#include <iostream>
#include <string>

using namespace ayt::ay2d;

int main() {
    ActionFrame2D attackStart;
    attackStart.durationTicks = 2;
    attackStart.enterEvents = {1};
    ActionFrame2D attackActive;
    attackActive.durationTicks = 1;
    attackActive.hitBoxes = {{0.4f, -0.3f, 1.6f, 0.3f}};
    attackActive.enterEvents = {2};
    ActionFrame2D attackEnd;
    attackEnd.durationTicks = 1;
    attackEnd.cancelable = true;

    ActionFrame2D dodgeActive;
    dodgeActive.durationTicks = 2;
    dodgeActive.invulnerable = true;
    dodgeActive.enterEvents = {3};
    ActionFrame2D dodgeEnd;
    dodgeEnd.durationTicks = 1;
    dodgeEnd.cancelable = true;

    ActionLibrary2D clips{{{"attack", {attackStart, attackActive, attackEnd}, false},
                           {"dodge", {dodgeActive, dodgeEnd}, false}}};
    ActionRuntime2D player(clips, 3);
    int playerHp = 3;
    int enemyHp = 2;
    std::cout << "One-room 2D action arena. a=attack, d=dodge, .=wait, q=quit.\n";
    for (std::uint64_t tick = 0; playerHp > 0 && enemyHp > 0; ++tick) {
        std::cout << "tick " << tick << "  you " << playerHp << " HP  target "
                  << enemyHp << " HP > " << std::flush;
        std::string command;
        if (!std::getline(std::cin, command) || command == "q") break;
        ActionInput2D input;
        if (command == "a") input.requestedClip = "attack";
        if (command == "d") input.requestedClip = "dodge";
        const std::vector<ActionTarget2D> target{{1, {{0.8f, -0.4f, 1.2f, 0.4f}}, true}};
        ActionStep2D result;
        if (!player.step(tick, input, 0.0f, 0.0f, target, result)) return 2;
        for (const auto& hit : result.hits) {
            if (hit.target == 1) { --enemyHp; std::cout << "hit target\n"; }
        }
        if (enemyHp > 0 && tick % 5 == 4) {
            if (result.invulnerable) std::cout << "dodged incoming strike\n";
            else { --playerHp; std::cout << "enemy strike landed\n"; }
        }
        std::cout << "action " << (result.active ? result.clip : "none")
                  << " frame " << result.frame << '\n';
    }
    if (enemyHp <= 0) std::cout << "arena clear\n";
    else if (playerHp <= 0) std::cout << "defeated\n";
    return 0;
}
