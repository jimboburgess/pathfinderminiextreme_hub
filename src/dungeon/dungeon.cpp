#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "native_rooms.h"
#include "native_party.h"
#include "context_fields.h"
#endif
//
// Created by james on 7/12/2026.
//

#include "dungeon.h"
#include "elevation.h"
#include "elevationmovement.h"
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "forest/forest.h"
#endif
#include <Arduino.h>
#include "roomgen.h"
#include "dungeongraph.h"
#include "partycohesion.h"
#include "riddlepuzzle.h"
#include "puzzleroom.h"
#include "numbertilepuzzle.h"
#include "mimic.h"
#include "data/entityspawn.h"
#include "dungeon/flight.h"
#include "data/game.h"
#include "combat.h"
#include "aberrationabilities.h"
#include "graphics/display.h"
#include "graphics/messagelog.h"
#include "town/merchant_demand.h"
#include "map/awareness.h"
#include "map/mapeffects.h"
#include "map/interaction.h"
#include "map/worlditems.h"
#include "input/inventorymenu.h"
#include "input/menu.h"
#include "multiplayer/multiplayer_activity.h"

Dungeon dungeon;

EncounterTheme encounterThemeForRoom(
    RoomType roomType,
    EncounterTheme dungeonTheme)
{
    return roomType == ROOM_ENTRANCE || roomType == ROOM_COMBAT || roomType == ROOM_AMBUSH ||
           roomType == ROOM_BOSS
        ? dungeonTheme
        : ENCOUNTER_NONE;
}

const char* dungeonEntranceMessage(EncounterTheme theme)
{
    switch (theme) {
        case ENCOUNTER_GOBLIN: return "Crude banners mark the goblinoid warrens.";
        case ENCOUNTER_UNDEAD: return "Cold torchlight fills the undead crypts.";
        case ENCOUNTER_ABERRATION: return "The aberration depths pulse around you.";
        case ENCOUNTER_SPIDER: return "Webs veil the monster-infested caverns.";
        default: return "Entered dungeon.";
    }
}

