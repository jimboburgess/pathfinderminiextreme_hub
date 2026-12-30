#include "characters/conditions.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "dungeon/combat.h"
#include "dungeon/aberrationabilities.h"
#include "dungeon/brazierpuzzle.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/entitypersistence.h"
#include "dungeon/furniture.h"
#include "dungeon/loot.h"
#include "dungeon/mimic.h"
#include "dungeon/monsters.h"
#include "graphics/actionpose.h"
#include "graphics/monstersprites.h"
#include "graphics/tiles.h"
#include "graphics/display.h"
#include "map/playermovement.h"

#include <Arduino.h>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool good, const char* text) {
    if (!good) throw std::runtime_error(text);
}

void resetRoom(RoomType type = ROOM_EMPTY) {
    gameState = GAME_DUNGEON;
    combat = Combat{};
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.entityCount = 0;
    dungeon.roomCount = 2;
    dungeon.currentRoom = 1;
    dungeon.loadedRoom = 1;
    dungeon.runActive = true;
    dungeon.mimicGenerated = false;
    dungeon.finalTreasureLooted = false;
    dungeon.finalEncounterCleared = false;
    dungeon.encounterTheme = ENCOUNTER_SPIDER;
    dungeon.encounterLevel = 6;
    dungeon.treasureRoom = type == ROOM_TREASURE ? 1 : NO_ROOM;
    const DungeonRoom emptyRoom{};
    dungeon.rooms[0] = emptyRoom;
    dungeon.rooms[0].type = ROOM_ENTRANCE;
    dungeon.rooms[1] = emptyRoom;
    dungeon.roomRuntime[1].initialized = true;
    dungeon.roomRuntime[1].persistenceReady = false;
    dungeon.rooms[1].type = type;
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            dungeon.rooms[1].map.tiles[y][x] = TILE_FLOOR;
    for (Entity& entity : dungeon.activeDungeonEntities)
        entity = Entity{};
}

Entity& playerAt(int x, int y) {
    Entity* actor = spawnEntity(dungeon.entities, dungeon.entityCount,
        ENTITY_PLAYER, x, y);
    check(actor != nullptr, "player fixture");
    actor->character.state = STATE_ALIVE;
    actor->character.team = TEAM_PLAYER;
    actor->character.characterClass = CLASS_FIGHTER;
    actor->character.level = 6;
    actor->character.speed = 6;
    actor->character.abilities = {14, 12, 12, 10, 10, 10};
    actor->character.health.currentHP = 100;
    actor->character.health.maxHP = 100;
    return *actor;
}

void definitionAndSelection() {
    const Monster* mimic = getMonster(MONSTER_MIMIC);
    check(MONSTER_MIMIC == 56 && mimic &&
        std::strcmp(mimic->name, "Mimic") == 0 &&
        mimic->challengeRating == CR_FOUR && mimic->hitDice == 7 &&
        mimic->baseAttack == 5 && mimic->armorClass == 15 &&
        mimic->fortitude == 5 && mimic->reflex == 5 &&
        mimic->will == 6 && mimic->speed == 3 &&
        mimic->weapon == ITEM_SLAM &&
        mimic->primaryNaturalDamageSides == 8 &&
        mimic->abilities.strength == 19 &&
        mimic->abilities.dexterity == 12 &&
        mimic->abilities.constitution == 17 &&
        mimic->abilities.intelligence == 10 &&
        mimic->abilities.wisdom == 13 &&
        mimic->abilities.charisma == 10 &&
        mimic->sprite == mimic16x16 && mimic->walkSprite &&
        mimic->actionSprite && mimic->hitSprite,
        "Mimic definition, art, and stable ID");
    check(dungeonThemeContainsMonster(ENCOUNTER_SPIDER, MONSTER_MIMIC),
        "Mimic belongs only to the caverns theme");
    for (uint8_t level = 1; level <= 12; ++level)
        for (uint32_t roll = 0; roll < 50; ++roll)
            check(getThemedMonster(ENCOUNTER_SPIDER, 0, level,
                DUNGEON_ENCOUNTER_NORMAL, roll) != MONSTER_MIMIC,
                "Mimic does not enter visible encounter pools");

    resetRoom(ROOM_TREASURE);
    dungeon.rooms[1].map.tiles[5][6] = TILE_CHEST_SPAWN;
    check(!selectDungeonMimicDisguise(dungeon, 0) &&
        dungeon.rooms[1].map.tiles[5][6] == TILE_CHEST_SPAWN,
        "zero percent leaves chest alone");
    dungeon.encounterLevel = 5;
    check(!selectDungeonMimicDisguise(dungeon, 100),
        "Mimic is ineligible below level six");
    dungeon.encounterLevel = 6;
    dungeon.encounterTheme = ENCOUNTER_UNDEAD;
    check(!selectDungeonMimicDisguise(dungeon, 100),
        "Mimic is ineligible outside caverns");
    dungeon.encounterTheme = ENCOUNTER_SPIDER;
    check(selectDungeonMimicDisguise(dungeon, 100) &&
        dungeon.rooms[1].map.tiles[5][6] == TILE_MIMIC_CHEST_SPAWN,
        "eligible chest becomes one Mimic marker");
    check(!selectDungeonMimicDisguise(dungeon, 100),
        "one selected chest cannot be selected twice");
}

