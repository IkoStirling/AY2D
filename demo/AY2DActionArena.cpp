#include <AY2D/ActionClip2D.h>

#include <algorithm>
#include <iostream>
#include <string>

using namespace ayt::ay2d;

int main() {
    ActionFrame2D attackStart;
    attackStart.durationTicks = 2;
    attackStart.enterEvents = {1};
    attackStart.hurtBoxes = {{-0.2f, -0.4f, 0.2f, 0.4f}};
    ActionFrame2D attackActive;
    attackActive.durationTicks = 1;
    attackActive.hitBoxes = {{0.4f, -0.3f, 1.6f, 0.3f}};
    attackActive.enterEvents = {2};
    attackActive.hurtBoxes = attackStart.hurtBoxes;
    ActionFrame2D attackEnd;
    attackEnd.durationTicks = 1;
    attackEnd.cancelable = true;
    attackEnd.hurtBoxes = attackStart.hurtBoxes;

    ActionFrame2D dodgeActive;
    dodgeActive.durationTicks = 2;
    dodgeActive.invulnerable = true;
    dodgeActive.motionX = -0.35f;
    dodgeActive.enterEvents = {3};
    dodgeActive.hurtBoxes = attackStart.hurtBoxes;
    ActionFrame2D dodgeEnd;
    dodgeEnd.durationTicks = 1;
    dodgeEnd.cancelable = true;
    dodgeEnd.hurtBoxes = attackStart.hurtBoxes;

    ActionFrame2D idle;
    idle.cancelable = true;
    idle.hurtBoxes = attackStart.hurtBoxes;
    ActionFrame2D enemyJab = idle;
    enemyJab.hitBoxes = {{0.4f, -0.3f, 1.2f, 0.3f}};

    ActionLibrary2D clips{{{"attack", {attackStart, attackActive, attackEnd}, false},
                           {"dodge", {dodgeActive, dodgeEnd}, false},
                           {"idle", {idle}, true},
                           {"jab", {enemyJab}, false}}};
    ActionRuntime2D player(clips, 3);
    ActionRuntime2D enemy(clips, 3);
    int playerHp = 3;
    int enemyHp = 2;
    float playerX = 0.0f, playerY = 0.0f;
    float enemyX = 1.0f, enemyY = 0.0f;
    std::cout << "One-room 2D action arena. a=attack, d=dodge, .=wait, q=quit.\n";
    for (std::uint64_t tick = 0; playerHp > 0 && enemyHp > 0; ++tick) {
        std::cout << "tick " << tick << "  you " << playerHp << " HP  target "
                  << enemyHp << " HP > " << std::flush;
        std::string command;
        if (!std::getline(std::cin, command) || command == "q") break;
        ActionInput2D input;
        if (command == "a") input.requestedClip = "attack";
        if (command == "d") input.requestedClip = "dodge";
        if (command == ".") input.requestedClip = "idle";
        ActionInput2D enemyInput;
        if (tick % 5 == 4) enemyInput = {"jab", false, true};
        else if (tick % 5 == 0) enemyInput = {"idle", false};
        float playerDx = 0.0f, playerDy = 0.0f;
        float enemyDx = 0.0f, enemyDy = 0.0f;
        if (!player.previewMotion(tick, input, playerDx, playerDy)
            || !enemy.previewMotion(tick, enemyInput, enemyDx, enemyDy)) return 2;
        // The sample arena resolves motion against its simple bounds. A game
        // submits the same intent to its physics controller instead.
        const float nextPlayerX = std::clamp(playerX + playerDx, -2.0f, 2.0f);
        const float nextPlayerY = std::clamp(playerY + playerDy, -1.0f, 1.0f);
        const float nextEnemyX = std::clamp(enemyX + enemyDx, -2.0f, 2.0f);
        const float nextEnemyY = std::clamp(enemyY + enemyDy, -1.0f, 1.0f);
        const std::vector<ActionActor2D> actors{
            {1, &player, input, nextPlayerX, nextPlayerY, ActionPosition2D{playerX, playerY}},
            {2, &enemy, enemyInput, nextEnemyX, nextEnemyY, ActionPosition2D{enemyX, enemyY}}};
        std::vector<ActionStep2D> results;
        if (!stepActionGroup2D(tick, actors, results)) return 2;
        playerX = nextPlayerX; playerY = nextPlayerY;
        enemyX = nextEnemyX; enemyY = nextEnemyY;
        for (const auto& hit : results[0].hits)
            if (hit.target == 2) { --enemyHp; std::cout << "hit target\n"; }
        for (const auto& hit : results[1].hits)
            if (hit.target == 1) { --playerHp; std::cout << "enemy strike landed\n"; }
        if (tick % 5 == 4 && results[0].invulnerable)
            std::cout << "dodged incoming strike\n";
        std::cout << "action " << (results[0].active ? results[0].clip : "none")
                  << " frame " << results[0].frame << " at x=" << playerX << '\n';
    }
    if (enemyHp <= 0) std::cout << "arena clear\n";
    else if (playerHp <= 0) std::cout << "defeated\n";
    return 0;
}