namespace
{

RoomType selectMiddleRoomType()
{
    return selectMiddleRoomTypeFromRoll(static_cast<uint8_t>(random(100)));
}

Direction selectPuzzleLockedExitDirection(
    const Dungeon& dungeon, uint8_t roomIndex)
{
    const DungeonRoom& room = dungeon.rooms[roomIndex];
    Direction lockedDirection = room.connectionCount > 0
        ? room.connections[0].direction : DIR_NORTH;
    const uint8_t currentDistance = getRoomDistanceFromEntrance(
        dungeon, roomIndex);
    for (uint8_t index = 0; index < room.connectionCount; ++index)
    {
        const RoomConnection& connection = room.connections[index];
        const uint8_t neighbor = getRoomNeighbor(room, connection.direction);
        if (neighbor != NO_ROOM &&
            getRoomDistanceFromEntrance(dungeon, neighbor) > currentDistance)
        {
            lockedDirection = connection.direction;
            break;
        }
    }
    return lockedDirection;
}

constexpr uint8_t REGULAR_PUZZLE_TYPE_MASK =
    dungeonPuzzleTypeMask(PUZZLE_BELLS) |
    dungeonPuzzleTypeMask(PUZZLE_NUMBER_TILES) |
    dungeonPuzzleTypeMask(PUZZLE_BRAZIERS);

DungeonPuzzleType selectPlannedPuzzleType(
    uint8_t roll, uint8_t plannedTypeMask)
{
    const uint8_t excluded =
        (plannedTypeMask & REGULAR_PUZZLE_TYPE_MASK) ==
            REGULAR_PUZZLE_TYPE_MASK
        ? 0 : plannedTypeMask;
    return selectRandomPuzzleType(roll, excluded);
}

uint8_t puzzlePlanningRoll(const Dungeon& dungeon, uint8_t roomIndex)
{
    const DungeonRoom& room = dungeon.rooms[roomIndex];
    const uint32_t hash = roomIndex * 37u +
        static_cast<uint8_t>(room.dungeonX + 32) * 17u +
        static_cast<uint8_t>(room.dungeonY + 32) * 29u +
        room.north * 3u + room.east * 5u + room.south * 7u + room.west * 11u +
        static_cast<uint8_t>(dungeon.encounterTheme) * 13u +
        (player.level > 0 ? player.level : 1) * 19u;
    return static_cast<uint8_t>(hash % 100u);
}

bool isNumberPuzzleGraphLayoutEligible(const DungeonRoom& room)
{
    return getRoomDegree(room) == 2;
}

bool hasReservableNumberPuzzleLayout(const Dungeon& dungeon)
{
    for (uint8_t roomIndex = 1; roomIndex < dungeon.roomCount; ++roomIndex)
    {
        if (roomIndex == dungeon.riddleRoom ||
            roomIndex == dungeon.bossRoom ||
            roomIndex == dungeon.treasureRoom)
            continue;
        if (isNumberPuzzleGraphLayoutEligible(dungeon.rooms[roomIndex]))
            return true;
    }
    return false;
}

uint8_t movePuzzleRoomToNumberEligibleLayout(
    Dungeon& dungeon, uint8_t puzzleRoomIndex, uint8_t searchRoll)
{
    for (uint8_t offset = 0; offset < dungeon.roomCount; ++offset)
    {
        const uint8_t candidateIndex = static_cast<uint8_t>(
            (searchRoll + offset) % dungeon.roomCount);
        if (candidateIndex <= 1 || candidateIndex == dungeon.riddleRoom ||
            candidateIndex == dungeon.bossRoom ||
            candidateIndex == dungeon.treasureRoom ||
            dungeon.rooms[candidateIndex].type == ROOM_PUZZLE)
            continue;
        if (!isNumberPuzzleGraphLayoutEligible(
                dungeon.rooms[candidateIndex]))
            continue;

        DungeonRoom& source = dungeon.rooms[puzzleRoomIndex];
        DungeonRoom& destination = dungeon.rooms[candidateIndex];
        source.type = destination.type;
        source.encounterTheme = encounterThemeForRoom(
            source.type, dungeon.encounterTheme);
        destination.type = ROOM_PUZZLE;
        destination.puzzleType = PUZZLE_NONE;
        destination.encounterTheme = ENCOUNTER_NONE;
        return candidateIndex;
    }
    return NO_ROOM;
}

void planRegularPuzzleRooms(
    Dungeon& dungeon,
    DungeonPuzzleType plannedPuzzleTypes[MAX_ROOMS],
    DungeonPuzzleType initialPuzzleTypes[MAX_ROOMS],
    DungeonPuzzleGenerationStatistics* statistics)
{
    uint8_t originalPuzzleRooms[MAX_ROOMS] = {};
    uint8_t originalPuzzleRoomCount = 0;
    for (uint8_t roomIndex = 1; roomIndex < dungeon.roomCount; ++roomIndex)
        if (roomIndex != dungeon.riddleRoom &&
            dungeon.rooms[roomIndex].type == ROOM_PUZZLE)
            originalPuzzleRooms[originalPuzzleRoomCount++] = roomIndex;

    DungeonPuzzleType requestedTypes[MAX_ROOMS] = {};
    DungeonPuzzleType initialRequestedTypes[MAX_ROOMS] = {};
    uint8_t plannedTypeMask = 0;
    for (uint8_t index = 0; index < originalPuzzleRoomCount; ++index)
    {
        const uint8_t roomIndex = originalPuzzleRooms[index];
        const uint8_t selectionRoll = puzzlePlanningRoll(dungeon, roomIndex);
        requestedTypes[index] = selectPlannedPuzzleType(
            selectionRoll, plannedTypeMask);
        initialRequestedTypes[index] = requestedTypes[index];
        if (statistics != nullptr)
        {
            ++statistics->requestedRooms;
            ++statistics->preferredSelections[requestedTypes[index]];
        }
        plannedTypeMask |= dungeonPuzzleTypeMask(requestedTypes[index]);
    }

    // In a multi-puzzle dungeon, a compatible two-room layout should not
    // become the common Bell+Brazier pair merely because Number layouts are
    // unavailable elsewhere. Reserve one compatible slot for Number and keep
    // the other weighted selection, preserving variety without changing the
    // configured 34/33/33 selection weights or the puzzle-room count.
    if (originalPuzzleRoomCount > 1 &&
        (plannedTypeMask & dungeonPuzzleTypeMask(PUZZLE_NUMBER_TILES)) == 0 &&
        hasReservableNumberPuzzleLayout(dungeon))
    {
        const uint8_t replacement = static_cast<uint8_t>(
            puzzlePlanningRoll(dungeon, originalPuzzleRooms[0]) %
            originalPuzzleRoomCount);
        requestedTypes[replacement] = PUZZLE_NUMBER_TILES;
        if (statistics != nullptr)
            ++statistics->geometryReservedNumberRooms;
    }

    bool assignedOriginalRoom[MAX_ROOMS] = {};
    for (uint8_t index = 0; index < originalPuzzleRoomCount; ++index)
    {
        if (requestedTypes[index] != PUZZLE_NUMBER_TILES) continue;

        uint8_t destinationIndex = NO_ROOM;
        const uint8_t searchStart = static_cast<uint8_t>(
            puzzlePlanningRoll(dungeon, originalPuzzleRooms[index]) %
            originalPuzzleRoomCount);
        for (uint8_t offset = 0; offset < originalPuzzleRoomCount; ++offset)
        {
            const uint8_t candidateSlot = static_cast<uint8_t>(
                (searchStart + offset) % originalPuzzleRoomCount);
            const uint8_t candidateIndex = originalPuzzleRooms[candidateSlot];
            if (!assignedOriginalRoom[candidateSlot] &&
                dungeon.rooms[candidateIndex].type == ROOM_PUZZLE &&
                isNumberPuzzleGraphLayoutEligible(
                    dungeon.rooms[candidateIndex]))
            {
                assignedOriginalRoom[candidateSlot] = true;
                destinationIndex = candidateIndex;
                break;
            }
        }

        if (destinationIndex == NO_ROOM)
        {
            uint8_t sourceSlot = NO_ROOM;
            for (uint8_t offset = 0; offset < originalPuzzleRoomCount; ++offset)
            {
                const uint8_t candidateSlot = static_cast<uint8_t>(
                    (searchStart + offset) % originalPuzzleRoomCount);
                if (!assignedOriginalRoom[candidateSlot] &&
                    dungeon.rooms[originalPuzzleRooms[candidateSlot]].type ==
                        ROOM_PUZZLE)
                {
                    sourceSlot = candidateSlot;
                    break;
                }
            }
            if (sourceSlot != NO_ROOM)
            {
                destinationIndex = movePuzzleRoomToNumberEligibleLayout(
                    dungeon, originalPuzzleRooms[sourceSlot],
                    static_cast<uint8_t>(
                        puzzlePlanningRoll(
                            dungeon, originalPuzzleRooms[sourceSlot]) +
                        originalPuzzleRooms[sourceSlot]));
                if (destinationIndex != NO_ROOM)
                {
                    assignedOriginalRoom[sourceSlot] = true;
                    if (statistics != nullptr)
                        ++statistics->relocatedNumberRooms;
                }
            }
        }

        if (destinationIndex != NO_ROOM)
        {
            plannedPuzzleTypes[destinationIndex] = PUZZLE_NUMBER_TILES;
            initialPuzzleTypes[destinationIndex] = initialRequestedTypes[index];
        }
        else
        {
            requestedTypes[index] = selectRandomPuzzleType(
                puzzlePlanningRoll(dungeon, originalPuzzleRooms[index]),
                dungeonPuzzleTypeMask(PUZZLE_NUMBER_TILES));
            if (statistics != nullptr) ++statistics->fallbackSelections;
        }
    }

    uint8_t remainingSlot = 0;
    for (uint8_t index = 0; index < originalPuzzleRoomCount; ++index)
    {
        if (requestedTypes[index] == PUZZLE_NUMBER_TILES) continue;
        while (remainingSlot < originalPuzzleRoomCount &&
               (assignedOriginalRoom[remainingSlot] ||
                dungeon.rooms[originalPuzzleRooms[remainingSlot]].type !=
                    ROOM_PUZZLE))
            ++remainingSlot;
        if (remainingSlot >= originalPuzzleRoomCount) break;
        assignedOriginalRoom[remainingSlot] = true;
        plannedPuzzleTypes[originalPuzzleRooms[remainingSlot]] =
            requestedTypes[index];
        initialPuzzleTypes[originalPuzzleRooms[remainingSlot]] =
            initialRequestedTypes[index];
        ++remainingSlot;
    }
}

void clearActiveDungeonEntities(Dungeon& dungeon)
{
    for (uint8_t i = 0; i < MAX_ENTITIES; ++i)
        dungeon.activeDungeonEntities[i] = Entity{};
    dungeon.entityCount = 0;
}

void resetActiveRoomTurnState(Dungeon& dungeon)
{
    for (uint8_t i = 0; i < dungeon.entityCount; ++i)
        dungeon.activeDungeonEntities[i].turn = TurnState{};
}

bool persistentMonsterIsLiving(const PersistentEntity& entity)
{
    return entity.type == ENTITY_MONSTER &&
        (entity.flags & PERSISTENT_ENTITY_ACTIVE) != 0 &&
        entity.payload.monster.state == STATE_ALIVE;
}

bool persistentTreasureChestIsEmpty(const PersistentEntity& entity)
{
    return entity.type == ENTITY_CHEST &&
        (entity.flags & PERSISTENT_ENTITY_ACTIVE) != 0 &&
        entity.payload.chest.loot.generated &&
        entity.payload.chest.loot.itemCount == 0 &&
        entity.payload.chest.loot.gold == 0;
}

void updateRoomCompletion(Dungeon& dungeon, uint8_t roomIndex)
{
    if (roomIndex >= dungeon.roomCount)
        return;

    DungeonRoomRuntime& runtime = dungeon.roomRuntime[roomIndex];

    if (!runtime.initialized)
        return;

    const bool roomIsActive = dungeon.loadedRoom == roomIndex &&
        (dungeon.entities == dungeon.activeDungeonEntities
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
         || pfme::runtime::nativeRoomsActive()
#endif
        );
    bool hasLivingMonster = false;
    if (roomIsActive)
    {
        for (uint8_t i = 0; i < dungeon.entityCount; ++i)
        {
            const Entity& entity = dungeon.entities[i];
            if (entity.active && entity.type == ENTITY_MONSTER &&
                entity.character.team == TEAM_MONSTER &&
                entity.character.state == STATE_ALIVE)
            {
                hasLivingMonster = true;
                break;
            }
        }
    }
    else if (runtime.persistenceReady)
    {
        for (uint8_t i = 0; i < runtime.persistentEntityCount; ++i)
            if (persistentMonsterIsLiving(
                    runtime.entityStorage.compact.persistentEntities[i]))
            {
                hasLivingMonster = true;
                break;
            }
    }

    if (dungeon.rooms[roomIndex].type == ROOM_PUZZLE &&
        dungeon.rooms[roomIndex].puzzleType != PUZZLE_NONE)
    {
        dungeon.rooms[roomIndex].completed = isDungeonPuzzleComplete(
            dungeon.rooms[roomIndex]);
    }
    else
    {
        dungeon.rooms[roomIndex].completed = !hasLivingMonster;
    }

    if (roomIndex == dungeon.treasureRoom)
    {
        if (roomIsActive)
        {
            for (uint8_t i = 0; i < dungeon.entityCount; ++i)
            {
                const Entity& entity = dungeon.entities[i];
                if (entity.active && entity.type == ENTITY_CHEST &&
                    entity.loot.generated && entity.loot.itemCount == 0 &&
                    entity.loot.gold == 0)
                    dungeon.finalTreasureLooted = true;
            }
        }
        else if (runtime.persistenceReady)
            for (uint8_t i = 0; i < runtime.persistentEntityCount; ++i)
                if (persistentTreasureChestIsEmpty(
                        runtime.entityStorage.compact.persistentEntities[i]))
                    dungeon.finalTreasureLooted = true;
    }

    if (roomIndex == dungeon.bossRoom)
        dungeon.finalEncounterCleared = !hasLivingMonster;
}

bool packActiveEntities(
    const Dungeon& dungeon, PersistentEntity destination[MAX_ENTITIES],
    uint8_t& packedCount)
{
    packedCount = 0;
    for (uint8_t i = 0; i < dungeon.entityCount; ++i)
    {
        const Entity& source = dungeon.activeDungeonEntities[i];
        if (source.type == ENTITY_PLAYER)
            continue;
        if (source.type == ENTITY_NONE)
        {
            if (source.active) return false;
            continue;
        }
        if (packedCount >= MAX_ENTITIES ||
            !packPersistentEntity(source, destination[packedCount]))
            return false;
        ++packedCount;
    }
    return true;
}

bool validatePersistentRoom(const DungeonRoomRuntime& runtime)
{
    if (!runtime.persistenceReady ||
        runtime.persistentEntityCount > MAX_ENTITIES)
        return false;
    Entity probe{};
    for (uint8_t i = 0; i < runtime.persistentEntityCount; ++i)
        if (!inflatePersistentEntity(
                runtime.entityStorage.compact.persistentEntities[i], probe))
            return false;
    return true;
}

void copyActivePlayerToGlobal(Dungeon& dungeon)
{
    Entity* playerEntity = getPlayerEntity(
        dungeon.activeDungeonEntities, dungeon.entityCount);
    if (playerEntity != nullptr)
        player = playerEntity->character;
}

bool inflateRoomEntities(Dungeon& dungeon, const DungeonRoomRuntime& runtime)
{
    clearActiveDungeonEntities(dungeon);
    for (uint8_t i = 0; i < runtime.persistentEntityCount; ++i)
    {
        if (!inflatePersistentEntity(
                runtime.entityStorage.compact.persistentEntities[i],
                dungeon.activeDungeonEntities[i]))
        {
            clearActiveDungeonEntities(dungeon);
            return false;
        }
        ++dungeon.entityCount;
    }
    return true;
}

bool canPlaceRoomMonster(const DungeonRoom& room, const Entity& entity, int x, int y)
{
    const int width = getEntityTileWidth(entity), height = getEntityTileHeight(entity);
    if (x < 1 || y < 1 || x + width >= ROOM_WIDTH || y + height >= ROOM_HEIGHT)
        return false;
    if (!hasElevationFootprintSupport(room.map, x, y, width, height))
        return false;
    for (int dy = 0; dy < height; ++dy)
        for (int dx = 0; dx < width; ++dx) {
            const int px = x + dx, py = y + dy;
            if (!isDungeonFloorTerrain(room.map.tiles[py][px]) ||
                isTerrainGap(room, px, py)) return false;
            for (uint8_t i = 0; i < room.connectionCount && i < MAX_ROOM_CONNECTIONS; ++i) {
                const auto& door = room.connections[i];
                const auto offset = directionOffsets[(door.direction + 4) % 8];
                if (px == door.x + offset.dx && py == door.y + offset.dy) return false;
            }
        }
    return true;
}

static void fitElevatedRoomMonsters(Dungeon& dungeon, DungeonRoom& room)
{
    bool elevated = false;
    for (const auto& row : room.map.elevation)
        for (uint8_t tile : row)
            if (tile) elevated = true;
    if (!elevated) return;

    for (uint8_t i = 0; i < dungeon.entityCount; ++i) {
        Entity& monster = dungeon.entities[i];
        if (!monster.active || monster.type != ENTITY_MONSTER || !monster.monster)
            continue;
        const int width = getEntityTileWidth(monster), height = getEntityTileHeight(monster);
        const int preference = monster.monster->script == SCRIPT_RANGED ? 1 :
            monster.character.creatureType == CREATURE_OOZE ? -1 : 0;
        int bestScore = -32768, bestX = monster.x, bestY = monster.y;
        for (int y = 1; y < ROOM_HEIGHT - height; ++y)
            for (int x = 1; x < ROOM_WIDTH - width; ++x) {
                const int distance = abs(x - int(monster.x)) + abs(y - int(monster.y));
                ElevationTile tile;
                getTileElevation(room.map, x, y, tile);
                const int score = preference * int(tile.level) * 3 -
                    distance - (distance > 3 ? 30 : 0);
                if (score <= bestScore || !canPlaceRoomMonster(room, monster, x, y))
                    continue;
                bool occupied = false;
                for (uint8_t j = 0; j < dungeon.entityCount && !occupied; ++j)
                    if (j != i && dungeon.entities[j].active)
                        for (int dy = 0; dy < height; ++dy)
                            for (int dx = 0; dx < width; ++dx)
                                if (entityOccupiesTile(dungeon.entities[j], x + dx, y + dy))
                                    occupied = true;
                if (!occupied) { bestScore = score; bestX = x; bestY = y; }
            }
        monster.x = static_cast<uint8_t>(bestX);
        monster.y = static_cast<uint8_t>(bestY);
        fitFlightToRoom(monster, room.map);
    }
}

void initializeRoomEntities(
    Dungeon& dungeon,
    DungeonRoom& room,
    DungeonRoomRuntime& runtime)
{
    clearActiveDungeonEntities(dungeon);
    runtime.persistentEntityCount = 0;
    runtime.persistenceReady = false;
    uint8_t themedSpawnIndex = 0;

    // Marker tiles are consumed exactly once for this dungeon run. Subsequent
    // visits inflate the compact snapshot instead of regenerating occupants.
    for (int y = 0; y < ROOM_HEIGHT; y++)
    {
        for (int x = 0; x < ROOM_WIDTH; x++)
        {
            switch (room.map.tiles[y][x])
            {
                case TILE_ENEMY_START:
                {
                    const uint32_t selectionRoll =
                        static_cast<uint8_t>(room.dungeonX + 32) * 37u +
                        static_cast<uint8_t>(room.dungeonY + 32) * 17u +
                        static_cast<uint8_t>(room.type) * 19u +
                        themedSpawnIndex * 13u + dungeon.encounterLevel * 7u;
                    const MonsterID monsterID = room.type == ROOM_BOSS
                        ? getThemedBossMonster(
                            room.encounterTheme, themedSpawnIndex,
                            dungeon.encounterLevel, selectionRoll)
                        : getThemedMonster(
                            room.encounterTheme, themedSpawnIndex,
                            dungeon.encounterLevel,
                            room.type == ROOM_AMBUSH
                                ? DUNGEON_ENCOUNTER_AMBUSH
                                : DUNGEON_ENCOUNTER_NORMAL,
                            selectionRoll);
                    themedSpawnIndex++;
                    const bool bossMarker = room.type == ROOM_BOSS &&
                        themedSpawnIndex == 1;
                    const DungeonEncounterDifficulty encounterDifficulty =
                        room.type == ROOM_AMBUSH
                            ? DUNGEON_ENCOUNTER_AMBUSH
                            : DUNGEON_ENCOUNTER_NORMAL;
                    const MonsterVariant variant =
                        (room.encounterTheme == ENCOUNTER_GOBLIN ||
                         room.encounterTheme == ENCOUNTER_UNDEAD ||
                         room.encounterTheme == ENCOUNTER_ABERRATION ||
                         room.encounterTheme == ENCOUNTER_SPIDER) && !bossMarker
                        ? selectMonsterVariant(monsterID, dungeon.encounterLevel,
                            dungeonEncounterCRLimit(dungeon.encounterLevel,
                                encounterDifficulty, room.type == ROOM_BOSS),
                            selectionRoll)
                        : MONSTER_STANDARD;
                    spawnMonster(
                        dungeon.entities,
                        dungeon.entityCount,
                        monsterID,
                        x,
                        y,
                        variant);
                    room.map.tiles[y][x] = TILE_FLOOR;
                    break;
                }

                case TILE_GIANT_SPIDER_START:
                {
                    const uint32_t roll = themedSpawnIndex++ * 13u +
                        dungeon.encounterLevel * 7u +
                        static_cast<uint8_t>(room.dungeonX + 32) * 37u;
                    spawnMonster(
                        dungeon.entities,
                        dungeon.entityCount,
                        MONSTER_GIANT_SPIDER,
                        x,
                        y,
                        selectMonsterVariant(MONSTER_GIANT_SPIDER,
                            dungeon.encounterLevel,
                            dungeonEncounterCRLimit(dungeon.encounterLevel,
                                DUNGEON_ENCOUNTER_NORMAL, false), roll));
                    room.map.tiles[y][x] = TILE_FLOOR;
                    break;
                }

                case TILE_MEDIUM_SPIDER_START:
                {
                    const uint32_t roll = themedSpawnIndex++ * 13u +
                        dungeon.encounterLevel * 7u +
                        static_cast<uint8_t>(room.dungeonY + 32) * 17u;
                    spawnMonster(
                        dungeon.entities,
                        dungeon.entityCount,
                        MONSTER_MEDIUM_SPIDER,
                        x,
                        y,
                        selectMonsterVariant(MONSTER_MEDIUM_SPIDER,
                            dungeon.encounterLevel,
                            dungeonEncounterCRLimit(dungeon.encounterLevel,
                                DUNGEON_ENCOUNTER_NORMAL, false), roll));
                    room.map.tiles[y][x] = TILE_FLOOR;
                    break;
                }

                case TILE_SKELETON_MAGE_START:
                    spawnMonster(
                        dungeon.entities,
                        dungeon.entityCount,
                        MONSTER_SKELETON_MAGE,
                        x,
                        y);
                    room.map.tiles[y][x] = TILE_FLOOR;
                    break;

                case TILE_SKELETON_START:
                    spawnMonster(
                        dungeon.entities,
                        dungeon.entityCount,
                        MONSTER_SKELETON,
                        x,
                        y);
                    room.map.tiles[y][x] = TILE_FLOOR;
                    break;

                case TILE_CHEST_SPAWN:
                case TILE_MIMIC_CHEST_SPAWN:
                {
                    const bool mimicDisguised =
                        room.map.tiles[y][x] == TILE_MIMIC_CHEST_SPAWN;
                    Entity* chest = spawnEntity(
                        dungeon.entities,
                        dungeon.entityCount,
                        ENTITY_CHEST,
                        x,
                        y);
                    if (chest != nullptr)
                    {
                        chest->locked = true;
                        chest->opened = false;
                        chest->sprite = chestclosed;
                        chest->mimicDisguised = mimicDisguised;
                    }
                    room.map.tiles[y][x] = TILE_FLOOR;
                    break;
                }

                case TILE_LOOT_SPAWN:
                    spawnEntity(
                        dungeon.entities,
                        dungeon.entityCount,
                        ENTITY_LOOT,
                        x,
                        y);
                    room.map.tiles[y][x] = TILE_FLOOR;
                    break;

                case TILE_NPC_SPAWN:
                    if (room.npcSpawn.id == NPC_NONE)
                    {
                        room.npcSpawn.id = NPC_BERTRAM_RIDDLEMAN;
                        room.npcSpawn.x = static_cast<int8_t>(x);
                        room.npcSpawn.y = static_cast<int8_t>(y);
                    }
                    room.map.tiles[y][x] = TILE_FLOOR;
                    break;

                default:
                    break;
            }
        }
    }

    if (room.npcSpawn.id != NPC_NONE)
    {
        if (room.npcSpawn.id == NPC_BERTRAM_RIDDLEMAN &&
            room.npcSpawn.riddle.id == RIDDLE_NONE)
        {
            const uint8_t shuffleRolls[3] = {
                static_cast<uint8_t>(random(256)),
                static_cast<uint8_t>(random(256)),
                static_cast<uint8_t>(random(256))};
            initializeRiddleState(
                room.npcSpawn.riddle,
                static_cast<RiddleID>(random(RIDDLE_COUNT)),
                shuffleRolls);
        }
        spawnNPC(
            dungeon.entities,
            dungeon.entityCount,
            room.npcSpawn.id,
            static_cast<uint8_t>(room.npcSpawn.x),
            static_cast<uint8_t>(room.npcSpawn.y));
    }

    fitElevatedRoomMonsters(dungeon, room);
    runtime.initialized = true;
}

Entity* attachDungeonPlayer(
    Dungeon& dungeon,
    DungeonRoomRuntime&)
{
    if (dungeon.entityCount >= MAX_ENTITIES)
        return nullptr;
    Entity& playerEntity = dungeon.entities[dungeon.entityCount++];
    playerEntity = Entity{};
    playerEntity.active = true;
    playerEntity.type = ENTITY_PLAYER;
    playerEntity.ownerPlayerID = SINGLE_PLAYER_ID;
    playerEntity.character = player;
    playerEntity.sprite = getPlayerSprite(
        playerEntity.character.characterClass);

    return &playerEntity;
}

bool findSafePlayerEntry(
    const Dungeon& dungeon,
    const DungeonRoom& room,
    uint8_t requestedX,
    uint8_t requestedY,
    uint8_t& resultX,
    uint8_t& resultY)
{
    int bestDistance = ROOM_WIDTH + ROOM_HEIGHT;
    bool found = false;

    for (uint8_t y = 0; y < ROOM_HEIGHT; y++)
    {
        for (uint8_t x = 0; x < ROOM_WIDTH; x++)
        {
            if (room.map.tiles[y][x] != TILE_FLOOR || isTerrainGap(room, x, y) ||
                getEntityAt(
                    dungeon.entities,
                    dungeon.entityCount,
                    x,
                    y) != nullptr)
            {
                continue;
            }

            const int distance =
                abs(static_cast<int>(x) - requestedX) +
                abs(static_cast<int>(y) - requestedY);

            if (!found || distance < bestDistance)
            {
                found = true;
                bestDistance = distance;
                resultX = x;
                resultY = y;
            }
        }
    }

    return found;
}
}

