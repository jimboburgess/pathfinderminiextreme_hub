#include "dungeon/puzzleroom.h"

#include "dungeon/bellpuzzle.h"
#include "dungeon/brazierpuzzle.h"
#include "dungeon/numbertilepuzzle.h"
#include "dungeon/npcs.h"
#include "dungeon/puzzleinstructions.h"

namespace
{
struct RotatingPuzzleRegistration
{
    DungeonPuzzleType type;
    uint8_t weight;
};

constexpr RotatingPuzzleRegistration ROTATING_PUZZLES[] =
{
    {PUZZLE_BELLS, BELL_PUZZLE_WEIGHT},
    {PUZZLE_NUMBER_TILES, NUMBER_TILE_PUZZLE_WEIGHT},
    {PUZZLE_BRAZIERS, BRAZIER_PUZZLE_WEIGHT}
};

static_assert(sizeof(ROTATING_PUZZLES) / sizeof(ROTATING_PUZZLES[0]) ==
              ROTATING_PUZZLE_TYPE_COUNT,
              "Rotating puzzle registry count is stale");
static_assert(BELL_PUZZLE_WEIGHT + NUMBER_TILE_PUZZLE_WEIGHT +
              BRAZIER_PUZZLE_WEIGHT == 100,
              "Rotating puzzle weights must total 100 percent");

uint8_t findPuzzleRegistration(DungeonPuzzleType puzzleType)
{
    for (uint8_t index = 0; index < ROTATING_PUZZLE_TYPE_COUNT; ++index)
        if (ROTATING_PUZZLES[index].type == puzzleType) return index;
    return ROTATING_PUZZLE_TYPE_COUNT;
}
}

RoomType selectMiddleRoomTypeFromRoll(uint8_t roll)
{
    roll %= 100;
    if (roll < 30) return ROOM_COMBAT;
    if (roll < 60) return ROOM_AMBUSH;
    if (roll < 90) return ROOM_PUZZLE;
    return ROOM_EMPTY;
}

DungeonPuzzleType selectRandomPuzzleType(uint8_t roll)
{
    return selectRandomPuzzleType(roll, 0);
}

DungeonPuzzleType selectRandomPuzzleType(
    uint8_t roll, uint8_t excludedTypeMask)
{
    uint8_t totalWeight = 0;
    for (const RotatingPuzzleRegistration& puzzle : ROTATING_PUZZLES)
        if ((excludedTypeMask & dungeonPuzzleTypeMask(puzzle.type)) == 0)
            totalWeight = static_cast<uint8_t>(totalWeight + puzzle.weight);
    if (totalWeight == 0)
        return selectRandomPuzzleType(roll, 0);

    roll = static_cast<uint8_t>(
        (static_cast<uint16_t>(roll % 100) * totalWeight) / 100);
    for (const RotatingPuzzleRegistration& puzzle : ROTATING_PUZZLES)
    {
        if ((excludedTypeMask & dungeonPuzzleTypeMask(puzzle.type)) != 0)
            continue;
        if (roll < puzzle.weight) return puzzle.type;
        roll = static_cast<uint8_t>(roll - puzzle.weight);
    }
    return PUZZLE_NONE;
}

bool isRotatingDungeonPuzzleType(DungeonPuzzleType puzzleType)
{
    return findPuzzleRegistration(puzzleType) < ROTATING_PUZZLE_TYPE_COUNT;
}

void resetDungeonPuzzleBlueprints(DungeonRoom& room)
{
    room.puzzleType = PUZZLE_NONE;
    room.puzzleBypassed = false;
    room.completed = false;
    room.npcSpawn = DungeonNPCSpawn{};
    room.bellPuzzle = BellPuzzleState{};
    room.numberPuzzle = NumberTilePuzzleState{};
    room.brazierPuzzle = BrazierPuzzleState{};
}

bool configureSelectedPuzzleRoom(
    DungeonRoom& room, DungeonPuzzleType puzzleType,
    Direction lockedExitDirection, uint8_t level,
    const uint8_t* rolls, uint8_t rollCount)
{
    if (!isRotatingDungeonPuzzleType(puzzleType) || rolls == nullptr ||
        rollCount == 0 || room.type != ROOM_PUZZLE)
        return false;

    DungeonRoom candidate = room;
    resetDungeonPuzzleBlueprints(candidate);
    bool configured = false;
    switch (puzzleType)
    {
        case PUZZLE_BELLS:
            configured = configureBellPuzzleRoom(
                candidate, lockedExitDirection, level, rolls, rollCount);
            break;
        case PUZZLE_NUMBER_TILES:
            configured = configureNumberTilePuzzleRoom(
                candidate, lockedExitDirection, level, rolls, rollCount);
            break;
        case PUZZLE_BRAZIERS:
            configured = configureBrazierPuzzleRoom(
                candidate, lockedExitDirection, rolls, rollCount);
            break;
        default:
            return false;
    }
    if (!configured) return false;
    room = candidate;
    return true;
}

