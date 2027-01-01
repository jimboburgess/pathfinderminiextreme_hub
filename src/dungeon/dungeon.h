//
// Created by james on 7/12/2026.
//

#ifndef PATHFINDERMINIEXTREME_025_DUNGEON_H
#define PATHFINDERMINIEXTREME_025_DUNGEON_H

#include <Arduino.h>
#include "../characters/characters.h"
#include "../data/game.h"
#include "dungeon/dungeontopology.h"
#include "graphics/tiles.h"
#include "../data/entities.h"
#include "traps.h"
#include "fountain.h"
#include "furniture.h"
#include "bellpuzzle.h"
#include "numbertilepuzzle.h"
#include "brazierpuzzle.h"
#include "entitypersistence.h"
#include "dungeonthemes.h"
#include "dungeon/elevationgen.h"
#include "dungeon/secrets.h"
#include "dungeon/terraingear.h"

constexpr uint8_t ROOM_WIDTH = 15;
constexpr uint8_t ROOM_HEIGHT = 14;
constexpr uint8_t TILE_SIZE = 16;
constexpr uint16_t DUNGEON_PIXEL_WIDTH = ROOM_WIDTH * TILE_SIZE;
constexpr uint16_t DUNGEON_PIXEL_HEIGHT = ROOM_HEIGHT * TILE_SIZE;

//==================================================
// Rooms
//==================================================
enum RoomShape : uint8_t {
    SHAPE_SQUARE,
    SHAPE_CROSS,
    SHAPE_CIRCLE,
    SHAPE_SMALL_RECTANGLE,
    SHAPE_L,
    SHAPE_WINDING_CORRIDOR,
    SHAPE_CAVE,
    SHAPE_ENTRANCE
  };

enum RoomEntry {
    ENTRY_START,
    ENTRY_NORTH,
    ENTRY_EAST,
    ENTRY_SOUTH,
    ENTRY_WEST
  };

//==================================================
// Dungeon
//==================================================

struct RoomMap {
    TileType tiles[ROOM_HEIGHT][ROOM_WIDTH];
    // Independent of tile IDs: bits 0-2 height (0..4), 3-5 transition,
    // 6-7 uphill cardinal direction. Zero is ordinary ground-level terrain.
    uint8_t elevation[ROOM_HEIGHT][ROOM_WIDTH] = {};
    // Absolute ceiling above the room's level-zero datum, in 5-foot cells.
    // Existing rooms default to 30 feet; configured rooms may lower it.
    uint8_t ceilingLevel = 6;
    ElevationSurface slopeSurface = ELEVATION_STEEP_ROCK;
};

constexpr uint8_t MAX_ROOM_CONNECTIONS = 4;
constexpr uint8_t ROOM_CONNECTION_MIN = 2;
constexpr uint8_t ROOM_HORIZONTAL_CONNECTION_MAX = ROOM_WIDTH - 3;
constexpr uint8_t ROOM_VERTICAL_CONNECTION_MAX = ROOM_HEIGHT - 3;

static_assert(
    ROOM_CONNECTION_MIN <= ROOM_HORIZONTAL_CONNECTION_MAX &&
    ROOM_CONNECTION_MIN <= ROOM_VERTICAL_CONNECTION_MAX,
    "Dungeon room dimensions are too small for safe room connections");

struct RoomConnection
{
    Direction direction;
    uint8_t x;
    uint8_t y;
};

struct DungeonRoom {
    RoomType type;
    DungeonPuzzleType puzzleType = PUZZLE_NONE;
    EncounterTheme encounterTheme = ENCOUNTER_NONE;
    RoomShape shape;


    bool discovered : 1;
    bool completed : 1;
    bool puzzleBypassed : 1; // Explicit passage bypass; physical puzzle remains unchanged.

    uint8_t north = NO_ROOM;
    uint8_t south = NO_ROOM;
    uint8_t east = NO_ROOM;
    uint8_t west = NO_ROOM;

