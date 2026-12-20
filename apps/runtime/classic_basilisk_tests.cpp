#include "characters/conditions.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "data/game.h"
#include "dungeon/classicabilities.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/entitypersistence.h"
#include "dungeon/monsters.h"
#include "dungeon/supernaturalundead.h"
#include "graphics/display.h"
#include "graphics/monstersprites.h"
#include "multiplayer/network_protocol.h"

#include <Arduino.h>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool good, const char* text) {
    if (!good) throw std::runtime_error(text);
}

void setup() {
    gameState = GAME_DUNGEON;
    dungeon.currentRoom = 0;
    dungeon.roomCount = 1;
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.entityCount = 0;
    for (Entity& entity : dungeon.activeDungeonEntities) entity = Entity{};
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            dungeon.rooms[0].map.tiles[y][x] = TILE_FLOOR;
}

Entity& targetAt(int x, int y) {
    Entity* player = spawnEntity(dungeon.entities, dungeon.entityCount,
        ENTITY_PLAYER, x, y);
    check(player != nullptr, "player fixture");
    player->character.state = STATE_ALIVE;
    player->character.team = TEAM_PLAYER;
    player->character.characterClass = CLASS_ROGUE;
    player->character.level = 1;
    player->character.speed = 6;
    player->character.abilities = {10, 14, 10, 10, 10, 10};
    player->character.health.currentHP = 40;
    player->character.health.maxHP = 40;
    return *player;
}

void definitionAndPools() {
    const Monster* m = getMonster(MONSTER_BASILISK);
    check(MONSTER_BASILISK == 57 && m &&
        std::strcmp(m->name, "Basilisk") == 0 &&
        m->challengeRating == CR_FIVE && m->hitDice == 7 &&
        m->baseAttack == 5 && m->armorClass == 19 &&
        m->fortitude == 7 && m->reflex == 1 && m->will == 6 &&
        m->speed == 4 && m->weapon == ITEM_BITE &&
        m->primaryNaturalDamageSides == 8 &&
        m->abilities.strength == 16 && m->abilities.dexterity == 8 &&
        m->abilities.constitution == 15 && m->abilities.intelligence == 2 &&
        m->abilities.wisdom == 13 && m->abilities.charisma == 11 &&
        m->sprite == basilisk32x32 && m->walkSprite &&
        m->actionSprite && m->hitSprite,
        "Basilisk stats, stable ID, and 32x32 art");
    bool regular = false, boss = false;
    for (uint8_t level = 1; level <= 12; ++level)
        for (uint32_t roll = 0; roll < 100; ++roll) {
            const MonsterID first = getThemedMonster(ENCOUNTER_SPIDER, 0,
                level, DUNGEON_ENCOUNTER_NORMAL, roll);
            const MonsterID second = getThemedMonster(ENCOUNTER_SPIDER, 1,
                level, DUNGEON_ENCOUNTER_NORMAL, roll);
            const MonsterID leader = getThemedBossMonster(
                ENCOUNTER_SPIDER, 0, level, roll);
            check((first != MONSTER_BASILISK && leader != MONSTER_BASILISK) ||
                level >= 7, "minimum dungeon level seven");
            check(second != MONSTER_BASILISK &&
                getThemedBossMonster(ENCOUNTER_SPIDER, 1, level, roll) !=
                    MONSTER_BASILISK,
                "at most one Basilisk per ordinary or boss encounter");
            regular |= first == MONSTER_BASILISK;
            boss |= leader == MONSTER_BASILISK;
        }
    check(regular && boss &&
        dungeonThemeContainsMonster(ENCOUNTER_SPIDER, MONSTER_BASILISK),
        "eligible elite and intermediate boss");
}

