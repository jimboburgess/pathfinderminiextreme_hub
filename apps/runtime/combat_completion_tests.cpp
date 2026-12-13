#include "runtime.h"
#include "controller_slots.h"
#include "characters/conditions.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "input/menu.h"
#include "map/activemap.h"
#include "map/mapeffects.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace pfme::runtime;

void check(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}

void wait(unsigned milliseconds)
{
    while (milliseconds != 0)
    {
        const unsigned step = std::min(milliseconds, 10u);
        advance(step);
        milliseconds -= step;
    }
}

void tap(const char* action)
{
    check(controllerInput(0, action, true), "input down");
    wait(30);
    check(controllerInput(0, action, false), "input up");
    wait(310);
}

void enterTestDungeon()
{
    tap("a"); tap("a"); tap("a"); tap("a"); tap("a"); tap("encoder");
    check(gameState == GAME_TOWN, "town");
    tap("cw"); tap("cw"); tap("a");
    if (menuState.isOpen) tap("a");
    check(gameState == GAME_DUNGEON, "dungeon");
}

Entity* prepareActor()
{
    Entity* actor = getActiveMapPlayer();
    check(actor != nullptr, "actor");
    for (uint8_t index = 0; index < dungeon.entityCount; ++index)
        if (&dungeon.entities[index] != actor)
            dungeon.entities[index] = Entity{};
    actor->active = true;
    actor->x = 6;
    actor->y = 6;
    actor->character.state = STATE_ALIVE;
    actor->character.team = TEAM_PLAYER;
    actor->character.health.currentHP = 30;
    actor->character.health.maxHP = 30;
    actor->turn = TurnState{};
    combat = Combat{};
    return actor;
}

Entity* addMonster(int x, int y,
                   MonsterID monsterID = MONSTER_GOBLIN_SCIMITAR)
{
    Entity* monster = spawnMonster(
        dungeon.entities, dungeon.entityCount, monsterID,
        static_cast<uint8_t>(x), static_cast<uint8_t>(y));
    check(monster != nullptr, "monster");
    monster->active = true;
    monster->awareOfPlayer = true;
    monster->character.state = STATE_ALIVE;
    monster->character.team = TEAM_MONSTER;
    monster->character.health.currentHP = 1;
    monster->character.health.maxHP = 1;
    return monster;
}

void prepareCombat(Entity& actor, Entity** monsters, uint8_t monsterCount,
                   uint8_t currentTurnIndex = 0)
{
    combat = Combat{};
    combat.active = true;
    combat.phase = COMBAT_TURN;
    combat.waitingForPlayer = currentTurnIndex == 0;
    combat.combatantCount = static_cast<uint8_t>(monsterCount + 1);
    combat.currentTurnIndex = currentTurnIndex;
    combat.initiativeOrder[0] = &actor;
    for (uint8_t index = 0; index < monsterCount; ++index)
        combat.initiativeOrder[index + 1] = monsters[index];
    actor.turn = TurnState{};
    actor.turn.turnActive = currentTurnIndex == 0;
    actor.turn.movementRemaining = 6;
}

void completePendingCombat()
{
    updateCombat();
    if (combat.active) updateCombat();
}
}

