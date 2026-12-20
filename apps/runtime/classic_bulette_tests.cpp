#include "characters/conditions.h"
#include "characters/combat_rules.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "data/game.h"
#include "dungeon/classicabilities.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/entitypersistence.h"
#include "dungeon/monsters.h"
#include "dungeon/monsterscripts.h"
#include "graphics/display.h"
#include "graphics/messagelog.h"
#include "graphics/monstersprites.h"
#include "multiplayer/network_protocol.h"
#include "map/activemap.h"

#include <Arduino.h>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
void setup() {
    gameState = GAME_DUNGEON;
    dungeon.currentRoom = 0;
    dungeon.roomCount = 1;
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.entityCount = 0;
    combat = Combat{};
    for (Entity& e : dungeon.activeDungeonEntities) e = Entity{};
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            dungeon.rooms[0].map.tiles[y][x] = TILE_FLOOR;
}
Entity& playerAt(int x, int y) {
    Entity* player = spawnEntity(dungeon.entities, dungeon.entityCount,
        ENTITY_PLAYER, x, y);
    check(player != nullptr, "player spawn");
    player->character.team = TEAM_PLAYER;
    player->character.state = STATE_ALIVE;
    player->character.characterClass = CLASS_WIZARD;
    player->character.abilities = {10,10,10,10,10,10};
    player->character.health.currentHP = 200;
    player->character.health.maxHP = 200;
    return *player;
}
Entity& buletteAt(int x, int y) {
    Entity* bulette = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_BULETTE, x, y);
    check(bulette != nullptr, "Bulette spawn");
    bulette->turn.movementRemaining = 8;
    bulette->awareOfPlayer = true;
    return *bulette;
}
void definitionAndBudget() {
    const Monster* m = getMonster(MONSTER_BULETTE);
    check(MONSTER_BULETTE == 59 && m &&
        std::strcmp(m->name, "Bulette") == 0 &&
        m->challengeRating == CR_SEVEN && m->hitDice == 8 &&
        m->hitDieSides == 10 && m->baseAttack == 8 &&
        m->armorClass == 22 && m->fortitude == 11 &&
        m->reflex == 8 && m->will == 5 && m->speed == 8 &&
        m->acrobaticsBonus == 9 && m->weapon == ITEM_BITE &&
        m->primaryNaturalDamageSides == 8 &&
        m->primaryNaturalDamageDice == 2 &&
        m->sprite == bulette32x32 && m->walkSprite &&
        m->actionSprite && m->hitSprite,
        "Bulette stable ID and supplied definition");
    bool elite = false, boss = false;
    for (int level = 1; level <= 14; ++level)
        for (uint32_t roll = 0; roll < 120; ++roll) {
            const MonsterID normal = getThemedMonster(ENCOUNTER_SPIDER,
                0, level, DUNGEON_ENCOUNTER_NORMAL, roll);
            const MonsterID leader = getThemedBossMonster(ENCOUNTER_SPIDER,
                0, level, roll);
            check(level >= 10 || (normal != MONSTER_BULETTE &&
                leader != MONSTER_BULETTE), "level ten eligibility");
            elite |= normal == MONSTER_BULETTE;
            boss |= leader == MONSTER_BULETTE;
        }
    check(elite && boss && dungeonThemeContainsMonster(
        ENCOUNTER_SPIDER, MONSTER_BULETTE),
        "elite and boss pools include Bulette");
    Monster d10 = *m;
    d10.hitDice = 1;
    d10.abilities.constitution = 10;
    bool sawTen = false;
    for (int i = 0; i < 100; ++i)
        sawTen |= getMonsterMaxHP(d10) == 10;
    check(sawTen, "optional d10 hit die is rolled");
}
void leapAndClaws() {
    setup();
    Entity& bulette = buletteAt(2,5);
    Entity& target = playerAt(8,5);
    const BuletteLeapResult leap = tryBuletteLeap(bulette, target, 11);
    check(leap.outcome == BULETTE_LEAP_LANDED &&
        leap.fromX == 2 && leap.fromY == 5 &&
        leap.toX == bulette.x && leap.toY == bulette.y &&
        getEntityGridDistance(bulette,target) == 1 &&
        bulette.turn.moveActionUsed &&
        bulette.turn.standardActionUsed &&
        bulette.turn.movementRemaining == 0 &&
        hasCondition(bulette.character,CONDITION_BULETTE_LEAP_COOLDOWN),
        "DC 20 Leap lands adjacent and spends both actions");
    const AbilityVisualEvent event = getLastAbilityVisualEvent();
    check(event.animation == ANIM_BULETTE_LEAP &&
        event.sourceX == leap.fromX && event.sourceY == leap.fromY &&
        event.targetX == leap.toX && event.targetY == leap.toY,
        "jump animation event records source and landing");
    check(buletteLeapAnimationPhase(0) == 0 &&
        buletteLeapAnimationPhase(99) == 0 &&
        buletteLeapAnimationPhase(100) == 1 &&
        buletteLeapAnimationPhase(200) == 2 &&
        buletteLeapAnimationPhase(300) == 3,
        "non-blocking crouch, travel, landing frames expire at 300 ms");
    replayAbilityVisualEvent(event);
    check(getLastAbilityVisualEvent().serial == event.serial,
        "multiplayer visual replay retains Bulette Leap");

    combat.active = true;
    combat.phase = COMBAT_TURN;
    combat.buletteLeapActive = true;
    int rolledAttacks = 0;
    int landedDamage = 0;
    for (int index = 0; index < 4; ++index) {
        combat.monsterAttackPhase = MONSTER_ATTACK_NONE;
        combat.monsterIterativeAttackIndex = index;
        beginMonsterAttack(&bulette, &target, COMBAT_ATTACK_MELEE);
        check(combat.monsterAttackPhase == MONSTER_ATTACK_ROLL_RESULT &&
            combat.monsterIterativeAttackCount == 4 &&
            std::strstr(getGameMessage(), "Bulette claw") != nullptr,
            "each Leap claw resolves through normal attack path");
        if (combat.monsterAttackHit) {
            check(combat.monsterPendingDamage >= 1 &&
                combat.monsterPendingDamage <= 36,
                "claw uses 2d6 plus Strength and critical confirmation");
            landedDamage += combat.monsterPendingDamage;
            damageCharacter(target.character, combat.monsterPendingDamage);
        }
        ++rolledAttacks;
    }
    check(rolledAttacks == 4 &&
        bulette.turn.standardActionUsed &&
        target.character.health.currentHP == 200 - landedDamage,
        "four separate claw results apply damage without extra actions");
    PersistentEntity packed{}; Entity restored{};
    check(packPersistentEntity(bulette, packed) &&
        inflatePersistentEntity(packed, restored) &&
        restored.monsterID == MONSTER_BULETTE &&
        hasCondition(restored.character, CONDITION_BULETTE_LEAP_COOLDOWN),
        "Bulette identity and cooldown persist");
    for (int turn = 0; turn < 3; ++turn) {
        processConditionsAtTurnStart(bulette.character);
        check(hasCondition(bulette.character,
            CONDITION_BULETTE_LEAP_COOLDOWN),
            "three complete turns of Leap cooldown");
    }
    processConditionsAtTurnStart(bulette.character);
    check(!hasCondition(bulette.character,
        CONDITION_BULETTE_LEAP_COOLDOWN),
        "Leap ready on fourth subsequent turn");
    NetworkCharacterState sent{};
    sent.playerID = 1;
    sent.characterClass = CLASS_FIGHTER;
    sent.level = 10;
    sent.maxHP = sent.currentHP = 40;
    sent.conditionCount = 1;
    sent.conditions[0].type = CONDITION_BULETTE_LEAP_COOLDOWN;
    sent.conditions[0].roundsRemaining = 3;
    uint8_t wire[NETWORK_MAX_PAYLOAD_SIZE] = {};
    size_t wireSize = 0;
    NetworkCharacterState received{};
    check(encodeNetworkCharacterState(sent,wire,sizeof(wire),wireSize) &&
        decodeNetworkCharacterState(wire,wireSize,received) &&
        received.conditionCount == 1 &&
        received.conditions[0].type == CONDITION_BULETTE_LEAP_COOLDOWN &&
        received.conditions[0].roundsRemaining == 3,
        "network condition wire retains Leap cooldown");
}
void failedChargeAndWalls() {
    setup();
    Entity& bulette = buletteAt(2,5);
    Entity& target = playerAt(8,5);
    const BuletteLeapResult failed = tryBuletteLeap(bulette,target,10);
    check(failed.outcome == BULETTE_LEAP_CHARGED &&
        getEntityGridDistance(bulette,target) == 1 &&
        bulette.turn.moveActionUsed && !bulette.turn.standardActionUsed &&
        getConditionAttackModifier(bulette.character) == 2 &&
        getEntityArmorClass(bulette) == 20,
        "failed Acrobatics check uses legal +2/-2 charge");
    processConditionsAtTurnStart(bulette.character);
    check(!hasCondition(bulette.character,CONDITION_BULETTE_CHARGING) &&
        getEntityArmorClass(bulette) == 22,
        "charge AC penalty ends on next Bulette turn");
    setup();
    Entity& blocked = buletteAt(2,5);
    Entity& beyond = playerAt(8,5);
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        dungeon.rooms[0].map.tiles[y][6] = TILE_WALL;
    check(tryBuletteLeap(blocked,beyond,20).outcome ==
        BULETTE_LEAP_UNAVAILABLE && blocked.x == 2 &&
        !blocked.turn.moveActionUsed,
        "wall blocks both landing and charge");
}
void savageBite() {
    check(buletteSavageBiteDamage(2,6) == 11 &&
        buletteSavageBiteDamage(16,6) == 25,
        "Savage Bite adds floor(1.5 Strength modifier)");
    const AttackRollResult threatened = resolveAttackRoll(
        19,14,20,19,false,19);
    check(threatened.criticalThreat && threatened.criticalConfirmed,
        "Savage Bite uses 19-20 confirmed x2 critical path");
    setup();
    Entity& bulette = buletteAt(4,5);
    Entity& target = playerAt(6,5);
    beginMonsterAttack(&bulette,&target,COMBAT_ATTACK_MELEE);
    check(std::strstr(getGameMessage(),"Savage Bite") != nullptr &&
        combat.monsterIterativeAttackCount == 1,
        "adjacent Bulette identifies its single Savage Bite");
}
void aiMessages() {
    bool sawLeap = false, sawCharge = false;
    for (uint32_t seed = 1; seed <= 64 && (!sawLeap || !sawCharge); ++seed) {
        setup();
        Entity& bulette = buletteAt(2,5);
        playerAt(8,5);
        combat.active = true;
        combat.phase = COMBAT_TURN;
        randomSeed(seed);
        performMovementPhase(&bulette);
        if (combat.buletteLeapActive) {
            sawLeap = true;
            check(std::strcmp(getGameMessage(),"Bulette uses Leap!") == 0 &&
                combat.buletteLeapStage == 1,
                "successful AI announces Leap once");
            bulette.turn.monsterState = MONSTER_ACTION;
            combat.buletteLeapStartedAt = millis() - 360;
            runMonsterTurn(&bulette);
            check(combat.buletteLeapStage == 2 &&
                std::strstr(getGameMessage(),
                    "Bulette lands with a tremendous") != nullptr,
                "landing has its own visible message");
            combat.buletteLeapStartedAt = millis() - 350;
            runMonsterTurn(&bulette);
            check(combat.buletteLeapStage == 3 &&
                combat.monsterAttackPhase == MONSTER_ATTACK_ROLL_RESULT &&
                combat.monsterIterativeAttackCount == 4,
                "landing starts four-claw attack sequence");
        } else if (hasCondition(bulette.character,
            CONDITION_BULETTE_CHARGING)) {
            sawCharge = true;
            check(std::strstr(getGameMessage(),
                "Bulette fails its Leap") != nullptr,
                "failed AI Leap announces charge fallback");
        }
    }
    check(sawLeap && sawCharge,
        "deterministic AI seeds cover success and charge failure");
}
}
int main() {
    try {
        randomSeed(59);
        definitionAndBudget();
        leapAndClaws();
        failedChargeAndWalls();
        savageBite();
        aiMessages();
        std::cout << "Bulette definition, Leap, charge, claws, bite, animation, and persistence passed.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAILED: " << e.what() << '\n';
        return 1;
    }
}