void gazeAndRecovery() {
    setup();
    Entity* basilisk = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_BASILISK, 3, 4);
    check(basilisk && basilisk->spriteWidth == 32 &&
        getEntityArmorClass(*basilisk) == 19, "shared spawn and AC");
    Entity& target = targetAt(7, 4);
    check(canBasiliskGaze(*basilisk, target), "four-tile gaze is eligible");
    target.x = 12;
    check(!canBasiliskGaze(*basilisk, target), "range is enforced");
    target.x = 7;
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        dungeon.rooms[0].map.tiles[y][6] = TILE_WALL;
    check(!canBasiliskGaze(*basilisk, target), "wall blocks gaze");
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        dungeon.rooms[0].map.tiles[y][6] = TILE_FLOOR;
    const int reflexBefore = getReflexSave(target.character);
    const BasiliskGazeResult first = tryBasiliskGaze(*basilisk, target, 1);
    check(first.attempted && first.partial &&
        !first.full && basilisk->turn.standardActionUsed &&
        hasCondition(target.character, CONDITION_PARTIAL_PETRIFICATION) &&
        getEffectiveSpeed(target.character) == 3 &&
        getConditionAttackModifier(target.character) == -2 &&
        getEntitySavingThrowBonus(target, SAVE_REFLEX) ==
            getReflexSave(target.character) &&
        getReflexSave(target.character) == reflexBefore - 2,
        "failed first save applies partial penalties and standard action");
    check(getLastAbilityVisualEvent().animation == ANIM_PETRIFYING_GAZE &&
        getLastAbilityVisualEvent().sourceX == basilisk->x &&
        getLastAbilityVisualEvent().targetX == target.x,
        "gaze queues a directional synchronized visual event");
    check(!canBasiliskGaze(*basilisk, target),
        "standard action and cooldown prevent immediate repeat");
    basilisk->turn.standardActionUsed = false;
    for (int turn = 0; turn < 3; ++turn) {
        processConditionsAtTurnStart(basilisk->character);
        check(!canBasiliskGaze(*basilisk, target),
            "three complete cooldown turns block gaze");
    }
    processConditionsAtTurnStart(basilisk->character);
    check(canBasiliskGaze(*basilisk, target),
        "gaze is ready after three cooldown turns");
    const BasiliskGazeResult second = tryBasiliskGaze(*basilisk, target, 1);
    check(second.attempted && second.full &&
        !hasCondition(target.character,
            CONDITION_PARTIAL_PETRIFICATION) &&
        hasCondition(target.character, CONDITION_FULL_PETRIFICATION) &&
        !canCharacterAct(target.character) &&
        getEffectiveSpeed(target.character) == 0 &&
        target.character.state == STATE_ALIVE,
        "second failed save fully petrifies without defeating target");
    target.character.abilities.constitution = 1; // even 20 cannot pass DC 17
    const ConditionTurnResult one =
        processConditionsAtTurnStart(target.character);
    const ConditionTurnResult two =
        processConditionsAtTurnStart(target.character);
    check(one.actionPrevented && two.actionPrevented &&
        !hasCondition(target.character, CONDITION_FULL_PETRIFICATION) &&
        hasCondition(target.character, CONDITION_PETRIFICATION_IMMUNE) &&
        canCharacterAct(target.character),
        "full petrification ends after exactly two affected turns");
    basilisk->turn.standardActionUsed = false;
    removeCondition(basilisk->character,
        CONDITION_BASILISK_GAZE_COOLDOWN);
    check(!canBasiliskGaze(*basilisk, target),
        "temporary immunity blocks reapplication");
    for (int n = 0; n < 3; ++n)
        processConditionsAtTurnStart(target.character);
    check(!hasCondition(target.character, CONDITION_PETRIFICATION_IMMUNE) &&
        canBasiliskGaze(*basilisk, target),
        "immunity expires after three turns");
    const BasiliskGazeResult renewed =
        tryBasiliskGaze(*basilisk, target, 20);
    // Constitution 1 makes even a natural 20 insufficient; restore to check
    // the successful-save path without changing the gaze implementation.
    check(renewed.attempted && renewed.partial,
        "post-immunity gaze can affect target again");
    target.character.abilities.constitution = 18;
    const ConditionTurnResult recovery =
        processConditionsAtTurnStart(target.character);
    check(recovery.petrificationRecovered &&
        !hasCondition(target.character,
            CONDITION_PARTIAL_PETRIFICATION),
        "new Fortitude save can end partial petrification");
    basilisk->turn.standardActionUsed = false;
    removeCondition(basilisk->character,
        CONDITION_BASILISK_GAZE_COOLDOWN);
    const BasiliskGazeResult resisted =
        tryBasiliskGaze(*basilisk, target, 20);
    check(resisted.attempted && resisted.resisted &&
        !hasCondition(target.character,
            CONDITION_PARTIAL_PETRIFICATION) &&
        getLastAbilityVisualEvent().animation == ANIM_PETRIFYING_GAZE,
        "successful save prevents petrification but still shows the beam");
    addCondition(target.character, CONDITION_FULL_PETRIFICATION, 0, 2);
    target.character.abilities.constitution = 50;
    const ConditionTurnResult earlyRecovery =
        processConditionsAtTurnStart(target.character);
    check(!earlyRecovery.actionPrevented &&
        earlyRecovery.petrificationRecovered &&
        hasCondition(target.character, CONDITION_PETRIFICATION_IMMUNE),
        "successful start-of-turn save restores actions and grants immunity");
    PersistentEntity packed{}; Entity restored{};
    check(packPersistentEntity(*basilisk, packed) &&
        inflatePersistentEntity(packed, restored) &&
        hasCondition(restored.character,
            CONDITION_BASILISK_GAZE_COOLDOWN),
        "Basilisk cooldown survives room persistence");
}