const char* roomTypeName(RoomType type)
{
    switch (type)
    {
        case ROOM_ENTRANCE:     return "Entrance";
        case ROOM_COMBAT:       return "Combat";
        case ROOM_AMBUSH:       return "Ambush";
        case ROOM_PUZZLE:       return "Puzzle";
        case ROOM_TREASURE:     return "Treasure";
        case ROOM_EMPTY:        return "Empty";
        case ROOM_BOSS:         return "Boss";
    }

    return "Unknown";
}

DungeonRubblePlan createDungeonRubblePlan(
    uint8_t themeRoll,
    uint8_t guaranteedMiddleRoomRoll,
    uint8_t optionalRoomChanceRoll,
    uint8_t optionalMiddleRoomRoll)
{
    DungeonRubblePlan plan{};
    plan.enabled = themeRoll < DUNGEON_RUBBLE_THEME_CHANCE_PERCENT;

    if (!plan.enabled)
        return plan;

    const uint8_t guaranteedRoom =
        guaranteedMiddleRoomRoll % MIDDLE_ROOM_COUNT;
    plan.middleRooms[guaranteedRoom] = true;

    // At most one additional middle room receives rubble. This keeps the
    // theme visible without making every ordinary room difficult terrain.
    if (optionalRoomChanceRoll < OPTIONAL_RUBBLE_ROOM_CHANCE_PERCENT)
    {
        const uint8_t offset = 1 + optionalMiddleRoomRoll %
            (MIDDLE_ROOM_COUNT - 1);
        const uint8_t optionalRoom =
            (guaranteedRoom + offset) % MIDDLE_ROOM_COUNT;
        plan.middleRooms[optionalRoom] = true;
    }

    return plan;
}