    // Logical graph coordinates. These locate rooms relative to one another;
    // they are intentionally independent from the room's 15x14 tile map.
    int8_t dungeonX = NO_DUNGEON_COORDINATE;
    int8_t dungeonY = NO_DUNGEON_COORDINATE;

    RoomConnection connections[MAX_ROOM_CONNECTIONS] = {};
    uint8_t connectionCount = 0;

    RoomMap map;
    // Physical mechanisms and environmental clues are deliberately separate:
    // a clue can be a warning for a trap or harmless dungeon dressing.
    TrapInstance traps[MAX_TRAPS_PER_ROOM] = {};
    SuspicionInstance suspicions[MAX_SUSPICIONS_PER_ROOM] = {};
    DungeonFurnitureInstance furniture[MAX_FURNITURE_PER_ROOM] = {};
    TerrainGear terrainGear[MAX_TERRAIN_GEAR] = {};
    RoomSecret secret;
    // One collected flag per tile. Contents are derived once from immutable
    // dungeon geometry and need no per-tile ItemInstance allocation.
    uint8_t searchedLoot[(ROOM_WIDTH * ROOM_HEIGHT + 7) / 8] = {};
    HealingFountain fountain;
    DungeonNPCSpawn npcSpawn;
    BellPuzzleState bellPuzzle;
    NumberTilePuzzleState numberPuzzle;
    BrazierPuzzleState brazierPuzzle;
};


constexpr uint8_t FIRST_MIDDLE_ROOM_INDEX = 1;
constexpr uint8_t MIDDLE_ROOM_COUNT = 3;
constexpr uint8_t DUNGEON_RUBBLE_THEME_CHANCE_PERCENT = 70;
constexpr uint8_t OPTIONAL_RUBBLE_ROOM_CHANCE_PERCENT = 60;
constexpr uint8_t MAX_COMBATANTS = 16;

struct CompactDungeonRoomEntityStorage
{
    PersistentEntity persistentEntities[MAX_ENTITIES];
    // Stage 2 keeps transaction scratch inside the memory formerly reserved
    // by the room's full Entity array. Stage 3 can replace this with one shared
    // scratch buffer when the legacy compatibility member is removed.
    PersistentEntity transactionScratch[MAX_ENTITIES];
    // Use the existing legacy-union slack, never add another ESP32 allocation.
    BellVisualRuntime bellVisual;
};

struct DungeonRoomEntityStorage
{
    // Runtime persistence uses compact storage exclusively. Removing the
    // inactive legacy member saves 832 bytes per room on ESP32.
    CompactDungeonRoomEntityStorage compact{};
};

static_assert(sizeof(CompactDungeonRoomEntityStorage) <=
              sizeof(Entity) * MAX_ENTITIES,
              "Stage 2 compact and transaction storage must fit legacy room storage");

// Room-owned occupants are compact while inactive. Full Entity objects exist
// only in Dungeon::activeDungeonEntities for the currently loaded room.
struct NumberPuzzleRuntime
{
    bool crossingActive = false;
    uint8_t currentStep = 0;
    uint8_t previousDigit = 0;
    uint8_t currentDigit = 0;
};

struct RiddleDoorRuntime
{
    uint16_t openingStartedAt = 0;
    uint8_t state = 0;
};

union DungeonPuzzleRuntime
{
    NumberPuzzleRuntime number;
    RiddleDoorRuntime riddleDoor;

    constexpr DungeonPuzzleRuntime() : number{} {}
};

struct DungeonRoomRuntime
{
    DungeonRoomEntityStorage entityStorage;
    uint8_t persistentEntityCount = 0;
    bool initialized = false;
    bool persistenceReady = false;
    // Only the currently matched prefix is retained; wrong input resets it.
    uint8_t bellEnteredCount = 0;
    // Puzzle types are mutually exclusive per room, so their transient state
    // shares four bytes instead of reserving memory for every puzzle system.
    DungeonPuzzleRuntime puzzle;
};

struct Dungeon {
    DungeonRoom rooms[MAX_ROOMS];
    DungeonRoomRuntime roomRuntime[MAX_ROOMS];