void multiplayerTurnRule() {
    Character player{};
    player.state = STATE_ALIVE;
    player.characterClass = CLASS_ROGUE;
    player.level = 1;
    player.abilities = {10, 10, 1, 10, 10, 10};
    addCondition(player, CONDITION_FULL_PETRIFICATION, 0, 2);
    check(advanceSupernaturalConditionsAtTurnStart(player) &&
        advanceSupernaturalConditionsAtTurnStart(player) &&
        !hasCondition(player, CONDITION_FULL_PETRIFICATION) &&
        hasCondition(player, CONDITION_PETRIFICATION_IMMUNE) &&
        !advanceSupernaturalConditionsAtTurnStart(player),
        "server-authoritative multiplayer turns recover and resume");
    NetworkCharacterState sent{};
    sent.playerID = 1;
    sent.characterClass = CLASS_ROGUE;
    sent.level = 7;
    sent.maxHP = 35;
    sent.currentHP = 35;
    sent.conditionCount = 2;
    sent.conditions[0].type = CONDITION_FULL_PETRIFICATION;
    sent.conditions[0].roundsRemaining = 2;
    sent.conditions[1].type = CONDITION_PETRIFICATION_IMMUNE;
    sent.conditions[1].roundsRemaining = 3;
    uint8_t wire[NETWORK_MAX_PAYLOAD_SIZE] = {};
    size_t size = 0;
    NetworkCharacterState received{};
    check(encodeNetworkCharacterState(sent, wire, sizeof(wire), size) &&
        decodeNetworkCharacterState(wire, size, received) &&
        received.conditionCount == 2 &&
        received.conditions[0].type == CONDITION_FULL_PETRIFICATION &&
        received.conditions[0].roundsRemaining == 2 &&
        received.conditions[1].type == CONDITION_PETRIFICATION_IMMUNE &&
        received.conditions[1].roundsRemaining == 3,
        "snapshot wire retains petrification and immunity timers");
    Character reconstructed{};
    addCondition(reconstructed, CONDITION_PARTIAL_PETRIFICATION, 0, 3);
    check(getConditionAttackModifier(reconstructed) == -2,
        "snapshot reconstruction restores partial attack penalty");
}
}

int main() {
    try {
        randomSeed(57);
        definitionAndPools();
        gazeAndRecovery();
        multiplayerTurnRule();
        std::cout << "Basilisk definition, gaze, recovery, and persistence passed.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAILED: " << e.what() << '\n';
        return 1;
    }
}