void furnitureAndPersistence() {
    resetRoom();
    check(addDungeonFurniture(dungeon.rooms[1],
        FURNITURE_WOODEN_CHAIR, 7, 5) &&
        addDungeonFurniture(dungeon.rooms[1],
        FURNITURE_WOODEN_DRAWERS, 8, 5),
        "new furniture uses ordinary placement");
    check(dungeon.rooms[1].map.tiles[5][7] == TILE_WOODEN_CHAIR &&
        dungeon.rooms[1].map.tiles[5][8] == TILE_WOODEN_DRAWERS &&
        getDungeonFurnitureDefinition(FURNITURE_WOODEN_CHAIR)->tile ==
            TILE_WOODEN_CHAIR,
        "new furniture tiles and definitions");
    check(selectDungeonMimicDisguise(dungeon, 100),
        "one eligible furnishing selected");
    unsigned marked = 0;
    for (const DungeonFurnitureInstance& item : dungeon.rooms[1].furniture)
        marked += item.mimicDisguised ? 1 : 0;
    check(marked == 1 && dungeon.rooms[1].map.tiles[5][7] ==
        TILE_WOODEN_CHAIR,
        "disguise keeps exact ordinary furniture tile and one-Mimic cap");
    check(!selectDungeonMimicDisguise(dungeon, 100),
        "a second selection cannot mark more furniture");

    Entity& chest = *spawnEntity(dungeon.entities, dungeon.entityCount,
        ENTITY_CHEST, 5, 5);
    chest.mimicDisguised = true;
    chest.sprite = chestclosed;
    PersistentEntity packed{}; Entity restored{};
    check(packPersistentEntity(chest, packed) &&
        inflatePersistentEntity(packed, restored) &&
        restored.mimicDisguised && restored.sprite == chestclosed,
        "unrevealed chest survives room persistence");
    chest.active = false;
    chest.mimicDisguised = false;
    chest.mimicGuarded = true;
    check(packPersistentEntity(chest, packed) &&
        inflatePersistentEntity(packed, restored) &&
        restored.mimicGuarded && !restored.active &&
        findFreeEntity(dungeon.entities, dungeon.entityCount) == nullptr,
        "guarded reward chest persists and cannot be reused");
}

void surpriseAndReward() {
    resetRoom(ROOM_TREASURE);
    Entity& player = playerAt(5, 5);
    Entity* chest = spawnEntity(dungeon.entities, dungeon.entityCount,
        ENTITY_CHEST, 6, 5);
    check(chest != nullptr, "chest fixture");
    chest->mimicDisguised = true;
    chest->locked = true;
    chest->sprite = chestclosed;
    check(revealDungeonMimicAt(dungeon, player, 6, 5),
        "adjacent chest reveals");
    Entity* mimic = nullptr;
    for (uint8_t i = 0; i < dungeon.entityCount; ++i)
        if (dungeon.entities[i].monsterID == MONSTER_MIMIC)
            mimic = &dungeon.entities[i];
    check(mimic && !chest->active && chest->mimicGuarded &&
        !chest->mimicDisguised && combat.active &&
        isCombatParticipant(*mimic),
        "reveal transforms object, protects reward, and rolls initiative");
    const AbilityVisualEvent reveal = getLastAbilityVisualEvent();
    check(reveal.animation == ANIM_MIMIC_REVEAL &&
        reveal.sourceX == 6 && reveal.sourceY == 5 &&
        reveal.targetX == 6 && reveal.targetY == 5,
        "reveal queues a synchronized three-frame transformation");
    check(!revealDungeonMimicAt(dungeon, player, 6, 5),
        "repeated interaction cannot repeat the surprise");
    removeCondition(player.character, CONDITION_ABERRATION_GRABBED);
    mimic->character.health.currentHP = 50;
    const MimicSurpriseResult hit = resolveMimicSurprise(*mimic,
        player, 20, 8, 20);
    check(hit.attempted && hit.hit && hit.damage > 0 &&
        hit.grabbed && canEscapeAberrationGrab(player),
        "surprise uses flat-footed hit, physical damage, and shared Grab");
    removeCondition(player.character, CONDITION_ABERRATION_GRABBED);
    const int hp = player.character.health.currentHP;
    check(!resolveMimicSurprise(*mimic, player, 1, 8, 20).hit &&
        player.character.health.currentHP == hp,
        "miss does not deal surprise damage");
    applyCombatDamage(*mimic, 999, DAMAGE_BLUDGEONING);
    check(mimic->character.state == STATE_DEAD && !mimic->active &&
        chest->active && chest->opened && chest->loot.generated &&
        (chest->loot.itemCount > 0 || chest->loot.gold > 0) &&
        player.character.xp > 0,
        "defeat releases original final treasure and Mimic reward once");
    updateCurrentDungeonRoomCompletion(dungeon);
    check(dungeon.rooms[1].completed && !dungeon.finalTreasureLooted,
        "final treasure is not complete while reward remains");
    PersistentEntity packed{}; Entity restored{};
    check(packPersistentEntity(*chest, packed) &&
        inflatePersistentEntity(packed, restored) && restored.active &&
        restored.loot.generated && restored.loot.itemCount ==
            chest->loot.itemCount,
        "revealed reward persists without recreating Mimic");
    const uint8_t count = chest->loot.itemCount;
    const uint16_t gold = chest->loot.gold;
    applyCombatDamage(*mimic, 999, DAMAGE_BLUDGEONING);
    check(chest->loot.itemCount == count && chest->loot.gold == gold,
        "duplicate damage cannot duplicate treasure");
    const uint32_t goldBefore = player.character.inventory.gold;
    check(collectMimicRewardChest(*chest, player) &&
        player.character.inventory.gold >= goldBefore &&
        !chest->mimicGuarded,
        "guarded reward transfers once to the player");
    check(!collectMimicRewardChest(*chest, player),
        "collected reward cannot be transferred again");
    updateCurrentDungeonRoomCompletion(dungeon);
    check(dungeon.finalTreasureLooted,
        "looting the guarded final chest restores dungeon completion");
}