void enterDungeon()
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::startNativePartyAdventure(false))return;
#endif
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if (pfme::runtime::nativeRoomsActive()) {
        if (combat.active) { setGameMessage("Wait for the encounter to finish.");return; }
        dungeon.currentRoom=0;
        if (!dungeon.runActive) generateDungeon(dungeon);
        else if (!loadRoom(dungeon,ENTRY_START)) { setGameMessage("Dungeon entry unavailable.");return; }
        if (!pfme::runtime::nativeActor(pfme::runtime::selectedController())) return;
        gameState=GAME_DUNGEON;moveDirection=DIR_EAST;
        previousMoveDirection=moveDirection;
        auto* actor=pfme::runtime::nativeActor(pfme::runtime::selectedController());
        previousPlayerPosition={actor->x,actor->y};
        backgroundNeedsRedraw=true;redrawType=REDRAW_FULL;needsRedraw=true;
        setGameMessage(dungeonEntranceMessage(dungeon.encounterTheme));return;
    }
#endif
    // Entering a map must never inherit a stale encounter. Return to Town is
    // the primary cleanup path; this is the requested defensive safety net.
    abortCombat();

    const bool resumingRun = hasResumableDungeon(dungeon);

    // A completed run is not a resumable adventure. Normally town travel has
    // already reset it, but keep entry defensive if completion was reached by
    // another path.
    if (dungeon.runActive && !resumingRun)
        resetDungeonRun(dungeon);

    if (resumingRun)
    {
        if (!loadRoom(dungeon, ENTRY_START))
        {
            setGameMessage("Could not resume dungeon.");
            return;
        }
    }
    else
    {
        generateDungeon(dungeon);
    }

    gameState = GAME_DUNGEON;
    setGameMessage(resumingRun ? "Resumed dungeon" :
                   dungeonEntranceMessage(dungeon.encounterTheme));

    Entity* player = getPlayerEntity(
        dungeon.entities,
        dungeon.entityCount);

    if (player)
    {
        previousPlayerPosition.x = player->x;
        previousPlayerPosition.y = player->y;
    }

    moveDirection = DIR_EAST;
    previousMoveDirection = moveDirection;

    backgroundNeedsRedraw = true;

    redrawType = REDRAW_FULL;
    needsRedraw = true;
}

void generateDungeon(
    Dungeon& dungeon,
    DungeonPuzzleGenerationStatistics* puzzleStatistics,
    ElevationGenerationStatistics* elevationStatistics)
{
    if (puzzleStatistics != nullptr)
        *puzzleStatistics = DungeonPuzzleGenerationStatistics{};
    if (elevationStatistics) *elevationStatistics = ElevationGenerationStatistics{};
    resetDungeonRun(dungeon);
    dungeon.currentRoom = 0;

    Direction riddleExitDirection = DIR_NORTH;
    if (!generateDungeonLayout(dungeon, riddleExitDirection))
        return;

    dungeon.encounterLevel = player.level == 0 ? 1
        : (player.level > MAX_CHARACTER_LEVEL
            ? MAX_CHARACTER_LEVEL : player.level);
    dungeon.encounterTheme = rollDungeonEncounterTheme(
        dungeon.encounterLevel);
    Serial.print("Dungeon theme: ");
    Serial.println(encounterThemeName(dungeon.encounterTheme));

    dungeon.hasRubbleTheme =
        random(100) < DUNGEON_RUBBLE_THEME_CHANCE_PERCENT;
    bool rubbleRooms[MAX_ROOMS] = {};
    bool ordinaryRubbleSelected = false;
    uint8_t firstOrdinaryRoom = NO_ROOM;
    for (uint8_t roomIndex = 1; roomIndex < dungeon.roomCount; roomIndex++)
    {
        if (roomIndex == dungeon.bossRoom ||
            roomIndex == dungeon.treasureRoom)
            continue;
        if (firstOrdinaryRoom == NO_ROOM)
            firstOrdinaryRoom = roomIndex;
        if (dungeon.hasRubbleTheme &&
            random(100) < OPTIONAL_RUBBLE_ROOM_CHANCE_PERCENT)
        {
            rubbleRooms[roomIndex] = true;
            ordinaryRubbleSelected = true;
        }

        RoomType type = roomIndex == dungeon.riddleRoom
            ? ROOM_PUZZLE : selectMiddleRoomType();
        DungeonRoom& room = dungeon.rooms[roomIndex];
        room.type = type;
        room.puzzleType = roomIndex == dungeon.riddleRoom
            ? PUZZLE_RIDDLEMAN
            : PUZZLE_NONE;
        room.encounterTheme = encounterThemeForRoom(
            room.type, dungeon.encounterTheme);
    }

    if (dungeon.hasRubbleTheme && !ordinaryRubbleSelected &&
        firstOrdinaryRoom != NO_ROOM)
        rubbleRooms[firstOrdinaryRoom] = true;

    dungeon.rooms[0].encounterTheme = encounterThemeForRoom(
        ROOM_ENTRANCE, dungeon.encounterTheme);
    dungeon.rooms[dungeon.bossRoom].type = ROOM_BOSS;
    dungeon.rooms[dungeon.bossRoom].encounterTheme = encounterThemeForRoom(
        ROOM_BOSS, dungeon.encounterTheme);
    dungeon.rooms[dungeon.treasureRoom].type = ROOM_TREASURE;
    dungeon.rooms[dungeon.treasureRoom].encounterTheme = encounterThemeForRoom(
        ROOM_TREASURE, dungeon.encounterTheme);

    dungeon.rooms[0].discovered = true;

    DungeonPuzzleType plannedPuzzleTypes[MAX_ROOMS] = {};
    DungeonPuzzleType initialPuzzleTypes[MAX_ROOMS] = {};
    planRegularPuzzleRooms(
        dungeon, plannedPuzzleTypes, initialPuzzleTypes, puzzleStatistics);
    uint8_t usedPuzzleTypeMask = 0;

    // Generate every room
    for (uint8_t i = 0; i < dungeon.roomCount; i++)
    {
        populateRoomConnections(dungeon.rooms[i]);
        if (plannedPuzzleTypes[i] == PUZZLE_NUMBER_TILES)
            alignNumberTilePuzzleApproach(
                dungeon.rooms[i],
                selectPuzzleLockedExitDirection(dungeon, i));
        dungeon.rooms[i].shape = dungeon.rooms[i].type == ROOM_ENTRANCE
            ? SHAPE_ENTRANCE
            : (dungeon.rooms[i].type == ROOM_PUZZLE
                ? SHAPE_SQUARE : randomProductionRoomShape(dungeon.rooms[i]));
        generateRoom(dungeon.rooms[i], dungeon.encounterLevel);

        if (i == dungeon.riddleRoom)
        {
            resetDungeonPuzzleBlueprints(dungeon.rooms[i]);
            dungeon.rooms[i].puzzleType = PUZZLE_RIDDLEMAN;
            const uint8_t shuffleRolls[3] = {
                static_cast<uint8_t>(random(256)),
                static_cast<uint8_t>(random(256)),
                static_cast<uint8_t>(random(256))};
            if (!configureRiddlemanPuzzleRoom(
                    dungeon.rooms[i], riddleExitDirection,
                    static_cast<RiddleID>(random(RIDDLE_COUNT)), shuffleRolls))
            {
                resetDungeonRun(dungeon);
                return;
            }
            continue;
        }

        if (dungeon.rooms[i].type == ROOM_PUZZLE)
        {
            uint8_t puzzleRolls[PUZZLE_GENERATION_ROLL_COUNT] = {};
            for (uint8_t& roll : puzzleRolls)
                roll = static_cast<uint8_t>(random(256));
            (void)random(100);
            PuzzleRoomGenerationReport report{};
            const bool configured = configureRotatingPuzzleRoom(
                dungeon.rooms[i], plannedPuzzleTypes[i],
                selectPuzzleLockedExitDirection(dungeon, i),
                player.level > 0 ? player.level : 1,
                puzzleRolls, sizeof(puzzleRolls),
                usedPuzzleTypeMask, &report);
            if (configured)
            {
                usedPuzzleTypeMask |= dungeonPuzzleTypeMask(
                    report.selectedType);
                if (puzzleStatistics != nullptr)
                {
                    ++puzzleStatistics->configuredRooms;
                    if (report.usedFallback)
                        ++puzzleStatistics->fallbackSelections;
                }
            }
            else if (puzzleStatistics != nullptr)
                ++puzzleStatistics->failedRooms;
            if (puzzleStatistics != nullptr &&
                puzzleStatistics->diagnosticCount < MAX_ROOMS)
            {
                DungeonPuzzleGenerationStatistics::Diagnostic& diagnostic =
                    puzzleStatistics->diagnostics[
                        puzzleStatistics->diagnosticCount++];
                diagnostic.roomIndex = i;
                diagnostic.initiallySelectedType = initialPuzzleTypes[i];
                diagnostic.plannedType = report.preferredType;
                diagnostic.generatedType = report.selectedType;
                diagnostic.doorwayMask = report.doorwayMask;
                diagnostic.failureReason = report.failureReason;
                diagnostic.numberTileEligible = report.numberTileEligible;
                diagnostic.usedFallback = report.usedFallback;
            }
            // Successful puzzles own all room content. A failed dispatcher has
            // already converted the still-connected square into ROOM_EMPTY.
            continue;
        }

        // Major blockers precede difficult terrain and runtime traps so every
        // later placement system sees pillar squares as unavailable.
        populatePillarTerrain(
            dungeon.rooms[i], random(100), random(PILLAR_LAYOUT_COUNT));

        populateDungeonFurniture(
            dungeon.rooms[i], random(100), random(100), random(100),
            random(100));

        if (dungeon.hasRubbleTheme)
        {
            if (i == dungeon.bossRoom)
                populateBossRubbleTerrain(dungeon.rooms[i]);
            else if (rubbleRooms[i])
                populateRubbleTerrain(dungeon.rooms[i]);
        }

        if (i == 0)
            placeHealingFountain(dungeon.rooms[i]);

        // Ordinary graph rooms remain eligible for the existing mixed trap
        // pool. The Entrance, Boss, and final Treasure room stay authored.
        const bool allowRandomTrap =
            i > 0 && i != dungeon.bossRoom &&
            i != dungeon.treasureRoom;
        if (i > 0)
        {
            populateDungeonRoomFeatures(
                dungeon.rooms[i],
                player.level > 0 ? player.level : 1,
                allowRandomTrap);
        }
    }

    selectDungeonMimicDisguise(dungeon);
    // Apply heights after geometry, puzzle dispatch, furniture and traps.
    // This seed is consumed after existing content rolls to preserve their order.
    const uint32_t elevationSeed = static_cast<uint32_t>(random(0x7fffffffL));
    for (uint8_t i = 1; i < dungeon.roomCount; ++i)
        generateRoomElevation(dungeon.rooms[i], elevationSeed ^ (0x9e3779b9u * i),
                              elevationStatistics);
    populateDungeonSecrets(dungeon, elevationSeed ^ 0xd8ec2a5fu);
    dungeon.runActive = true;
    dumpDungeonTopology(dungeon);

    // Load the starting room
    loadRoom(dungeon, ENTRY_START);
}