    // The only full dungeon Entity collection used by active gameplay.
    Entity activeDungeonEntities[MAX_ENTITIES];

    // Compatibility view used throughout combat/rendering/movement. It points
    // to activeDungeonEntities whenever a dungeon room is loaded.
    Entity* entities = nullptr;
    uint8_t roomCount = 0;
    uint8_t currentRoom = 0;
    uint8_t bossRoom = NO_ROOM;
    uint8_t treasureRoom = NO_ROOM;
    uint8_t riddleRoom = NO_ROOM;
    uint8_t entityCount = 0;
    uint8_t loadedRoom = NO_ROOM;
    bool runActive = false;
    bool mimicGenerated = false;
    // Rolled once per new run and copied to every combat, ambush, and boss
    // room. This is separate from the loot system's DungeonTheme.
    EncounterTheme encounterTheme = ENCOUNTER_NONE;
    // The generating player's level is the existing dungeon difficulty input.
    // Capture it once so later rooms keep the same encounter eligibility.
    uint8_t encounterLevel = 1;
    // Rolled once when a new dungeon is generated. Room terrain itself stores
    // the selected room/patch layout for the lifetime of the run.
    bool hasRubbleTheme = false;
    bool finalEncounterCleared = false;
    bool finalTreasureLooted = false;
    bool completed = false;
    // One completed-expedition credit per participating character in this run.
    uint32_t merchantCreditedControllers = 0;
    };

struct DungeonRubblePlan
{
    bool enabled = false;
    bool middleRooms[MIDDLE_ROOM_COUNT] = {};
};

struct DungeonPuzzleGenerationStatistics
{
    struct Diagnostic
    {
        uint8_t roomIndex = NO_ROOM;
        DungeonPuzzleType initiallySelectedType = PUZZLE_NONE;
        DungeonPuzzleType plannedType = PUZZLE_NONE;
        DungeonPuzzleType generatedType = PUZZLE_NONE;
        uint8_t doorwayMask = 0;
        uint8_t failureReason = 0;
        bool numberTileEligible = false;
        bool usedFallback = false;
    };

    uint8_t requestedRooms = 0;
    uint8_t configuredRooms = 0;
    uint8_t failedRooms = 0;
    uint8_t fallbackSelections = 0;
    uint8_t relocatedNumberRooms = 0;
    uint8_t geometryReservedNumberRooms = 0;
    uint8_t diagnosticCount = 0;
    uint8_t preferredSelections[5] = {};
    Diagnostic diagnostics[MAX_ROOMS] = {};
};

extern Dungeon dungeon;

const char* roomTypeName(RoomType type);
EncounterTheme encounterThemeForRoom(
    RoomType roomType,
    EncounterTheme dungeonTheme);
const char* dungeonEntranceMessage(EncounterTheme theme);
DungeonRubblePlan createDungeonRubblePlan(
    uint8_t themeRoll,
    uint8_t guaranteedMiddleRoomRoll,
    uint8_t optionalRoomChanceRoll,
    uint8_t optionalMiddleRoomRoll);
void enterDungeon();
void generateDungeon(
    Dungeon& dungeon,
    DungeonPuzzleGenerationStatistics* puzzleStatistics = nullptr,
    ElevationGenerationStatistics* elevationStatistics = nullptr);
void generateRoom(DungeonRoom& room, uint8_t encounterLevel);
bool loadRoom(Dungeon& dungeon, RoomEntry entry);
bool persistActiveDungeonRoom(Dungeon& dungeon);
bool suspendDungeonRun(Dungeon& dungeon);
void resetDungeonRun(Dungeon& dungeon);
void updateCurrentDungeonRoomCompletion(Dungeon& dungeon);
bool isDungeonRunComplete(const Dungeon& dungeon);
bool hasResumableDungeon(const Dungeon& dungeon);
void markDungeonCompletedOnTownReturn(Dungeon& dungeon);

#endif //PATHFINDERMINIEXTREME_025_DUNGEON_H
