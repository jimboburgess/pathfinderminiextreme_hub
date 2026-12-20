#include "characters/conditions.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "dungeon/classicabilities.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/entitypersistence.h"
#include "dungeon/monsters.h"
#include "dungeon/monsterscripts.h"
#include "graphics/display.h"
#include "graphics/monstersprites.h"
#include "multiplayer/network_protocol.h"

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
    for (Entity& e : dungeon.activeDungeonEntities) e = Entity{};
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            dungeon.rooms[0].map.tiles[y][x] = TILE_FLOOR;
}
Entity& playerAt(int x, int y) {
    Entity* p = spawnEntity(dungeon.entities, dungeon.entityCount,
        ENTITY_PLAYER, x, y);
    check(p != nullptr, "player spawn");
    p->character.team = TEAM_PLAYER;
    p->character.state = STATE_ALIVE;
    p->character.characterClass = CLASS_WIZARD;
    p->character.health.currentHP = 30;
    p->character.health.maxHP = 30;
    return *p;
}
void definition() {
    const Monster* m = getMonster(MONSTER_PHASE_SPIDER);
    check(MONSTER_PHASE_SPIDER == 58 && m &&
        std::strcmp(m->name, "Phase Spider") == 0 &&
        m->challengeRating == CR_FIVE && m->hitDice == 7 &&
        m->baseAttack == 5 && m->armorClass == 18 &&
        m->fortitude == 8 && m->reflex == 5 && m->will == 3 &&
        m->speed == 8 && m->weapon == ITEM_BITE &&
        m->primaryNaturalDamageSides == 8 &&
        m->poison.saveDC == 18 && m->sprite == phaseSpider32x32 &&
        m->walkSprite && m->actionSprite && m->hitSprite,
        "Phase Spider definition and stable sprite");
    bool seen = false;
    for (int level = 1; level <= 12; ++level)
        for (uint32_t roll = 0; roll < 80; ++roll) {
            const MonsterID id = getThemedMonster(ENCOUNTER_SPIDER, 0,
                level, DUNGEON_ENCOUNTER_NORMAL, roll);
            check(level >= 9 || id != MONSTER_PHASE_SPIDER,
                "minimum level nine");
            seen |= id == MONSTER_PHASE_SPIDER;
        }
    check(seen && dungeonThemeContainsMonster(ENCOUNTER_SPIDER,
        MONSTER_PHASE_SPIDER), "elite pool eligibility");
}
void shiftAndPersistence() {
    setup();
    Entity* spider = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_PHASE_SPIDER, 2, 5);
    check(spider && spider->spriteWidth == 32, "large footprint");
    Entity& target = playerAt(8, 5);
    spider->turn.movementRemaining = 8;
    const PhaseShiftResult first = tryPhaseSpiderShift(*spider, target, 0);
    check(first.shifted && first.fromX == 2 && first.fromY == 5 &&
        first.toX == spider->x && first.toY == spider->y &&
        first.toX - first.fromX <= 5 &&
        spider->turn.moveActionUsed && spider->turn.movementRemaining == 0 &&
        !spider->turn.standardActionUsed &&
        hasCondition(spider->character, CONDITION_PHASE_SHIFT_COOLDOWN),
        "valid phase uses only movement and preserves bite action");
    const AbilityVisualEvent event = getLastAbilityVisualEvent();
    check(event.animation == ANIM_PHASE_SHIFT &&
        event.sourceX == first.fromX && event.sourceY == first.fromY &&
        event.targetX == first.toX && event.targetY == first.toY,
        "phase event carries source and destination");
    replayAbilityVisualEvent(event);
    check(getLastAbilityVisualEvent().serial == event.serial &&
        getLastAbilityVisualEvent().animation == ANIM_PHASE_SHIFT,
        "multiplayer event replay");
    PersistentEntity packed{}; Entity restored{};
    check(packPersistentEntity(*spider, packed) &&
        inflatePersistentEntity(packed, restored) &&
        restored.monsterID == MONSTER_PHASE_SPIDER &&
        restored.x == spider->x && restored.y == spider->y &&
        hasCondition(restored.character, CONDITION_PHASE_SHIFT_COOLDOWN),
        "room persistence retains identity, destination, and cooldown");
    spider->turn.moveActionUsed = false;
    spider->turn.movementRemaining = 8;
    check(!tryPhaseSpiderShift(*spider, target, 1).shifted,
        "cannot phase twice immediately");
    for (int turn = 0; turn < 2; ++turn) {
        processConditionsAtTurnStart(spider->character);
        check(hasCondition(spider->character,
            CONDITION_PHASE_SHIFT_COOLDOWN),
            "two complete turns of cooldown");
    }
    processConditionsAtTurnStart(spider->character);
    check(!hasCondition(spider->character, CONDITION_PHASE_SHIFT_COOLDOWN),
        "phase becomes available on third subsequent turn");
    NetworkCharacterState sent{};
    sent.playerID = 1;
    sent.characterClass = CLASS_WIZARD;
    sent.level = 9;
    sent.maxHP = sent.currentHP = 30;
    sent.conditionCount = 1;
    sent.conditions[0].type = CONDITION_PHASE_SHIFT_COOLDOWN;
    sent.conditions[0].roundsRemaining = 2;
    uint8_t wire[NETWORK_MAX_PAYLOAD_SIZE] = {};
    size_t wireSize = 0;
    NetworkCharacterState received{};
    check(encodeNetworkCharacterState(sent, wire, sizeof(wire), wireSize) &&
        decodeNetworkCharacterState(wire, wireSize, received) &&
        received.conditionCount == 1 &&
        received.conditions[0].type == CONDITION_PHASE_SHIFT_COOLDOWN &&
        received.conditions[0].roundsRemaining == 2,
        "network condition wire retains phase cooldown");
}
void placement() {
    setup();
    Entity* spider = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_PHASE_SPIDER, 2, 5);
    Entity& target = playerAt(8, 5);
    spider->turn.movementRemaining = 8;
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        dungeon.rooms[0].map.tiles[y][6] = TILE_WALL;
    const PhaseShiftResult stopped = tryPhaseSpiderShift(*spider, target, 0);
    check(!stopped.shifted || stopped.toX + 1 < 6,
        "phase cannot cross into disconnected or locked area");
    if (stopped.shifted) {
        removeCondition(spider->character, CONDITION_PHASE_SHIFT_COOLDOWN);
        spider->turn.moveActionUsed = false;
        spider->turn.movementRemaining = 8;
    }
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        dungeon.rooms[0].map.tiles[y][6] = TILE_FLOOR;
    Entity* blocker = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_GIANT_SPIDER, 5, 5);
    check(blocker != nullptr, "occupied footprint fixture");
    const PhaseShiftResult around = tryPhaseSpiderShift(*spider, target, 2);
    check(!around.shifted ||
        (spider->x + 1 < blocker->x || blocker->x + 1 < spider->x ||
         spider->y + 1 < blocker->y || blocker->y + 1 < spider->y),
        "phase destination cannot overlap another creature");
}
void aiMovement() {
    setup();
    Entity* spider = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_PHASE_SPIDER, 2, 5);
    Entity& target = playerAt(8, 5);
    spider->awareOfPlayer = true;
    spider->turn.movementRemaining = 8;
    const uint8_t originalX = spider->x;
    performMovementPhase(spider);
    check(spider->x != originalX && spider->turn.moveActionUsed &&
        !spider->turn.standardActionUsed &&
        hasCondition(spider->character, CONDITION_PHASE_SHIFT_COOLDOWN),
        "combat AI phases as a movement action");
    check(target.character.health.currentHP == 30,
        "phase does not grant a free attack");
}
}
int main() {
    try {
        randomSeed(58);
        definition();
        shiftAndPersistence();
        placement();
        aiMovement();
        std::cout << "Phase Spider definition, shift, cooldown, visual event, and persistence passed.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAILED: " << e.what() << '\n';
        return 1;
    }
}