bool persistActiveDungeonRoom(Dungeon& dungeon)
{
    if (dungeon.loadedRoom >= dungeon.roomCount ||
        dungeon.entities != dungeon.activeDungeonEntities)
        return false;

    DungeonRoomRuntime& runtime = dungeon.roomRuntime[dungeon.loadedRoom];
    PersistentEntity* scratch =
        runtime.entityStorage.compact.transactionScratch;
    uint8_t packedCount = 0;

    // Preflight before any combat/UI/player state changes. A representation
    // failure therefore leaves the active room byte-for-byte available.
    if (!packActiveEntities(dungeon, scratch, packedCount))
        return false;

    // Multiplayer combat uses stable room/entity references instead of these
    // active-buffer addresses, so an authoritative room swap must not abort it.
    const bool multiplayerExploration = isMultiplayerExplorationActive();
    if (!multiplayerExploration)
        abortCombat();
    closeInventoryMenu();
    clearInteractionEntityReferences();
    closeMenu();
    if (!multiplayerExploration)
    {
        copyActivePlayerToGlobal(dungeon);
        resetActiveRoomTurnState(dungeon);
    }

    // abortCombat() removes combat-local Flat-Footed and resets TurnState.
    // Repack that cleaned state before atomically committing the room snapshot.
    if (!packActiveEntities(dungeon, scratch, packedCount))
        return false;

    updateRoomCompletion(dungeon, dungeon.loadedRoom);
    for (uint8_t i = 0; i < packedCount; ++i)
        runtime.entityStorage.compact.persistentEntities[i] = scratch[i];
    for (uint8_t i = packedCount; i < MAX_ENTITIES; ++i)
        runtime.entityStorage.compact.persistentEntities[i] =
            PersistentEntity{};
    runtime.persistentEntityCount = packedCount;
    runtime.persistenceReady = true;
    return true;
}

bool loadRoom(Dungeon& dungeon, RoomEntry entry)
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if (pfme::runtime::nativeRoomsActive())
        return pfme::runtime::travelNativeRoom(dungeon,entry);
#endif
    if (dungeon.currentRoom >= dungeon.roomCount)
        return false;

    const uint8_t targetRoom = dungeon.currentRoom;
    const uint8_t previousRoom = dungeon.loadedRoom;
    const bool enteredRoom = previousRoom == NO_ROOM ||
        targetRoom != previousRoom;
    DungeonRoomRuntime& targetRuntime = dungeon.roomRuntime[targetRoom];

    // Validate an existing destination before disturbing the current room.
    if (targetRoom != previousRoom && targetRuntime.initialized &&
        !validatePersistentRoom(targetRuntime))
    {
        if (previousRoom < dungeon.roomCount)
            dungeon.currentRoom = previousRoom;
        return false;
    }

    if (previousRoom < dungeon.roomCount &&
        dungeon.entities == dungeon.activeDungeonEntities &&
        !persistActiveDungeonRoom(dungeon))
    {
        dungeon.currentRoom = previousRoom;
        return false;
    }

    // A same-room reload just created its first compact snapshot above.
    if (targetRuntime.initialized && !validatePersistentRoom(targetRuntime))
    {
        dungeon.currentRoom = previousRoom;
        return false;
    }

    clearAllElevationTraversal();
    clearMapEffects();
    clearActiveDungeonEntities(dungeon);
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.loadedRoom = NO_ROOM;

    DungeonRoom& room = dungeon.rooms[targetRoom];
    DungeonRoomRuntime& runtime = dungeon.roomRuntime[targetRoom];

    if (!runtime.initialized)
        initializeRoomEntities(dungeon, room, runtime);
    else if (!inflateRoomEntities(dungeon, runtime))
    {
        dungeon.entities = nullptr;
        dungeon.currentRoom = previousRoom;
        return false;
    }

    resetActiveRoomTurnState(dungeon);
    runtime.bellEnteredCount = 0;
    if (room.puzzleType == PUZZLE_NUMBER_TILES)
    {
        runtime.puzzle.number.crossingActive = false;
        runtime.puzzle.number.currentStep = 0;
        runtime.puzzle.number.previousDigit = room.numberPuzzle.seedA;
        runtime.puzzle.number.currentDigit = room.numberPuzzle.rule ==
            NUMBER_RULE_PREVIOUS_PLUS_CURRENT_MOD_10
                ? room.numberPuzzle.seedB : room.numberPuzzle.seedA;
    }

    uint8_t entryX = ROOM_WIDTH / 2;
    uint8_t entryY = ROOM_HEIGHT / 2;

    // Cardinal entries use the destination room's connection. The centered
    // values above remain only as a defensive fallback for corrupted data.
    getRoomEntryPosition(room, entry, entryX, entryY);

    // A surviving monster may have moved onto a doorway before the player
    // fled. Resume at the requested entrance when it is free, otherwise use
    // the nearest connected floor tile instead of overlapping an entity.
    if (room.map.tiles[entryY][entryX] != TILE_FLOOR || isTerrainGap(room, entryX, entryY) ||
        getEntityAt(
            dungeon.entities,
            dungeon.entityCount,
            entryX,
            entryY) != nullptr)
    {
        if (!findSafePlayerEntry(
                dungeon, room, entryX, entryY, entryX, entryY))
        {
            dungeon.entities = nullptr;
            dungeon.currentRoom = previousRoom;
            clearActiveDungeonEntities(dungeon);
            return false;
        }
    }

    Entity* playerEntity = attachDungeonPlayer(dungeon, runtime);

    if (playerEntity == nullptr)
    {
        dungeon.entities = nullptr;
        dungeon.currentRoom = previousRoom;
        clearActiveDungeonEntities(dungeon);
        return false;
    }

    playerEntity->x = entryX;
    playerEntity->y = entryY;
    fitFlightToRoom(*playerEntity, room.map);

    room.discovered = true;
    dungeon.loadedRoom = targetRoom;
    resetAwarenessTimer();
    if (enteredRoom && !isMultiplayerExplorationActive())
    {
        const char* instruction = getUnsolvedPuzzleEntryInstruction(room);
        if (instruction != nullptr) setGameMessage(instruction);
    }
    return true;
}

bool suspendDungeonRun(Dungeon& dungeon)
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive())return pfme::runtime::leaveNativeRoom(dungeon);
#endif
    if (!dungeon.runActive)
        return false;

    if (!persistActiveDungeonRoom(dungeon))
        return false;
    clearActiveDungeonEntities(dungeon);
    dungeon.entities = nullptr;
    dungeon.loadedRoom = NO_ROOM;
    return true;
}