void puzzleRewardGate() {
    resetRoom(ROOM_PUZZLE);
    DungeonRoom& room = dungeon.rooms[1];
    room.puzzleType = PUZZLE_BRAZIERS;
    room.brazierPuzzle.progress = BRAZIER_PUZZLE_UNSOLVED;
    room.brazierPuzzle.rewardX = 6;
    room.brazierPuzzle.rewardY = 5;
    Entity& player = playerAt(5, 5);
    Entity* chest = spawnEntity(dungeon.entities, dungeon.entityCount,
        ENTITY_CHEST, 6, 5);
    check(chest != nullptr, "puzzle chest fixture");
    chest->mimicDisguised = true;
    check(!revealDungeonMimicAt(dungeon, player, 6, 5) &&
        chest->active && chest->mimicDisguised && !combat.active,
        "sealed puzzle reward cannot reveal early");
    room.brazierPuzzle.progress = BRAZIER_PUZZLE_COMPLETE;
    check(revealDungeonMimicAt(dungeon, player, 6, 5) &&
        !chest->active && chest->mimicGuarded && combat.active,
        "solved puzzle reward reveals exactly once");
}

void adjacentMovementReveal() {
    resetRoom();
    Entity& player = playerAt(4, 5);
    check(addDungeonFurniture(dungeon.rooms[1],
        FURNITURE_WOODEN_DRAWERS, 6, 5),
        "drawers approach fixture");
    getDungeonFurnitureAt(dungeon.rooms[1], 6, 5)->mimicDisguised = true;
    bool roomChanged = false;
    check(tryMovePlayerAuthoritative(dungeon, SINGLE_PLAYER_ID,
            DIR_EAST, true, roomChanged) &&
        player.x == 5 && !roomChanged && combat.active &&
        getDungeonFurnitureAt(dungeon.rooms[1], 6, 5) == nullptr,
        "entering an adjacent tile reveals disguised furniture");
}

void existingCombat() {
    resetRoom();
    Entity& player = playerAt(5, 5);
    check(addDungeonFurniture(dungeon.rooms[1], FURNITURE_CRATE, 6, 5),
        "crate fixture");
    DungeonFurnitureInstance* crate = getDungeonFurnitureAt(
        dungeon.rooms[1], 6, 5);
    crate->mimicDisguised = true;
    combat.active = true;
    combat.combatRound = 1;
    combat.combatantCount = 1;
    combat.initiativeOrder[0] = &player;
    const int hp = player.character.health.currentHP;
    check(revealDungeonMimicAt(dungeon, player, 6, 5) &&
        combat.active && combat.combatantCount == 2 &&
        dungeon.rooms[1].map.tiles[5][6] == TILE_FLOOR &&
        player.character.health.currentHP == hp,
        "combat reveal joins initiative without free surprise attack");
    Entity* mimic = nullptr;
    for (uint8_t index = 0; index < dungeon.entityCount; ++index)
        if (dungeon.entities[index].monsterID == MONSTER_MIMIC)
            mimic = &dungeon.entities[index];
    check(mimic != nullptr &&
        resolveAberrationContact(*mimic, player, 3, false, 0, 20) ==
            ABERRATION_APPLIED &&
        applyAberrationConstriction(*mimic) > 0 &&
        canEscapeAberrationGrab(player) &&
        attemptEscapeAberrationGrab(player, 100) &&
        !canEscapeAberrationGrab(player),
        "shared Grab, Constriction, and Escape Grab work for Mimic");
}
}

int main() {
    try {
        randomSeed(56);
        definitionAndSelection();
        furnitureAndPersistence();
        surpriseAndReward();
        puzzleRewardGate();
        adjacentMovementReveal();
        existingCombat();
        std::cout << "Mimic definition, disguise, reward, persistence, and combat passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
