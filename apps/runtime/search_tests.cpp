#include "characters/charactercreation.h"
#include "data/game.h"
#include "data/dice.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/entitypersistence.h"
#include "dungeon/furniture.h"
#include "dungeon/loot.h"
#include "dungeon/mimic.h"
#include "dungeon/roomdraw.h"
#include "dungeon/traps.h"
#include "forest/forest.h"
#include "graphics/tiles.h"
#include "graphics/dungeonstone.h"
#include "map/search.h"
#include "map/dungeontools.h"
#include "multiplayer/network_protocol.h"
#include "town/merchant_demand.h"

#include <Arduino.h>
#include <iostream>
#include <stdexcept>
#include <cstring>

namespace {
void check(bool value, const char* reason) {
    if (!value) throw std::runtime_error(reason);
}

void prepareRoom() {
    gameState = GAME_DUNGEON;
    combat = Combat{};
    dungeon.roomCount = 1;
    dungeon.currentRoom = 0;
    dungeon.loadedRoom = 0;
    dungeon.encounterTheme = ENCOUNTER_GOBLIN;
    DungeonRoom& room = dungeon.rooms[0];
    const DungeonRoom emptyRoom{};
    room = emptyRoom;
    room.type = ROOM_EMPTY;
    room.shape = SHAPE_SQUARE;
    room.dungeonX = 0;
    room.dungeonY = 0;
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            room.map.tiles[y][x] = TILE_FLOOR;
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.entityCount = 1;
    dungeon.entities[0] = Entity{};
    Entity& actor = dungeon.entities[0];
    actor.active = true;
    actor.type = ENTITY_PLAYER;
    actor.x = 4;
    actor.y = 4;
    createCharacter(actor.character, CLASS_FIGHTER);
    clearInventory(actor.character.inventory);
}

bool findFilledCrate(int& x, int& y) {
    DungeonRoom& room = dungeon.rooms[0];
    for (int row = 2; row < ROOM_HEIGHT - 2; ++row)
        for (int column = 2; column < ROOM_WIDTH - 2; ++column) {
            check(addDungeonFurniture(room, FURNITURE_CRATE, column, row),
                  "crate placement");
            const auto* furniture = getDungeonFurnitureAt(room, column, row);
            if (hiddenSearchItem(room, column, row, furniture) != ITEM_NONE) {
                x = column; y = row; return true;
            }
            room.map.tiles[row][column] = TILE_FLOOR;
            *getDungeonFurnitureAt(room, column, row) =
                DungeonFurnitureInstance{};
        }
    return false;
}

void targetingAndPerception() {
    prepareRoom();
    Entity& actor = dungeon.entities[0];
    check(beginSearchTargeting() && isSearchTargeting(),
          "search targeting begins");
    for (int direction = 0; direction < 8; ++direction) {
        moveDirection = static_cast<Direction>(direction);
        const int x = actor.x + directionOffsets[direction].dx;
        const int y = actor.y + directionOffsets[direction].dy;
        check(x >= 0 && y >= 0 && x < ROOM_WIDTH && y < ROOM_HEIGHT,
              "all eight adjacent directions are selectable");
    }
    cancelSearchTargeting();
    check(!isSearchTargeting() && !actor.turn.standardActionUsed,
          "cancel does not consume an action");
    check(searchPerceptionSucceeds(2) && !searchPerceptionSucceeds(1),
          "DC 2 boundary");
    int x = 0, y = 0;
    check(findFilledCrate(x, y), "at least one deterministic crate has loot");
    actor.x = x - 1; actor.y = y;
    const ItemID item = hiddenSearchItem(
        dungeon.rooms[0], x, y, getDungeonFurnitureAt(dungeon.rooms[0], x, y));
    check(tryPushDungeonFurniture(dungeon, actor, x, y, 0, 1, 100) ==
          FURNITURE_PUSH_SUCCEEDED, "crate can be pushed");
    ++y;
    check(hiddenSearchItem(dungeon.rooms[0], x, y,
          getDungeonFurnitureAt(dungeon.rooms[0], x, y)) == item,
          "pushing furniture preserves its hidden contents");
    DungeonFurnitureInstance* furniture =
        getDungeonFurnitureAt(dungeon.rooms[0], x, y);
    furniture->mimicDisguised = true;
    check(resolveSearchTile(actor, x, y, SearchRolls{100, 1, 1}).result ==
          SearchResult::EMPTY &&
          furniture->mimicDisguised && !furniture->searchEmptied,
          "failed Mimic detection does not expose a disguised object");
    check(resolveSearchTile(actor, x, y, SearchRolls{100, 1, 100}).mimicDetected &&
          furniture->mimicDetected && !furniture->searchEmptied,
          "successful Mimic detection reveals without container loot");
    furniture->mimicDisguised = false;
    const SearchOutcome missed = resolveSearchTile(actor, x, y, -100);
    check(missed.result == SearchResult::MISSED &&
          hiddenSearchItem(dungeon.rooms[0], x, y,
              getDungeonFurnitureAt(dungeon.rooms[0], x, y)) == item,
          "failed check preserves hidden contents");
    for (uint8_t slot = 0; slot < MAX_INVENTORY; ++slot) {
        actor.character.inventory.slots[slot].item = makeItemInstance(ITEM_DAGGER);
        actor.character.inventory.slots[slot].quantity = 1;
    }
    actor.character.inventory.itemCount = MAX_INVENTORY;
    check(resolveSearchTile(actor, x, y, 100).result ==
              SearchResult::INVENTORY_FULL &&
          !getDungeonFurnitureAt(dungeon.rooms[0], x, y)->searchEmptied,
          "full inventory leaves loot in place");
    clearInventory(actor.character.inventory);
    const SearchOutcome found = resolveSearchTile(actor, x, y, 100);
    check(found.result == SearchResult::FOUND && found.item == item &&
          hasItem(actor.character, item), "successful search collects one item");
    const SearchOutcome repeat = resolveSearchTile(actor, x, y, 100);
    check(repeat.result == SearchResult::ALREADY_EMPTIED,
          "repeat search cannot duplicate item");
    const DungeonRoom saved = dungeon.rooms[0];
    dungeon.rooms[0] = saved;
    check(resolveSearchTile(actor, x, y, 100).result ==
          SearchResult::ALREADY_EMPTIED,
          "collected state survives room restoration");
    dungeon.entities[1] = Entity{};
    dungeon.entities[1].active = true;
    dungeon.entities[1].type = ENTITY_PLAYER;
    dungeon.entities[1].x = x - 1;
    dungeon.entities[1].y = y;
    createCharacter(dungeon.entities[1].character, CLASS_ROGUE);
    dungeon.entityCount = 2;
    actor.active = false;
    check(resolveSearchTile(dungeon.entities[1], x, y, 100).result ==
          SearchResult::ALREADY_EMPTIED,
          "a second player sees shared emptied state");
    actor.active = true;
    dungeon.entities[1].active = false;
    const uint8_t count = dungeon.entityCount;
    const auto destroyed = damageDungeonFurniture(
        dungeon.rooms[0], x, y, 100, DAMAGE_PHYSICAL);
    check(destroyed.destroyed && dungeon.entityCount == count,
          "destroying an emptied crate creates no second drop");
    check(resolveSearchTile(actor, x + 2, y, 100).result ==
          SearchResult::INVALID, "nonadjacent requests do not mutate state");
}

void destructionAndAction() {
    prepareRoom();
    int x = 0, y = 0;
    check(findFilledCrate(x, y), "crate contains deterministic item");
    Entity& actor = dungeon.entities[0];
    actor.x = x - 1; actor.y = y;
    const ItemID item = hiddenSearchItem(
        dungeon.rooms[0], x, y, getDungeonFurnitureAt(dungeon.rooms[0], x, y));
    const auto destroyed = damageDungeonFurniture(
        dungeon.rooms[0], x, y, 100, DAMAGE_PHYSICAL);
    check(destroyed.destroyed && dungeon.entityCount == 2 &&
          dungeon.entities[1].loot.slots[0].item.itemID == item,
          "destruction releases exactly one ordinary world drop");

    prepareRoom();
    check(findFilledCrate(x, y), "another crate contains hidden supplies");
    const int originalHP = getDungeonFurnitureAt(dungeon.rooms[0], x, y)->hp;
    for (uint8_t i = 1; i < MAX_ENTITIES; ++i) {
        dungeon.entities[i] = Entity{};
        dungeon.entities[i].active = true;
        dungeon.entities[i].type = ENTITY_MONSTER;
    }
    dungeon.entityCount = MAX_ENTITIES;
    check(!damageDungeonFurniture(dungeon.rooms[0], x, y, 100,
                                 DAMAGE_PHYSICAL).destroyed &&
          getDungeonFurnitureAt(dungeon.rooms[0], x, y)->hp == originalHP,
          "full entity capacity cannot discard hidden crate loot");

    prepareRoom();
    Entity& combatActor = dungeon.entities[0];
    combat.active = true;
    combat.waitingForPlayer = true;
    combat.combatantCount = 1;
    combat.currentTurnIndex = 0;
    combat.initiativeOrder[0] = &combatActor;
    combatActor.turn.standardActionUsed = false;
    const auto result = resolveSearchTile(combatActor, 5, 4, 20);
    check(result.result != SearchResult::INVALID &&
          combatActor.turn.standardActionUsed,
          "combat search consumes one standard action");
    check(resolveSearchTile(combatActor, 5, 4, 20).result ==
          SearchResult::INVALID, "second combat search is rejected");
    combat = Combat{};
    dungeon.rooms[0].searchedLoot[0] = 0xff;
    resetDungeonRun(dungeon);
    check(dungeon.rooms[0].searchedLoot[0] == 0,
          "a new expedition clears old search state");
}

void rubbleAndForest() {
    prepareRoom();
    DungeonRoom& room = dungeon.rooms[0];
    Entity& actor = dungeon.entities[0];
    bool found = false;
    for (int y = 2; y < ROOM_HEIGHT - 2 && !found; ++y)
        for (int x = 2; x < ROOM_WIDTH - 2 && !found; ++x) {
            room.map.tiles[y][x] = TILE_RUBBLE;
            const ItemID item = hiddenSearchItem(room, x, y);
            if (item == ITEM_NONE) continue;
            actor.x = x - 1; actor.y = y;
            check(resolveSearchTile(actor, x, y, 100).item == item &&
                  resolveSearchTile(actor, x, y, 100).result ==
                      SearchResult::ALREADY_EMPTIED,
                  "rubble item is collected only once");
            found = true;
        }
    check(found, "rubble pool yields an ordinary item");

    forestEntities[0] = actor;
    forestEntityCount = 1;
    forestEntities[0].x = 5;
    forestEntities[0].y = 5;
    gameState = GAME_FOREST;
    check(beginSearchTargeting(), "forest offers the Search action");
    check(resolveSearchTile(forestEntities[0], 6, 5, 100).result ==
          SearchResult::EMPTY, "forest search has a neutral result");
    cancelSearchTargeting();
    gameState = GAME_DUNGEON;
}

void remainsUseExistingLoot() {
    prepareRoom();
    Entity& actor = dungeon.entities[0];
    actor.x = 4; actor.y = 4;
    dungeon.entities[1] = Entity{};
    Entity& remains = dungeon.entities[1];
    remains.active = true;
    remains.type = ENTITY_MONSTER;
    remains.x = 5; remains.y = 4;
    remains.character.state = STATE_DEAD;
    remains.loot.generated = true;
    remains.loot.itemCount = 1;
    remains.loot.slots[0].item = makeItemInstance(ITEM_ROPE);
    remains.loot.slots[0].quantity = 1;
    dungeon.entityCount = 2;
    check(resolveSearchTile(actor, 5, 4, 100).item == ITEM_ROPE &&
          hasItem(actor.character, ITEM_ROPE) && !remains.active,
          "Search transfers existing corpse loot once");
}

void trapDiscoveryAndDisarming() {
    prepareRoom();
    dungeon.runActive = true;
    Entity& actor = dungeon.entities[0];
    actor.character.abilities.intelligence = 20;
    DungeonRoom& room = dungeon.rooms[0];
    check(addTrap(room, TRAP_SPIKE_PLATE, 5, 4, 1),
          "concealed trap fixture");
    TrapInstance* trap = getTrapAt(room, 5, 4);
    check(trap && getTrapPerceptionDC(*trap) == 20 &&
          getTrapDisableDC(*trap) == 20 &&
          getTrapVisualState(*trap) == TRAP_VISUAL_HIDDEN &&
          !isTrapVisibleToParty(*trap),
          "introductory mechanical trap DCs and hidden visual state");
    const SearchOutcome miss = resolveAuthoritativeSearchTile(
        actor, 5, 4, SearchRolls{-100, -100, -100});
    check(miss.result == SearchResult::MISSED && !trap->discovered &&
          isTrapActive(*trap),
          "failed search gives no clue and does not activate trap");
    const SearchOutcome found = resolveAuthoritativeSearchTile(
        actor, 5, 4, SearchRolls{-100, 100, -100});
    check(found.result == SearchResult::DISCOVERY &&
          found.discoveredTrap == TRAP_SPIKE_PLATE &&
          found.item == ITEM_NONE && trap->discovered &&
          !trap->triggered && getTrapVisualState(*trap) == TRAP_VISUAL_ARMED &&
          isTrapVisibleToParty(*trap),
          "retry reveals trap independently of ordinary loot");
    const DungeonRoom saved = room;
    room = saved;
    trap = getTrapAt(room, 5, 4);
    check(trap && trap->discovered,
          "trap discovery persists with the dungeon room");

    const int modifier = getSkillBonus(actor.character,
        SKILL_DISABLE_DEVICE) +
        getDisableDeviceToolModifier(actor.character);
    const int nearMiss = int(getTrapDisableDC(*trap)) - modifier - 4;
    const int badMiss = int(getTrapDisableDC(*trap)) - modifier - 5;
    check(nearMiss >= 1 && nearMiss <= 20 &&
          badMiss >= 1 && badMiss <= 20,
          "disarm fixture can express both failure margins");
    check(resolveAuthoritativeDisableDeviceTile(actor, 5, 4, nearMiss) ==
          DisableResult::FAILED && isTrapActive(*trap),
          "failure by four leaves trap active for retry");
    check(resolveAuthoritativeDisableDeviceTile(actor, 5, 4, badMiss) ==
          DisableResult::TRIGGERED && trap->triggered,
          "failure by five activates the existing trap runtime");

    prepareRoom();
    dungeon.runActive = true;
    Entity& secondActor = dungeon.entities[0];
    secondActor.character.abilities.intelligence = 20;
    TrapInstance& secondTrap = dungeon.rooms[0].traps[0];
    check(addTrap(dungeon.rooms[0], TRAP_SPIKE_PLATE, 5, 4, 1),
          "second disarm fixture");
    secondTrap.discovered = true;
    const int successModifier = getSkillBonus(secondActor.character,
        SKILL_DISABLE_DEVICE) +
        getDisableDeviceToolModifier(secondActor.character);
    const int successRoll = int(getTrapDisableDC(secondTrap)) -
        successModifier;
    check(successRoll >= 1 && successRoll <= 20 &&
          resolveAuthoritativeDisableDeviceTile(secondActor, 5, 4,
              successRoll) == DisableResult::SUCCESS &&
          secondTrap.disabled && !isTrapActive(secondTrap) &&
          getTrapVisualState(secondTrap) == TRAP_VISUAL_DISABLED &&
          isTrapVisibleToParty(secondTrap),
          "successful separate disarm permanently deactivates trap");
}

void independentLootAndMagicRestrictions() {
    prepareRoom();
    int x = 0, y = 0;
    check(findFilledCrate(x, y), "filled crate for independent checks");
    Entity& actor = dungeon.entities[0];
    actor.x = x - 1; actor.y = y;
    check(addTrap(dungeon.rooms[0], TRAP_SPIKE_PLATE, x, y, 1),
          "crate tile can also be trapped");
    TrapInstance* trap = getTrapAt(dungeon.rooms[0], x, y);
    const SearchOutcome item = resolveAuthoritativeSearchTile(
        actor, x, y, SearchRolls{100, -100, -100});
    check(item.result == SearchResult::FOUND && item.item != ITEM_NONE &&
          !trap->discovered,
          "ordinary loot and trap discovery use independent checks");
    const SearchOutcome discovery = resolveAuthoritativeSearchTile(
        actor, x, y, SearchRolls{-100, 100, -100});
    check(discovery.discoveredTrap == TRAP_SPIKE_PLATE &&
          discovery.item == ITEM_NONE,
          "later trap discovery cannot duplicate collected loot");

    prepareRoom();
    Entity& magicActor = dungeon.entities[0];
    check(addTrap(dungeon.rooms[0], TRAP_GREASE, 5, 4, 1),
          "magical trap fixture");
    TrapInstance* magic = getTrapAt(dungeon.rooms[0], 5, 4);
    magic->discovered = true;
    check(isMagicalTrap(*magic) && getTrapPerceptionDC(*magic) >= 26 &&
          getTrapDisableDC(*magic) >= 26 &&
          resolveAuthoritativeDisableDeviceTile(magicActor, 5, 4, 20) ==
              DisableResult::RESTRICTED && isTrapActive(*magic),
          "magic trap uses spell-level DC and requires Rogue trapfinding");
    createCharacter(magicActor.character, CLASS_ROGUE);
    magicActor.character.abilities.intelligence = 30;
    check(resolveAuthoritativeDisableDeviceTile(magicActor, 5, 4, 20) ==
          DisableResult::SUCCESS && magic->disabled,
          "Rogue can disable a discovered magical trap");
}

void mimicChestDetectionAndPersistence() {
    prepareRoom();
    dungeon.encounterTheme = ENCOUNTER_SPIDER;
    dungeon.encounterLevel = 6;
    dungeon.runActive = true;
    Entity& actor = dungeon.entities[0];
    Entity& chest = dungeon.entities[1];
    chest = Entity{};
    chest.active = true;
    chest.type = ENTITY_CHEST;
    chest.x = 5;
    chest.y = 4;
    chest.mimicDisguised = true;
    dungeon.entityCount = 2;
    check(resolveAuthoritativeSearchTile(actor, 5, 4,
        SearchRolls{100, 1, 1}).result == SearchResult::EMPTY &&
        !chest.mimicDetected,
        "failed Mimic check neither reveals nor creates ordinary loot");
    const SearchOutcome found = resolveAuthoritativeSearchTile(
        actor, 5, 4, SearchRolls{100, 1, 100});
    check(found.mimicDetected && chest.mimicDetected &&
          !chest.revealedToPlayer &&
          found.item == ITEM_NONE && chest.mimicDisguised,
          "Mimic discovery is shared state, separate from observer visibility");
    check(!resolveAuthoritativeSearchTile(actor, 5, 4,
        SearchRolls{100, 1, 100}).mimicDetected,
        "repeated search cannot rediscover the same Mimic");
    PersistentEntity packed{};
    Entity restored{};
    check(packPersistentEntity(chest, packed) &&
          inflatePersistentEntity(packed, restored) &&
          restored.mimicDetected && restored.mimicDisguised,
          "chest detection survives existing entity persistence");
    const int hp = actor.character.health.currentHP;
    check(revealDungeonMimicAt(dungeon, actor, 5, 4) &&
          actor.character.health.currentHP == hp,
          "detected Mimic starts combat without a free surprise attack");
}

void separateCombatActions() {
    prepareRoom();
    dungeon.runActive = true;
    Entity& actor = dungeon.entities[0];
    actor.character.abilities.intelligence = 20;
    check(addTrap(dungeon.rooms[0], TRAP_SPIKE_PLATE, 5, 4, 1),
          "combat trap fixture");
    combat.active = true;
    combat.waitingForPlayer = true;
    combat.combatantCount = 1;
    combat.currentTurnIndex = 0;
    combat.initiativeOrder[0] = &actor;
    check(beginDisableDeviceTargeting() && isTileActionTargeting(),
          "Disable Device targets an adjacent tile");
    cancelTileActionTargeting();
    check(!isTileActionTargeting() && !actor.turn.standardActionUsed,
          "cancelled disarm selection costs no action");
    const SearchOutcome found = resolveSearchTile(actor, 5, 4,
        SearchRolls{-100, 100, -100});
    check(found.discoveredTrap == TRAP_SPIKE_PLATE &&
          actor.turn.standardActionUsed && !actor.turn.moveActionUsed,
          "combat Search spends only the standard action");
    check(resolveDisableDeviceTile(actor, 5, 4, 20) ==
          DisableResult::INVALID &&
          isTrapActive(*getTrapAt(dungeon.rooms[0], 5, 4)),
          "same turn cannot immediately disarm the discovered trap");

    prepareRoom();
    Entity& disarmer = dungeon.entities[0];
    disarmer.character.abilities.intelligence = 20;
    check(addTrap(dungeon.rooms[0], TRAP_SPIKE_PLATE, 5, 4, 1),
          "separate combat disarm fixture");
    getTrapAt(dungeon.rooms[0], 5, 4)->discovered = true;
    combat.active = true;
    combat.waitingForPlayer = true;
    combat.combatantCount = 1;
    combat.currentTurnIndex = 0;
    combat.initiativeOrder[0] = &disarmer;
    check(resolveDisableDeviceTile(disarmer, 5, 4, 20) ==
          DisableResult::SUCCESS && disarmer.turn.standardActionUsed &&
          !disarmer.turn.moveActionUsed,
          "combat disarm spends a distinct standard action and preserves move");
    combat = Combat{};
}

void multiplayerSearchWire() {
    uint8_t bytes[NETWORK_MAX_PAYLOAD_SIZE] = {};
    size_t size = 0;
    MultiplayerCombatActionRequestPayload request{};
    request.activityID = 10;
    request.combatID = 2;
    request.actionSequence = 3;
    request.action = MultiplayerCombatActionType::SEARCH;
    request.actor.kind = MultiplayerCombatantKind::PLAYER;
    request.actor.playerID = 0;
    request.actor.roomID = 1;
    request.targetX = 7;
    request.targetY = 8;
    check(encodeMultiplayerCombatActionRequest(
              request, bytes, sizeof(bytes), size),
          "combat Search action encodes");
    MultiplayerCombatActionRequestPayload decoded{};
    check(decodeMultiplayerCombatActionRequest(bytes, size, decoded) &&
          decoded.action == MultiplayerCombatActionType::SEARCH &&
          decoded.targetX == 7 && decoded.targetY == 8,
          "combat Search action survives the reliable wire protocol");
    request.action = MultiplayerCombatActionType::DISABLE_DEVICE;
    check(encodeMultiplayerCombatActionRequest(
              request, bytes, sizeof(bytes), size) &&
          decodeMultiplayerCombatActionRequest(bytes, size, decoded) &&
          decoded.action == MultiplayerCombatActionType::DISABLE_DEVICE,
          "combat Disable Device action survives the reliable wire protocol");

    ExplorationAbilityCommandPayload exploration{};
    exploration.activityID = 10;
    exploration.actionSequence = 4;
    exploration.abilityID = 0xfffeu;
    exploration.targetX = 7;
    exploration.targetY = 8;
    exploration.damageType = 1; // Search reserves this byte for room identity.
    check(encodeExplorationAbilityCommand(
              exploration, bytes, sizeof(bytes), size),
          "exploration Search command encodes");
    ExplorationAbilityCommandPayload decodedExploration{};
    check(decodeExplorationAbilityCommand(
              bytes, size, decodedExploration) &&
          decodedExploration.abilityID == 0xfffeu &&
          decodedExploration.targetX == 7 && decodedExploration.targetY == 8 &&
          decodedExploration.damageType == 1,
          "exploration Search target survives the reliable wire protocol");
    exploration.abilityID = 0xfffdu;
    check(encodeExplorationAbilityCommand(
              exploration, bytes, sizeof(bytes), size) &&
          decodeExplorationAbilityCommand(bytes, size, decodedExploration) &&
          decodedExploration.abilityID == 0xfffdu,
          "exploration Disable Device target survives the reliable wire protocol");
    ExplorationAbilityResultPayload result{};
    result.activityID = 10;
    result.actionSequence = 4;
    result.result = 1;
    result.detail = 1;
    ExplorationAbilityResultPayload received{};
    check(encodeExplorationAbilityResult(result, bytes, sizeof(bytes), size) &&
          decodeExplorationAbilityResult(bytes, size, received) &&
          received.detail == 1,
          "trap-discovery offer is transmitted to the acting client");
    received.detail = 3;
    check(decodeExplorationAbilityResult(bytes, 7, received) &&
          received.detail == 0,
          "older seven-byte exploration results remain readable");
    result.detail = 3;
    check(encodeExplorationAbilityResult(result, bytes, sizeof(bytes), size) &&
          decodeExplorationAbilityResult(bytes, size, received) &&
          received.detail == 3 &&
          (MULTIPLAYER_COMBAT_ACTION_FLAGS_MASK &
              MULTIPLAYER_COMBAT_SEARCH_IMPORTANT) != 0,
          "combined trap and important discovery signals survive the wire");
}

void environmentalDescriptionsAndPriority() {
    prepareRoom();
    DungeonRoom& room = dungeon.rooms[0];
    room.type = ROOM_TREASURE; // No ordinary-room dressing over the stone.
    for (int theme = ENCOUNTER_GOBLIN; theme <= ENCOUNTER_SPIDER; ++theme) {
        dungeon.encounterTheme = static_cast<EncounterTheme>(theme);
        room.encounterTheme = dungeon.encounterTheme;
        for (int y = 1; y < ROOM_HEIGHT - 1; ++y)
            for (int x = 1; x < ROOM_WIDTH - 1; ++x) {
                room.map.tiles[y][x] = TILE_FLOOR;
                const SearchScene scene =
                    dungeonSearchSceneAt(dungeon, room, x, y);
                check(static_cast<unsigned>(scene) ==
                    dungeonFloorStoneVariant(dungeonStoneSeed(dungeon),
                        dungeonStoneRoomKey(room), uint8_t(x), uint8_t(y)),
                    "Search description follows actual floor variation");
                room.map.tiles[y][x] = TILE_WALL;
                const SearchScene wall =
                    dungeonSearchSceneAt(dungeon, room, x, y);
                check(isDungeonTorchTile(room, x, y)
                    ? wall == SearchScene::TORCH
                    : static_cast<unsigned>(wall) ==
                        static_cast<unsigned>(SearchScene::MASONRY) +
                        dungeonWallStoneVariant(dungeonStoneSeed(dungeon),
                            dungeonStoneRoomKey(room), uint8_t(x), uint8_t(y)),
                    "Search description follows actual wall or torch artwork");
            }
    }
    room.map.tiles[4][5] = TILE_RUBBLE;
    check(static_cast<unsigned>(dungeonSearchSceneAt(dungeon, room, 5, 4)) ==
        static_cast<unsigned>(SearchScene::RUBBLE) +
        dungeonFloorStoneVariant(dungeonStoneSeed(dungeon) ^ 0x53656172u,
            dungeonStoneRoomKey(room), 5, 4) % 3u,
        "rubble narration follows the rendered visual variation");
    room.map.tiles[4][5] = TILE_CRATE;
    check(dungeonSearchSceneAt(dungeon, room, 5, 4) ==
        SearchScene::CRATE, "crate artwork has a crate description");
    room.type = ROOM_ENTRANCE;
    room.map.tiles[3][5] = TILE_ENTRANCE_DECOR_WALL;
    room.map.tiles[4][5] = TILE_FLOOR;
    const SearchScene wallArtwork[] = {
        SearchScene::WEAPON_RACK, SearchScene::WEB,
        SearchScene::GROWTH, SearchScene::WEB
    };
    const SearchScene floorArtwork[] = {
        SearchScene::JUNK, SearchScene::SKULL,
        SearchScene::SLIME, SearchScene::CLAW_MARKS
    };
    for (int theme = ENCOUNTER_GOBLIN; theme <= ENCOUNTER_SPIDER; ++theme) {
        room.encounterTheme = static_cast<EncounterTheme>(theme);
        const int index = theme - ENCOUNTER_GOBLIN;
        check(dungeonSearchSceneAt(dungeon, room, 5, 3) ==
                  wallArtwork[index] &&
              dungeonSearchSceneAt(dungeon, room, 5, 4) ==
                  floorArtwork[index],
              "entrance narration follows the themed decoration sprite");
    }
    room.type = ROOM_TREASURE;
    room.map.tiles[4][5] = TILE_FLOOR;
    check(addTrap(room, TRAP_SPIKE_PLATE, 5, 4, 1),
          "hidden visual state fixture");
    TrapInstance* knownTrap = getTrapAt(room, 5, 4);
    check(dungeonSearchSceneAt(dungeon, room, 5, 4) !=
          SearchScene::REVEALED_TRAP,
          "undiscovered trap does not influence narration");
    knownTrap->discovered = true;
    check(dungeonSearchSceneAt(dungeon, room, 5, 4) ==
          SearchScene::REVEALED_TRAP,
          "revealed trap narration matches visible overlay");
    knownTrap->disabled = true;
    check(dungeonSearchSceneAt(dungeon, room, 5, 4) ==
          SearchScene::DISARMED_TRAP,
          "disarmed trap narration matches visible overlay");
    check(forestSearchScene(TILE_TREE) == SearchScene::TREE &&
          forestSearchScene(TILE_MUD) == SearchScene::GRASS,
          "forest descriptions reflect rendered tree and grass artwork");

    const char* first = searchSceneDescription(SearchScene::PLAIN_STONE, 4, 0);
    for (unsigned scene = 0; scene < static_cast<unsigned>(SearchScene::COUNT);
         ++scene)
        for (uint8_t variation = 0; variation < 4; ++variation) {
            const char* description = searchSceneDescription(
                static_cast<SearchScene>(scene), 0, variation);
            check(description && description[0],
                  "every supported visual scene has four descriptions");
        }
    for (uint8_t i = 1; i < 4; ++i)
        check(std::strcmp(first, searchSceneDescription(
            SearchScene::PLAIN_STONE, 4, i)) != 0,
            "cosmetic selection rotates without immediate repetition");
    randomSeed(44011);
    const int expected = rollDie(20);
    randomSeed(44011);
    for (uint8_t i = 0; i < 4; ++i)
        (void)searchSceneDescription(SearchScene::SKULL, i, i);
    check(rollDie(20) == expected,
          "cosmetic descriptions do not consume gameplay RNG");

    SearchOutcome mixed{};
    mixed.result = SearchResult::DISCOVERY;
    mixed.mimicDetected = true;
    mixed.discoveredTrap = TRAP_SPIKE_PLATE;
    mixed.item = ITEM_ROPE;
    mixed.context = SearchContext::CRATE;
    char text[96] = {};
    formatSearchOutcomeMessage(mixed, text, sizeof(text));
    const char* mimic = std::strstr(text, "Mimic");
    const char* trap = std::strstr(text, "Trap");
    const char* loot = std::strstr(text, "Found");
    check(mimic && trap && loot && mimic < trap && trap < loot,
          "Mimic, trap and loot all appear in priority order");
    for (int id = 1; id < ITEM_COUNT; ++id) {
        const Item* definition = getItem(static_cast<ItemID>(id));
        if (!definition) continue;
        mixed.item = static_cast<ItemID>(id);
        formatSearchOutcomeMessage(mixed, text, sizeof(text));
        check(std::strstr(text, definition->name) != nullptr,
              "shared discovery text retains each item name");
    }
    mixed = SearchOutcome{};
    mixed.result = SearchResult::MISSED;
    mixed.scene = SearchScene::CRATE;
    formatSearchOutcomeMessage(mixed, text, sizeof(text));
    check(!std::strstr(text, "loot") && !std::strstr(text, "trap") &&
          !std::strstr(text, "Mimic"),
          "failed search narration does not disclose hidden discoveries");
}

void environmentalLootBalance() {
    check(searchLootChance(SearchLootTarget::CRATE) == 60 &&
          searchLootChance(SearchLootTarget::BARREL) == 50 &&
          searchLootChance(SearchLootTarget::DRAWERS) == 45 &&
          searchLootChance(SearchLootTarget::RUBBLE) == 20 &&
          searchLootChance(SearchLootTarget::FLOOR) == 2 &&
          searchLootChance(SearchLootTarget::DECORATION) == 0,
          "environmental occupancy probabilities are centralized");
    check(selectMundaneLootAvailable(MUNDANE_LOOT_GOBLINOID, 0) ==
              ITEM_ROPE &&
          selectMundaneLootAvailable(MUNDANE_LOOT_CRYPT, 0) ==
              ITEM_CANDLE &&
          selectMundaneLootAvailable(MUNDANE_LOOT_ABERRATION_VICTIMS, 0) ==
              ITEM_ROPE &&
          selectMundaneLootAvailable(MUNDANE_LOOT_CAVERN_REMAINS, 0) ==
              ITEM_ROPE,
          "theme pools retain their distinct ordinary supply mix");
    const MundaneLootPool pools[] = {
        MUNDANE_LOOT_GOBLINOID, MUNDANE_LOOT_CRYPT,
        MUNDANE_LOOT_ABERRATION_VICTIMS, MUNDANE_LOOT_CAVERN_REMAINS,
        MUNDANE_LOOT_CRATE, MUNDANE_LOOT_BARREL, MUNDANE_LOOT_RUBBLE,
        MUNDANE_LOOT_LOST_SUPPLIES
    };
    for (MundaneLootPool pool : pools)
        for (uint32_t roll = 0; roll < 128; ++roll) {
            const ItemID item = selectMundaneLootAvailable(pool, roll);
            check(item != ITEM_NONE && getItem(item) &&
                  isMerchantDemandItemEligible(MERCHANT_TOWN, item),
                  "ordinary environmental loot is usable and shopkeeper eligible");
            check(!isMerchantDemandItemEligible(MERCHANT_SHADY, item),
                  "Mysterious Alley demand excludes ordinary supplies");
        }
}
}

int main() {
    try {
        randomSeed(41223);
        targetingAndPerception();
        destructionAndAction();
        rubbleAndForest();
        remainsUseExistingLoot();
        trapDiscoveryAndDisarming();
        independentLootAndMagicRestrictions();
        mimicChestDetectionAndPersistence();
        separateCombatActions();
        multiplayerSearchWire();
        environmentalDescriptionsAndPriority();
        environmentalLootBalance();
        std::cout << "PASS search, trap discovery/disarm, Mimic detection, wire\n";
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