void resetDungeonRun(Dungeon& dungeon)
{
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    // An ordinary participant cannot discard the shared adventure.
    if(pfme::runtime::nativeRoomsActive() && dungeon.runActive)return;
#endif
    clearAllElevationTraversal();
    dungeon.runActive = false;
    dungeon.mimicGenerated = false;
    dungeon.entities = nullptr;
    dungeon.entityCount = 0;
    dungeon.loadedRoom = NO_ROOM;
    dungeon.currentRoom = 0;
    dungeon.roomCount = 0;
    dungeon.bossRoom = NO_ROOM;
    dungeon.treasureRoom = NO_ROOM;
    dungeon.riddleRoom = NO_ROOM;
    dungeon.encounterTheme = ENCOUNTER_NONE;
    dungeon.encounterLevel = 1;
    dungeon.hasRubbleTheme = false;
    dungeon.finalEncounterCleared = false;
    dungeon.finalTreasureLooted = false;
    dungeon.completed = false;
    dungeon.merchantCreditedControllers = 0;

    clearActiveDungeonEntities(dungeon);

    for (uint8_t roomIndex = 0; roomIndex < MAX_ROOMS; roomIndex++)
    {
        DungeonRoomRuntime& runtime = dungeon.roomRuntime[roomIndex];
        runtime.persistentEntityCount = 0;
        runtime.initialized = false;
        runtime.persistenceReady = false;
        runtime.bellEnteredCount = 0;
        runtime.entityStorage.compact.bellVisual=BellVisualRuntime{};
        runtime.puzzle.number = NumberPuzzleRuntime{};

        for (uint8_t entityIndex = 0;
             entityIndex < MAX_ENTITIES;
             entityIndex++)
        {
            runtime.entityStorage.compact.persistentEntities[entityIndex] =
                PersistentEntity{};
            runtime.entityStorage.compact.transactionScratch[entityIndex] =
                PersistentEntity{};
        }

        dungeon.rooms[roomIndex].discovered = false;
        dungeon.rooms[roomIndex].completed = false;
        dungeon.rooms[roomIndex].npcSpawn = DungeonNPCSpawn{};
        dungeon.rooms[roomIndex].puzzleType = PUZZLE_NONE;
        dungeon.rooms[roomIndex].encounterTheme = ENCOUNTER_NONE;
        dungeon.rooms[roomIndex].puzzleBypassed = false;
        clearRoomElevation(dungeon.rooms[roomIndex].map);
        dungeon.rooms[roomIndex].secret = RoomSecret{};
        for (auto& gear : dungeon.rooms[roomIndex].terrainGear) gear = TerrainGear{};
        dungeon.rooms[roomIndex].bellPuzzle = BellPuzzleState{};
        dungeon.rooms[roomIndex].numberPuzzle = NumberTilePuzzleState{};
        dungeon.rooms[roomIndex].brazierPuzzle = BrazierPuzzleState{};
        for (uint8_t& collected : dungeon.rooms[roomIndex].searchedLoot)
            collected = 0;
        dungeon.rooms[roomIndex].north = NO_ROOM;
        dungeon.rooms[roomIndex].east = NO_ROOM;
        dungeon.rooms[roomIndex].south = NO_ROOM;
        dungeon.rooms[roomIndex].west = NO_ROOM;
        dungeon.rooms[roomIndex].dungeonX = NO_DUNGEON_COORDINATE;
        dungeon.rooms[roomIndex].dungeonY = NO_DUNGEON_COORDINATE;
        clearRoomConnections(dungeon.rooms[roomIndex]);
        for (TrapInstance& trap : dungeon.rooms[roomIndex].traps)
            trap = TrapInstance{};
        for (SuspicionInstance& suspicion :
             dungeon.rooms[roomIndex].suspicions)
        {
            suspicion = SuspicionInstance{};
        }
    }
}

void updateCurrentDungeonRoomCompletion(Dungeon& dungeon)
{
    if (!dungeon.runActive || dungeon.loadedRoom >= dungeon.roomCount)
        return;
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
    if(pfme::runtime::nativeRoomsActive() &&
       pfme::runtime::nativeAdminRoomCompletionSuppressed(dungeon.loadedRoom))
        return;
#endif

    updateRoomCompletion(dungeon, dungeon.loadedRoom);
}

bool isDungeonRunComplete(const Dungeon& dungeon)
{
    return dungeon.runActive && dungeon.finalEncounterCleared &&
           dungeon.finalTreasureLooted;
}

bool hasResumableDungeon(const Dungeon& dungeon)
{
    return dungeon.runActive && !dungeon.completed;
}

void markDungeonCompletedOnTownReturn(Dungeon& dungeon)
{
    if (isDungeonRunComplete(dungeon))
    {
        uint32_t participant = 1;
#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
        if (pfme::runtime::nativeRoomsActive())
            participant = uint32_t(1) << pfme::runtime::selectedController();
#endif
        if ((dungeon.merchantCreditedControllers & participant) == 0) {
            advanceMerchantDemandsAfterExpedition(player);
            dungeon.merchantCreditedControllers |= participant;
            persistMerchantDemandState();
        }
        dungeon.completed = true;
    }
}