int main()
{
    try
    {
        EnemyTurnWatchdog watchdog;
        watchdog.reset(100);
        check(!watchdog.expired(3099), "enemy turn remains valid before 3s");
        check(watchdog.expired(3100), "unresolved enemy turn expires at 3s");
        watchdog.reset(100);
        check(!watchdog.expired(2900, 1, 1), "attack phase begins grace");
        check(!watchdog.expired(5500, 1, 2), "advancing attack phase has grace");
        check(!watchdog.expired(5600), "presentation wait is excluded");
        check(watchdog.expired(5800), "active decision time remains bounded");
        watchdog.reset(100);
        check(!watchdog.expired(2900, 1, 1), "pending phase starts");
        check(watchdog.expired(5900, 1, 1), "stalled presentation expires");
        watchdog.reset(UINT32_MAX - 1000);
        check(!watchdog.expired(998), "watchdog handles clock wrap");
        check(watchdog.expired(1999), "watchdog expires after clock wrap");
        watchdog.reset(100);
        watchdog.noteProgress(2400);
        check(!watchdog.expired(5300), "completed action resets inactivity");
        check(watchdog.expired(5400), "failed decisions do not reset inactivity");
        watchdog.reset(0);
        for (uint32_t second = 1; second < 20; ++second)
            check(!watchdog.expired(second * 1000, 1,
                                    static_cast<uint8_t>(second % 2 + 1)),
                  "progressing presentation remains below hard cap");
        check(watchdog.expired(20000, 1, 2),
              "whole monster turn has a hard upper limit");
        initializeControllers(2);
        ControllerState state;
        check(bindController(0, state), "bind controller");
        enterTestDungeon();

        Entity* actor = prepareActor();
        Entity* detectingEnemy = addMonster(7, 6);
        Entity* unawareEnemy = addMonster(12, 10);
        unawareEnemy->awareOfPlayer = false;
        unawareEnemy->revealedToPlayer = false;
        startCombat();
        check(combat.active && combat.combatantCount == 3,
              "combat start enrolls every living room enemy");
        check(!unawareEnemy->awareOfPlayer,
              "initiative enrollment does not reveal unaware enemy");
        const uint16_t originalRound = combat.combatRound;
        const int unawareInitiative = unawareEnemy->character.initiative;
        applyCombatDamage(*detectingEnemy, 1);
        check(combat.active && combat.combatantCount == 2 &&
                  combat.combatRound == originalRound,
              "first enemy defeat preserves encounter and round");
        unawareEnemy->awareOfPlayer = true;
        startCombat();
        check(combat.combatantCount == 2 &&
                  unawareEnemy->character.initiative == unawareInitiative &&
                  combat.combatRound == originalRound,
              "new awareness preserves initiative and round");
        applyCombatDamage(*unawareEnemy, 1);
        completePendingCombat();
        check(!combat.active, "final enrolled enemy defeat ends combat");

        actor = prepareActor();
        Entity* onlyEnemy = addMonster(7, 6);
        Entity* oneEnemy[] = {onlyEnemy};
        prepareCombat(*actor, oneEnemy, 1);
        applyEnvironmentalDamage(*onlyEnemy, 1);
        check(onlyEnemy->character.state == STATE_DEAD,
              "environmental damage defeats final enemy");
        check(combat.combatantCount == 1 && combat.initiativeOrder[0] == actor,
              "defeated enemy is removed from initiative immediately");
        completePendingCombat();
        check(!combat.active, "only-enemy combat ends without another action");
        check(combat.combatantCount == 0 && combat.currentTurnIndex == 0,
              "combat cleanup clears initiative state");
        check(!actor->turn.turnActive && !actor->turn.moveActionUsed &&
                  !actor->turn.standardActionUsed,
              "combat cleanup resets turn actions");

        actor = prepareActor();
        Entity* preInitiativeEnemy = addMonster(7, 6);
        Entity* preInitiativeEnemies[] = {preInitiativeEnemy};
        prepareCombat(*actor, preInitiativeEnemies, 1);
        combat.phase = COMBAT_INITIATIVE;
        applyCombatDamage(*preInitiativeEnemy, 1);
        completePendingCombat();
        check(!combat.active,
              "enemy defeated before its first initiative turn ends combat");

        actor = prepareActor();
        Entity* firstEnemy = addMonster(7, 6);
        Entity* lastEnemy = addMonster(8, 6);
        Entity* twoEnemies[] = {firstEnemy, lastEnemy};
        prepareCombat(*actor, twoEnemies, 2);
        applyCombatDamage(*firstEnemy, 1);
        check(combat.active && combat.phase == COMBAT_TURN,
              "combat continues while a hostile remains");
        check(combat.combatantCount == 2 && combat.initiativeOrder[1] == lastEnemy,
              "dead non-current enemy is compacted from initiative");
        const uint32_t experienceAfterFirst = combat.experienceGained;
        applyCombatDamage(*firstEnemy, 20);
        check(combat.experienceGained == experienceAfterFirst,
              "defeat rewards are not awarded twice");
        actor->turn.moveActionUsed = false;
        actor->turn.standardActionUsed = false;
        actor->turn.movementRemaining = 6;
        applyCombatDamage(*lastEnemy, 1);
        check(actor->turn.movementRemaining == 6 &&
                  !actor->turn.moveActionUsed && !actor->turn.standardActionUsed,
              "final defeat does not require unused actions to be spent");
        completePendingCombat();
        check(!combat.active, "last-of-several combat ends");

        actor = prepareActor();
        Entity* currentEnemy = addMonster(7, 6);
        Entity* currentEnemies[] = {currentEnemy};
        prepareCombat(*actor, currentEnemies, 1, 1);
        applyCombatDamage(*currentEnemy, 1);
        check(combat.combatantCount == 1,
              "dead active initiative entry is removed");
        completePendingCombat();
        check(!combat.active, "active-enemy defeat ends combat");

        actor = prepareActor();
        Entity* skippedEnemy = addMonster(7, 6);
        Entity* followingEnemy = addMonster(8, 6);
        Entity* orderedEnemies[] = {skippedEnemy, followingEnemy};
        prepareCombat(*actor, orderedEnemies, 2, 1);
        applyCombatDamage(*skippedEnemy, 1);
        nextTurn();
        check(combat.active && getCurrentCombatant() == followingEnemy,
              "removing the active enemy does not skip the following turn");

        actor = prepareActor();
        Entity* staleEnemy = addMonster(7, 6);
        Entity* staleEnemies[] = {staleEnemy};
        prepareCombat(*actor, staleEnemies, 1);
        staleEnemy->character.state = STATE_DEAD;
        staleEnemy->character.health.currentHP = 0;
        completePendingCombat();
        check(!combat.active,
              "stale dead initiative entry cannot keep combat active");

        actor = prepareActor();
        Entity* poisonedEnemy = addMonster(7, 6);
        Entity* poisonedEnemies[] = {poisonedEnemy};
        prepareCombat(*actor, poisonedEnemies, 1, 1);
        TimedDamageEffect ongoingDamage{};
        ongoingDamage.damageType = DAMAGE_ACID;
        ongoingDamage.diceCount = 1;
        ongoingDamage.diceSides = 1;
        ongoingDamage.roundsRemaining = 1;
        check(addTimedDamageEffect(poisonedEnemy->character, ongoingDamage),
              "ongoing damage fixture applies");
        resetActions(poisonedEnemy);
        wait(6000);
        completePendingCombat();
        check(!combat.active,
              "final enemy defeated by ongoing damage ends combat");

        actor = prepareActor();
        Entity* participatingEnemy = addMonster(7, 6);
        Entity* unrelatedEnemy = addMonster(12, 10);
        Entity* participatingEnemies[] = {participatingEnemy};
        prepareCombat(*actor, participatingEnemies, 1);
        MapEffect persistentEffect{};
        persistentEffect.active = true;
        persistentEffect.type = MAP_EFFECT_GREASE;
        persistentEffect.x = actor->x;
        persistentEffect.y = actor->y;
        persistentEffect.roundsRemaining = 2;
        check(addMapEffect(persistentEffect) != nullptr,
              "persistent environmental effect fixture applies");
        MapEffect encounterEffect = persistentEffect;
        encounterEffect.type = MAP_EFFECT_WEB;
        encounterEffect.x = actor->x + 1;
        encounterEffect.expiresWithCombat = true;
        encounterEffect.roundsRemaining = 0;
        check(addMapEffect(encounterEffect) != nullptr,
              "combat-duration effect fixture applies");
        applyCombatDamage(*participatingEnemy, 1);
        completePendingCombat();
        check(!combat.active && unrelatedEnemy->character.state == STATE_ALIVE,
              "enemy outside initiative does not prevent completion");
        check(hasMapEffectAt(MAP_EFFECT_GREASE, actor->x, actor->y) &&
                  !hasMapEffectAt(MAP_EFFECT_WEB, actor->x + 1, actor->y),
              "cleanup preserves persistent effects and expires combat effects");

        actor = prepareActor();
        addMonster(7, 6);
        startCombat();
        check(combat.active && combat.combatantCount == 2,
              "real startCombat begins an encounter after prior cleanup");
        actor->character.health.currentHP = 1;
        applyCombatDamage(*actor, 1);
        check(!combat.active && actor->character.state == STATE_UNCONSCIOUS,
              "player defeat still aborts combat");

        actor = prepareActor();
        Entity* choker = addMonster(7, 6, MONSTER_CHOKER);
        Entity* ooze = addMonster(8, 6, MONSTER_GRAY_OOZE);
        Entity* chokerOoze[] = {choker, ooze};
        prepareCombat(*actor, chokerOoze, 2, 1);
        applyCombatDamage(*choker, 1);
        nextTurn();
        check(getCurrentCombatant() == ooze,
              "Choker defeat transfers initiative to Gray Ooze");
        ooze->turn.monsterState = MONSTER_THINKING;
        combat.nextMonsterStep = millis() + 100000;
        wait(2990);
        check(getCurrentCombatant() == ooze,
              "watchdog does not interrupt early");
        wait(20);
        check(getCurrentCombatant() == actor && combat.active,
              "stalled Gray Ooze turn advances without ending encounter");

        actor = prepareActor();
        Entity* playtestChoker = addMonster(7, 6, MONSTER_CHOKER);
        Entity* spectator = addMonster(8, 6, MONSTER_SPECTATOR);
        Entity* lesserOoze = addMonster(9, 6, MONSTER_LESSER_GRAY_OOZE);
        lesserOoze->awareOfPlayer = false;
        Entity* playtestEnemies[] = {playtestChoker, spectator, lesserOoze};
        prepareCombat(*actor, playtestEnemies, 3, 1);
        applyCombatDamage(*playtestChoker, 1);
        nextTurn();
        check(getCurrentCombatant() == spectator,
              "Spectator follows defeated Choker");
        spectator->turn.monsterState = MONSTER_END;
        nextTurn();
        check(getCurrentCombatant() == lesserOoze,
              "Lesser Gray Ooze follows Spectator");
        combat.nextMonsterStep = millis() + 100000;
        wait(3010);
        check(getCurrentCombatant() == actor && combat.active,
              "unaware Lesser Gray Ooze advances without AI entry");

        actor = prepareActor();
        Entity* firstStall = addMonster(8, 6, MONSTER_SPECTATOR);
        Entity* secondStall = addMonster(9, 6, MONSTER_LESSER_GRAY_OOZE);
        Entity* consecutive[] = {firstStall, secondStall};
        prepareCombat(*actor, consecutive, 2, 1);
        resetActions(firstStall);
        combat.nextMonsterStep = millis() + 100000;
        wait(3010);
        check(getCurrentCombatant() == secondStall,
              "first stalled monster advances");
        combat.nextMonsterStep = millis() + 100000;
        wait(3010);
        check(getCurrentCombatant() == actor,
              "consecutive stalled monster advances");

        actor = prepareActor();
        Entity* unaware = addMonster(12, 10, MONSTER_GRAY_OOZE);
        unaware->awareOfPlayer = false;
        Entity* unawareOnly[] = {unaware};
        prepareCombat(*actor, unawareOnly, 1, 1);
        combat.nextMonsterStep = millis() + 100000;
        wait(3010);
        check(getCurrentCombatant() == actor,
              "stalled unaware enemy does not hold initiative");

        actor = prepareActor();
        Entity* blocked = addMonster(12, 10, MONSTER_GRAY_OOZE);
        Entity* blockedOnly[] = {blocked};
        prepareCombat(*actor, blockedOnly, 1, 1);
        blocked->turn.monsterState = MONSTER_MOVE;
        combat.nextMonsterStep = millis() + 100000;
        wait(3010);
        check(getCurrentCombatant() == actor,
              "unreachable or stalled movement forfeits turn");
        wait(3010);
        check(getCurrentCombatant() == actor,
              "player turns have no watchdog deadline");

        actor = prepareActor();
        Entity* normal = addMonster(7, 6, MONSTER_GRAY_OOZE);
        Entity* normalOnly[] = {normal};
        prepareCombat(*actor, normalOnly, 1, 1);
        normal->turn.monsterState = MONSTER_END;
        combat.nextMonsterStep = millis();
        wait(20);
        check(getCurrentCombatant() == actor,
              "ordinary monster turn uses normal completion");

        std::cout << "Combat completion regression tests passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
