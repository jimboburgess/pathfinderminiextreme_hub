#ifndef PATHFINDERMINIEXTREME_025_PUZZLEROOM_H
#define PATHFINDERMINIEXTREME_025_PUZZLEROOM_H

#include <stdint.h>

#include "dungeon/dungeon.h"

constexpr uint8_t BELL_PUZZLE_WEIGHT = 34;
constexpr uint8_t NUMBER_TILE_PUZZLE_WEIGHT = 33;
constexpr uint8_t BRAZIER_PUZZLE_WEIGHT = 33;
constexpr uint8_t ROTATING_PUZZLE_TYPE_COUNT = 3;
constexpr uint8_t PUZZLE_GENERATION_ROLL_COUNT = 128;

enum PuzzleGenerationFailureReason : uint8_t
{
    PUZZLE_GENERATION_FAILURE_NONE,
    PUZZLE_GENERATION_FAILURE_INVALID_REQUEST,
    PUZZLE_GENERATION_FAILURE_NUMBER_LAYOUT_INELIGIBLE,
    PUZZLE_GENERATION_FAILURE_CONFIGURATION_REJECTED,
    PUZZLE_GENERATION_FAILURE_ALL_TYPES_REJECTED
};

struct PuzzleRoomGenerationReport
{
    DungeonPuzzleType preferredType = PUZZLE_NONE;
    DungeonPuzzleType selectedType = PUZZLE_NONE;
    uint8_t attemptCount = 0;
    uint8_t doorwayMask = 0;
    PuzzleGenerationFailureReason failureReason =
        PUZZLE_GENERATION_FAILURE_NONE;
    bool numberTileEligible = false;
    bool usedFallback = false;
};

RoomType selectMiddleRoomTypeFromRoll(uint8_t roll);
DungeonPuzzleType selectRandomPuzzleType(uint8_t roll);
DungeonPuzzleType selectRandomPuzzleType(
    uint8_t roll, uint8_t excludedTypeMask);
bool isRotatingDungeonPuzzleType(DungeonPuzzleType puzzleType);
constexpr uint8_t dungeonPuzzleTypeMask(DungeonPuzzleType puzzleType)
{
    return static_cast<uint8_t>(1u << static_cast<uint8_t>(puzzleType));
}

// Clears all mutually exclusive puzzle blueprints while preserving geometry.
void resetDungeonPuzzleBlueprints(DungeonRoom& room);

// Configures exactly one requested reusable puzzle. Failure is transactional.
bool configureSelectedPuzzleRoom(
    DungeonRoom& room,
    DungeonPuzzleType puzzleType,
    Direction lockedExitDirection,
    uint8_t level,
    const uint8_t* rolls,
    uint8_t rollCount);

// Tries the weighted selection first, then each other registered type once.
// If every configurator rejects the geometry, leaves a safe empty room.
bool configureRotatingPuzzleRoom(
    DungeonRoom& room,
    DungeonPuzzleType preferredType,
    Direction lockedExitDirection,
    uint8_t level,
    const uint8_t* rolls,
    uint8_t rollCount,
    uint8_t avoidedTypeMask = 0,
    PuzzleRoomGenerationReport* report = nullptr);

bool isDungeonPuzzleComplete(const DungeonRoom& room);
const char* getUnsolvedPuzzleEntryInstruction(const DungeonRoom& room);

#endif