#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
namespace pfme { namespace runtime {
namespace {
// One authoritative resident collection per room, not per player. Addresses
// remain stable across view selection. Only actual travel moves an actor.
struct ResidentRoom { Entity entities[MAX_ENTITIES]{};uint8_t count=0;bool ready=false;
    bool adminCompletionSuppressed=false; };
ResidentRoom partyResidentRooms[NATIVE_WORLD_CAPACITY][MAX_ROOMS];
#define residentRooms partyResidentRooms[nativeWorldIndex()]
struct ObserverEntity {
    bool revealed=false,visible=false,lineOfSight=false,known=false;
    uint8_t x=0,y=0;
};
ObserverEntity views[NATIVE_CONTROLLER_CAPACITY][MAX_ROOMS+1][MAX_ENTITIES];
PlayerID loadedObserver=INVALID_PLAYER_ID;
uint8_t observedRoom=NO_ROOM;
Entity* actors[NATIVE_CONTROLLER_CAPACITY]{};
uint8_t actorRooms[NATIVE_CONTROLLER_CAPACITY]{};
uint8_t partyAnchorRooms[NATIVE_WORLD_CAPACITY]{};
bool cohesionRejected[NATIVE_WORLD_CAPACITY]{};
void bindRoom(Dungeon& world,uint8_t index) {
    switchRoomFields(index);
    auto& room=residentRooms[index];
    world.currentRoom=world.loadedRoom=index;
    world.entities=room.entities;world.entityCount=room.count;
    loadedObserver=selectedController();observedRoom=index;
    if(isValidController(loadedObserver))for(unsigned i=0;i<room.count;++i) {
        auto& e=room.entities[i];const auto& v=views[loadedObserver][index][i];
        e.revealedToPlayer=v.revealed;e.visibleToPlayer=v.visible;
        e.playerHasLineOfSight=v.lineOfSight;e.hasLastKnownPosition=v.known;
        e.lastKnownX=v.x;e.lastKnownY=v.y;
    }
}
}
void resetNativeResidentRooms(){
    for(auto& room:residentRooms)room=ResidentRoom{};
    partyAnchorRooms[nativeWorldIndex()]=NO_ROOM;
    cohesionRejected[nativeWorldIndex()]=false;
    for(PlayerID id=0;id<NATIVE_CONTROLLER_CAPACITY;++id)if(nativeControllerWorld(id)==nativeWorldIndex())retireNativeObserver(id);
    invalidateNativeRoomView();
}
void invalidateNativeRoomView(){loadedObserver=INVALID_PLAYER_ID;observedRoom=NO_ROOM;}
void saveNativeRoomView(Dungeon& world) {
    if(isValidController(loadedObserver) && observedRoom==NATIVE_FOREST_ROOM){
        for(unsigned i=0;i<forestEntityCount;++i){const auto& e=forestEntities[i];auto& v=views[loadedObserver][NATIVE_FOREST_ROOM][i];v={e.revealedToPlayer,e.visibleToPlayer,e.playerHasLineOfSight,e.hasLastKnownPosition,e.lastKnownX,e.lastKnownY};}
        return;
    }
    if(!isValidController(loadedObserver) || observedRoom>=MAX_ROOMS ||
       world.entities!=residentRooms[observedRoom].entities)return;
    residentRooms[observedRoom].count=world.entityCount;
    for(unsigned i=0;i<world.entityCount;++i) {
        const auto& e=world.entities[i];auto& v=views[loadedObserver][observedRoom][i];
        v={e.revealedToPlayer,e.visibleToPlayer,e.playerHasLineOfSight,e.hasLastKnownPosition,e.lastKnownX,e.lastKnownY};
    }
}
uint8_t nativeEntityRoom(const Entity* entity) {
    for(unsigned i=0;i<forestEntityCount;++i)if(entity==&forestEntities[i])return NATIVE_FOREST_ROOM;
    for(uint8_t room=0;room<MAX_ROOMS;++room)if(residentRooms[room].ready)
        for(unsigned i=0;i<residentRooms[room].count;++i)
            if(entity==&residentRooms[room].entities[i])return room;
    return NO_ROOM;
}
bool hasLivingNativePlayers() {
    for(PlayerID id=0;id<NATIVE_CONTROLLER_CAPACITY;++id){auto* actor=nativeActor(id);if(actor && actor->active && actor->character.state==STATE_ALIVE && actor->character.health.currentHP>0)return true;}
    return false;
}
void retireNativeObserver(PlayerID id) {
    if(!isValidController(id))return;
    for(auto& room:views[id])for(auto& view:room)view=ObserverEntity{};
}
uint8_t nativeActorRoom(PlayerID id) {return nativeActor(id)?actorRooms[id]:NO_ROOM;}
PartyCohesionDecision nativeCohesionDecision(
    const Dungeon& world,PlayerID id,uint8_t destination){
    uint8_t partyRooms[PARTY_COHESION_MEMBER_CAPACITY];
    for(auto& room:partyRooms)room=NO_ROOM;
    uint8_t activeMask=0;
    for(PlayerID candidate=0;candidate<NATIVE_CONTROLLER_CAPACITY;++candidate){
        auto* actor=nativeActor(candidate);
        if(!actor || !actor->active || !nativePartyMemberConnected(candidate))continue;
        const PlayerID member=nativePartyPlayerID(candidate);
        if(!isValidPlayerID(member))continue;
        partyRooms[member]=actorRooms[candidate];
        activeMask|=static_cast<uint8_t>(1u<<member);
    }
    if(actors[id] && actorRooms[id]<world.roomCount)
        return evaluatePartyRoomTransition(
            world,partyRooms,activeMask,nativePartyPlayerID(id),destination,
            partyAnchorRooms[nativeWorldIndex()]);
    PartyCohesionDecision result{};result.allowed=true;
    result.currentAnchor=partyAnchorRooms[nativeWorldIndex()];
    result.nextAnchor=result.currentAnchor<world.roomCount
        ?result.currentAnchor:destination;
    return result;
}
bool allowNativeRoomTransition(Dungeon& world,uint8_t destination){
    const PlayerID id=selectedController();
    if(!isValidController(id)||destination>=world.roomCount)return false;
    const PartyCohesionDecision cohesion=nativeCohesionDecision(
        world,id,destination);
    partyAnchorRooms[nativeWorldIndex()]=cohesion.currentAnchor;
    if(cohesion.allowed)return true;
    setGameMessage(PARTY_COHESION_REJECTION_MESSAGE);return false;
}
bool consumeNativeCohesionRejection(){
    const bool rejected=cohesionRejected[nativeWorldIndex()];
    cohesionRejected[nativeWorldIndex()]=false;
    return rejected;
}
void adoptNativeForestActor(PlayerID id,Entity* entity){actors[id]=entity;actorRooms[id]=NATIVE_FOREST_ROOM;}
bool leaveNativeRoom(Dungeon& world, bool emergency) {
    auto id=selectedController();if(!isValidController(id)||!actors[id]||(combat.active&&!emergency))return false;
    saveNativeRoomView(world);player=actors[id]->character;actors[id]->active=false;actors[id]=nullptr;
    closeInventoryMenu();clearInteractionEntityReferences();closeMenu();
    world.entities=nullptr;world.entityCount=0;world.loadedRoom=NO_ROOM;return true;
}
Entity* nativeActor(PlayerID id) { return isValidController(id) && nativeControllerWorld(id)==nativeWorldIndex()?actors[id]:nullptr; }
bool bindNativeWorldRoom(Dungeon& world,uint8_t room) {
    if(room>=MAX_ROOMS || !residentRooms[room].ready)return false;
    saveNativeRoomView(world);bindRoom(world,room);return true;
}
void bindNativeRoom(Dungeon& world,PlayerID id) {
    if (nativeActor(id) && actorRooms[id]<MAX_ROOMS) bindRoom(world,actorRooms[id]);
    else if(nativeActor(id) && actorRooms[id]==NATIVE_FOREST_ROOM){
        switchRoomFields(MAX_ROOMS);world.entities=nullptr;world.entityCount=0;world.loadedRoom=NO_ROOM;
        loadedObserver=id;observedRoom=NATIVE_FOREST_ROOM;
        for(unsigned i=0;i<forestEntityCount;++i){auto& e=forestEntities[i];const auto& v=views[id][NATIVE_FOREST_ROOM][i];e.revealedToPlayer=v.revealed;e.visibleToPlayer=v.visible;e.playerHasLineOfSight=v.lineOfSight;e.hasLastKnownPosition=v.known;e.lastKnownX=v.x;e.lastKnownY=v.y;}
    }
    else { world.entities=nullptr;world.entityCount=0;world.loadedRoom=NO_ROOM; }
}
const Entity* nativeAdminRoomEntities(uint8_t room,uint8_t& count) {
    count=0;
    if(room>=MAX_ROOMS||!residentRooms[room].ready)return nullptr;
    count=residentRooms[room].count;
    return residentRooms[room].entities;
}
bool nativeAdminRoomCompletionSuppressed(uint8_t room){
    return room<MAX_ROOMS&&residentRooms[room].ready&&
        residentRooms[room].adminCompletionSuppressed;
}
namespace {
bool adminTileFree(const Dungeon& world,uint8_t room,const Entity* except,
                   uint8_t x,uint8_t y,uint8_t width=1,uint8_t height=1) {
    if(room>=world.roomCount||!residentRooms[room].ready||
       x+width>ROOM_WIDTH||y+height>ROOM_HEIGHT)return false;
    const auto& map=world.rooms[room];const auto& occupants=residentRooms[room];
    for(unsigned dy=0;dy<height;++dy)for(unsigned dx=0;dx<width;++dx){
        const int tx=x+dx,ty=y+dy;
        const TileType tile=map.map.tiles[ty][tx];
        if((tile!=TILE_FLOOR&&tile!=TILE_RUBBLE&&tile!=TILE_BARREL_DEBRIS)||
           isHealingFountainTile(map,tx,ty)||getTrapAt(map,tx,ty)||
           getDungeonFurnitureAt(map,tx,ty))return false;
        for(unsigned i=0;i<occupants.count;++i){const Entity& occupant=occupants.entities[i];
            if(&occupant!=except&&occupant.active&&entityOccupiesTile(occupant,tx,ty))return false;
        }
    }
    return true;
}
}
bool nativeAdminMovePlayer(Dungeon& world,PlayerID id,uint8_t fromRoom,uint8_t fromX,uint8_t fromY,
                           uint8_t room,uint8_t x,uint8_t y,std::string& error){
    if(combat.active){error="CombatBusy";return false;}
    Entity* actor=nativeActor(id);
    if(!actor||actor->type!=ENTITY_PLAYER||actorRooms[id]>=world.roomCount||
       !world.runActive){error="CharacterUnavailable";return false;}
    if(actorRooms[id]!=fromRoom||actor->x!=fromX||actor->y!=fromY){error="StaleEntity";return false;}
    if(!adminTileFree(world,room,room==actorRooms[id]?actor:nullptr,x,y)){
        error="BlockedTileOrRoom";return false;
    }
    const auto cohesion=nativeCohesionDecision(world,id,room);
    if(!cohesion.allowed){error="PartyRoomConflict";return false;}
    const uint8_t oldRoom=actorRooms[id];const uint8_t oldX=actor->x,oldY=actor->y;
    if(room!=oldRoom){
        auto& destination=residentRooms[room];
        Entity* slot=findFreeEntity(destination.entities,destination.count);
        if(!slot){if(destination.count>=MAX_ENTITIES){error="RoomFull";return false;}
            slot=&destination.entities[destination.count++];}
        saveNativeRoomView(world);
        *slot=*actor;actor->active=false;slot->x=x;slot->y=y;
        actors[id]=slot;actorRooms[id]=room;
        partyAnchorRooms[nativeWorldIndex()]=cohesion.nextAnchor;
        bindRoom(world,room);world.rooms[room].discovered=true;
        closeInventoryMenu();clearInteractionEntityReferences();closeMenu();
        resetAwarenessTimer();
    }else{actor->x=x;actor->y=y;}
    markTileDirty(oldX,oldY);markTileDirty(x,y);
    return true;
}
bool nativeAdminMoveMonster(Dungeon& world,uint8_t room,uint8_t index,MonsterID expected,
                            uint8_t fromX,uint8_t fromY,uint8_t x,uint8_t y,std::string& error){
    if(combat.active){error="CombatBusy";return false;}
    if(room>=world.roomCount||!residentRooms[room].ready||index>=residentRooms[room].count){
        error="RoomUnavailable";return false;}
    Entity& monster=residentRooms[room].entities[index];
    if(!monster.active||monster.type!=ENTITY_MONSTER||monster.monsterID!=expected||
       monster.x!=fromX||monster.y!=fromY){error="StaleEntity";return false;}
    if(!adminTileFree(world,room,&monster,x,y,getEntityTileWidth(monster),getEntityTileHeight(monster))){
        error="BlockedTileOrRoom";return false;}
    markTileDirty(monster.x,monster.y);monster.x=x;monster.y=y;markTileDirty(x,y);
    return true;
}
bool nativeAdminPlaceItem(Dungeon& world,uint8_t room,uint8_t x,uint8_t y,
                          ItemID item,uint8_t quantity,uint8_t& index,std::string& error){
    if(combat.active){error="CombatBusy";return false;}
    const Item* definition=getItem(item);
    if(!definition||item==ITEM_NONE||!isValidItemInstance(makeItemInstance(item))||
       quantity==0||(quantity>1&&!definition->stackable)){error="InvalidItem";return false;}
    if(!adminTileFree(world,room,nullptr,x,y)){error="BlockedTileOrRoom";return false;}
    auto& destination=residentRooms[room];
    Entity* drop=spawnEntity(destination.entities,destination.count,ENTITY_LOOT,x,y);
    if(!drop){error="RoomFull";return false;}
    drop->loot.generated=true;drop->loot.itemCount=1;
    drop->loot.slots[0]={makeItemInstance(item),quantity};drop->adminPlaced=true;
    index=static_cast<uint8_t>(drop-destination.entities);
    if(world.loadedRoom==room)world.entityCount=destination.count;
    markTileDirty(x,y);return true;
}
bool nativeAdminRemoveItem(Dungeon& world,uint8_t room,uint8_t index,ItemID expected,
                           uint8_t x,uint8_t y,std::string& error){
    if(combat.active){error="CombatBusy";return false;}
    if(room>=world.roomCount||!residentRooms[room].ready||index>=residentRooms[room].count){
        error="RoomUnavailable";return false;}
    Entity& drop=residentRooms[room].entities[index];
    const InventorySlot* slot=getDroppedWorldItem(drop);
    if(!drop.adminPlaced||!slot||slot->item.itemID!=expected||drop.x!=x||drop.y!=y){
        error="StaleEntity";return false;}
    drop=Entity{};markTileDirty(x,y);return true;
}
bool nativeAdminSpawnMonsters(Dungeon& world,uint8_t room,uint8_t x,uint8_t y,
    MonsterID id,MonsterVariant variant,uint8_t quantity,bool join,
    std::vector<Entity*>& created,std::string& error){
    created.clear();
    if(room>=world.roomCount||!residentRooms[room].ready||!world.runActive){
        error="RoomUnavailable";return false;
    }
    if(world.rooms[room].type==ROOM_ENTRANCE){error="SafeEntrance";return false;}
    if((combat.active&&!join)||(!combat.active&&join)){
        error="EncounterStateChanged";return false;
    }
    if(join&&(!adminCombatRosterChangeSafe()||
        combat.combatantCount+quantity>MAX_COMBATANTS)){
        error="ResolutionPending";return false;
    }
    const Monster* definition=getMonster(id);
    if(quantity<1||quantity>5||!definition||definition->hitDice==0||
       !monsterVariantEligible(id,variant,world.encounterLevel)){
        error="InvalidMonsterOrVariant";return false;
    }
    Entity prototype{};
    if(!initializeMonsterDefinitionState(prototype,id,variant)){
        error="InvalidMonsterOrVariant";return false;
    }
    const uint8_t width=getEntityTileWidth(prototype);
    const uint8_t height=getEntityTileHeight(prototype);
    if(!adminTileFree(world,room,nullptr,x,y,width,height)){
        error="BlockedTileOrRoom";return false;
    }
    auto& destination=residentRooms[room];
    unsigned capacity=MAX_ENTITIES-destination.count;
    for(unsigned i=0;i<destination.count;++i){
        const Entity& existing=destination.entities[i];
        if(!existing.active&&!(existing.type==ENTITY_CHEST&&existing.mimicGuarded)&&
           !isCombatParticipant(existing))++capacity;
    }
    if(capacity<quantity){error="RoomFull";return false;}
    struct Position{uint8_t x,y;};Position planned[5]{};
    for(uint8_t n=0;n<quantity;++n){
        bool found=false;
        for(unsigned radius=0;radius<=6&&!found;++radius)
            for(unsigned ty=0;ty<ROOM_HEIGHT&&!found;++ty)
                for(unsigned tx=0;tx<ROOM_WIDTH;++tx){
                    const unsigned distance=(tx>x?tx-x:x-tx)+(ty>y?ty-y:y-ty);
                    if(distance!=radius||!adminTileFree(world,room,nullptr,
                        static_cast<uint8_t>(tx),static_cast<uint8_t>(ty),width,height))continue;
                    bool overlaps=false;
                    for(uint8_t p=0;p<n;++p)
                        if(tx<planned[p].x+width&&planned[p].x<tx+width&&
                           ty<planned[p].y+height&&planned[p].y<ty+height){overlaps=true;break;}
                    if(overlaps)continue;
                    planned[n]={static_cast<uint8_t>(tx),static_cast<uint8_t>(ty)};
                    found=true;break;
                }
        if(!found){error="NoSpawnTiles";return false;}
    }
    for(uint8_t n=0;n<quantity;++n){
        Entity* monster=spawnMonster(destination.entities,destination.count,id,
            planned[n].x,planned[n].y,variant);
        if(!monster){
            for(Entity* rolledBack:created)removeEntity(*rolledBack);
            created.clear();error="SpawnFailed";return false;
        }
        monster->adminSpawned=true;
        monster->awareOfPlayer=join;
        created.push_back(monster);
    }
    if(join)for(Entity* monster:created)addCombatReinforcement(*monster);
    destination.adminCompletionSuppressed=false;
    if(world.entities==destination.entities)world.entityCount=destination.count;
    if(world.loadedRoom==room)for(Entity* monster:created)
        markTileDirty(monster->x,monster->y);
    error.clear();return true;
}
bool nativeAdminRemoveMonster(Dungeon& world,uint8_t room,uint8_t index,
    uint32_t serial,std::string& error){
    if(room>=world.roomCount||!residentRooms[room].ready||
       index>=residentRooms[room].count){error="RoomUnavailable";return false;}
    Entity& monster=residentRooms[room].entities[index];
    if(!monster.active||monster.type!=ENTITY_MONSTER||serial==0||
       monster.adminEntitySerial!=serial){error="StaleEntity";return false;}
    const bool guardedMimic=monster.monsterID==MONSTER_MIMIC;
    const uint8_t oldX=monster.x,oldY=monster.y;
    if(combat.active){
        if(!adminCombatRosterChangeSafe()){error="ResolutionPending";return false;}
        if(!isCombatParticipant(monster)){error="EncounterStateChanged";return false;}
        if(!adminRemoveCombatMonster(monster)){error="ResolutionPending";return false;}
    }else{
        releaseAberrationGrabsFrom(monster);
        if(monster.monsterID==MONSTER_ABOLETH||
           monster.monsterID==MONSTER_ANCIENT_ABOLETH)
            clearAbolethIllusions(monster);
        removeEntity(monster);
    }
    if(guardedMimic){
        auto& occupants=residentRooms[room];
        for(unsigned i=0;i<occupants.count;++i){
            Entity& chest=occupants.entities[i];
            if(chest.type!=ENTITY_CHEST||!chest.mimicGuarded||
               chest.x!=oldX||chest.y!=oldY)continue;
            // Restore the original unopened reward chest. Administrative
            // removal itself generates no treasure or Mimic corpse loot.
            chest.mimicGuarded=false;chest.mimicDisguised=false;
            chest.active=true;chest.opened=false;chest.sprite=chestclosed;
            if(world.loadedRoom==room)markTileDirty(chest.x,chest.y);
            break;
        }
    }
    bool hasLivingMonster=false;
    for(unsigned i=0;i<residentRooms[room].count;++i){
        const Entity& candidate=residentRooms[room].entities[i];
        if(candidate.active&&candidate.type==ENTITY_MONSTER&&
           candidate.character.state==STATE_ALIVE&&
           candidate.character.health.currentHP>0){hasLivingMonster=true;break;}
    }
    if(!hasLivingMonster)residentRooms[room].adminCompletionSuppressed=true;
    if(world.loadedRoom==room)markTileDirty(monster.x,monster.y);
    error.clear();return true;
}
bool travelNativeRoom(Dungeon& world,RoomEntry entry) {
    const auto id=selectedController();const auto destination=world.currentRoom;
    if (!isValidController(id) || destination>=world.roomCount)return false;
    cohesionRejected[nativeWorldIndex()]=false;
    const PartyCohesionDecision cohesion=nativeCohesionDecision(
        world,id,destination);
    partyAnchorRooms[nativeWorldIndex()]=cohesion.currentAnchor;
    if(!cohesion.allowed){
        world.currentRoom=actorRooms[id];
        cohesionRejected[nativeWorldIndex()]=true;
        setGameMessage(PARTY_COHESION_REJECTION_MESSAGE);
        return false;
    }
    if(combat.active && (!combat.waitingForPlayer || getCurrentCombatant()!=actors[id] ||
                        actors[id]->turn.movementRemaining==0))return false;
    saveNativeRoomView(world);
    auto* previous=actors[id];
    const bool enteredRoom=previous==nullptr || actorRooms[id]!=destination;
    if (enteredRoom) clearAllElevationTraversal();
    auto& target=residentRooms[destination];
    const bool initializing=!target.ready;
    if (!target.ready) {
        // Reuse the original spawn rules exactly once. No pointers to this
        // temporary spawn workspace escape before the resident copy is made.
        world.entities=world.activeDungeonEntities;
        initializeRoomEntities(world,world.rooms[destination],world.roomRuntime[destination]);
        target.count=world.entityCount;
        for(unsigned i=0;i<target.count;++i){
            target.entities[i]=world.activeDungeonEntities[i];
            if(target.entities[i].active)ensureNativeMonsterSerial(target.entities[i]);
        }
        target.ready=true;
        auto& runtime=world.roomRuntime[destination];
        if(world.rooms[destination].puzzleType==PUZZLE_NUMBER_TILES) {
            const auto& puzzle=world.rooms[destination].numberPuzzle;
            runtime.puzzle.number.previousDigit=puzzle.seedA;
            runtime.puzzle.number.currentDigit=puzzle.rule==NUMBER_RULE_PREVIOUS_PLUS_CURRENT_MOD_10?puzzle.seedB:puzzle.seedA;
        }
    }
    bindRoom(world,destination);
    uint8_t x=ROOM_WIDTH/2,y=ROOM_HEIGHT/2;
    getRoomEntryPosition(world.rooms[destination],entry,x,y);
    if (world.rooms[destination].map.tiles[y][x]!=TILE_FLOOR ||
        isTerrainGap(world.rooms[destination],x,y) ||
        getEntityAt(world.entities,world.entityCount,x,y)!=nullptr) {
        if(!findSafePlayerEntry(world,world.rooms[destination],x,y,x,y)) {
            bindNativeRoom(world,id);return false;
        }
    }
    Entity* targetActor=nullptr;
    for(unsigned i=0;i<target.count;++i)if(!target.entities[i].active) {targetActor=&target.entities[i];break;}
    if (!targetActor && target.count<MAX_ENTITIES)targetActor=&target.entities[target.count++];
    if (!targetActor) {bindNativeRoom(world,id);return false;}
    Entity value=previous?*previous:Entity{};
    if(!previous)value.character=player;
    value.type=ENTITY_PLAYER;value.active=true;value.nativeControllerID=id;value.ownerPlayerID=nativePartyPlayerID(id);
    value.sprite=getPlayerSprite(value.character.characterClass);value.x=x;value.y=y;
    fitFlightToRoom(value, world.rooms[destination].map);
    // Commit the move only after destination/capacity checks have succeeded.
    if(previous)previous->active=false;
    *targetActor=value;actors[id]=targetActor;actorRooms[id]=destination;
    partyAnchorRooms[nativeWorldIndex()]=cohesion.nextAnchor;
    if(combat.active && previous) {
        // Actual travel is a bounded transaction. Resident monster addresses
        // never change; retarget every combat pointer to this moved actor.
        for(unsigned i=0;i<combat.combatantCount;++i)
            if(combat.initiativeOrder[i]==previous)combat.initiativeOrder[i]=targetActor;
        for(Entity** reference:{&combat.pendingAttackTarget,&combat.abilityCaster,
                                &combat.attackingMonster,&combat.monsterAttackTarget})
            if(*reference==previous)*reference=targetActor;
        --targetActor->turn.movementRemaining;
        targetActor->turn.moveActionUsed=true;
    }
    closeInventoryMenu();clearInteractionEntityReferences();closeMenu();
    world.entityCount=target.count;world.rooms[destination].discovered=true;
    player=value.character;if(initializing)resetAwarenessTimer();
    const char* instruction = enteredRoom
        ? getUnsolvedPuzzleEntryInstruction(world.rooms[destination])
        : nullptr;
    if(instruction != nullptr)setGameMessage(instruction);
    return true;
}
}}
#endif