bool configureRotatingPuzzleRoom(
    DungeonRoom& room, DungeonPuzzleType preferredType,
    Direction lockedExitDirection, uint8_t level,
    const uint8_t* rolls, uint8_t rollCount,
    uint8_t avoidedTypeMask, PuzzleRoomGenerationReport* report)
{
    PuzzleRoomGenerationReport localReport{};
    localReport.preferredType = preferredType;
    localReport.numberTileEligible = isNumberTilePuzzleLayoutEligible(
        room, lockedExitDirection);
    for (uint8_t index = 0; index < room.connectionCount; ++index)
        localReport.doorwayMask |= static_cast<uint8_t>(
            1u << static_cast<uint8_t>(room.connections[index].direction));
    uint8_t attemptedTypeMask = 0;

    if (isRotatingDungeonPuzzleType(preferredType))
    {
        attemptedTypeMask |= dungeonPuzzleTypeMask(preferredType);
        ++localReport.attemptCount;
        if (configureSelectedPuzzleRoom(
                room, preferredType, lockedExitDirection,
                level, rolls, rollCount))
        {
            localReport.selectedType = preferredType;
            if (report != nullptr) *report = localReport;
            return true;
        }
        localReport.failureReason = preferredType == PUZZLE_NUMBER_TILES &&
            !localReport.numberTileEligible
            ? PUZZLE_GENERATION_FAILURE_NUMBER_LAYOUT_INELIGIBLE
            : PUZZLE_GENERATION_FAILURE_CONFIGURATION_REJECTED;
    }
    else
        localReport.failureReason = PUZZLE_GENERATION_FAILURE_INVALID_REQUEST;

    const uint8_t randomStart = rolls != nullptr && rollCount > 0
        ? static_cast<uint8_t>(rolls[0] % ROTATING_PUZZLE_TYPE_COUNT) : 0;
    for (uint8_t pass = 0; pass < 2; ++pass)
    {
        for (uint8_t offset = 0; offset < ROTATING_PUZZLE_TYPE_COUNT; ++offset)
        {
            const RotatingPuzzleRegistration& registration = ROTATING_PUZZLES[
                (randomStart + offset) % ROTATING_PUZZLE_TYPE_COUNT];
            const uint8_t typeMask = dungeonPuzzleTypeMask(registration.type);
            if ((attemptedTypeMask & typeMask) != 0)
                continue;
            const bool avoided = (avoidedTypeMask & typeMask) != 0;
            if (avoided != (pass == 1))
                continue;

            attemptedTypeMask |= typeMask;
            ++localReport.attemptCount;
            if (!configureSelectedPuzzleRoom(
                    room, registration.type, lockedExitDirection,
                    level, rolls, rollCount))
                continue;
            localReport.selectedType = registration.type;
            localReport.usedFallback = registration.type != preferredType;
            if (report != nullptr) *report = localReport;
            return true;
        }
    }

    resetDungeonPuzzleBlueprints(room);
    room.type = ROOM_EMPTY;
    room.encounterTheme = ENCOUNTER_NONE;
    room.completed = false;
    localReport.usedFallback = localReport.attemptCount > 1;
    localReport.failureReason = PUZZLE_GENERATION_FAILURE_ALL_TYPES_REJECTED;
    if (report != nullptr) *report = localReport;
    return false;
}

bool isDungeonPuzzleComplete(const DungeonRoom& room)
{
    if (room.type != ROOM_PUZZLE) return false;
    if (room.puzzleType == PUZZLE_RIDDLEMAN)
        return room.npcSpawn.puzzleState == RIDDLE_ROOM_COMPLETE;
    if (room.puzzleBypassed) return true;
    switch (room.puzzleType)
    {
        case PUZZLE_RIDDLEMAN:
            return false;
        case PUZZLE_BELLS:
            return room.bellPuzzle.progress == BELL_PUZZLE_COMPLETE;
        case PUZZLE_NUMBER_TILES:
            return room.numberPuzzle.progress == NUMBER_PUZZLE_COMPLETE;
        case PUZZLE_BRAZIERS:
            return room.brazierPuzzle.progress == BRAZIER_PUZZLE_COMPLETE;
        case PUZZLE_NONE:
        default:
            return false;
    }
}

const char* getUnsolvedPuzzleEntryInstruction(const DungeonRoom& room)
{
    if (room.type != ROOM_PUZZLE || isDungeonPuzzleComplete(room))
        return nullptr;
    return getPuzzleEntryInstruction(room.puzzleType);
}
