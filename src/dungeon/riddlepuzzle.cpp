#include "dungeon/riddlepuzzle.h"

#include <stdlib.h>

#include "audio/audio.h"
#include "data/entities.h"
#include "data/entityspawn.h"
#include "dungeon/dungeon.h"
#include "dungeon/fountain.h"
#include "dungeon/furniture.h"
#include "dungeon/roomgen.h"
#include "dungeon/traps.h"
#include "graphics/display.h"
#include "graphics/messagelog.h"
#include "graphics/npcsprites.h"
#include "map/activemap.h"
#include "map/interaction.h"
#include "multiplayer/multiplayer_activity.h"

namespace
{
constexpr int8_t CARDINAL_X[4] = {1, 0, -1, 0};
constexpr int8_t CARDINAL_Y[4] = {0, 1, 0, -1};
constexpr uint8_t RIDDLE_DOOR_FRAME_MASK = 0x07;
constexpr uint8_t RIDDLE_DOOR_SOUND_STARTED = 0x08;
constexpr uint8_t RIDDLE_DOOR_MESSAGE_SHOWN = 0x10;
constexpr uint8_t RIDDLE_DOOR_SEQUENCE_ACTIVE = 0x20;

uint16_t riddleDoorElapsed(uint32_t now, const RiddleDoorRuntime& runtime)
{
    return static_cast<uint16_t>(
        static_cast<uint16_t>(now) - runtime.openingStartedAt);
}

bool prepareRiddlemanStudyLayout(
    DungeonRoom& room,
    Direction lockedDirection)
{
    uint8_t primaryX = 0;
    uint8_t primaryY = 0;
    uint8_t secondaryX = 0;
    uint8_t secondaryY = 0;
    if (!getRiddlemanBossDoorTiles(
            room, lockedDirection,
            primaryX, primaryY, secondaryX, secondaryY))
        return false;

    room.map.tiles[primaryY][primaryX] = TILE_DOOR;
    room.map.tiles[secondaryY][secondaryX] = TILE_DOOR;

    const int inwardX = lockedDirection == DIR_WEST ? 1
        : (lockedDirection == DIR_EAST ? -1 : 0);
    const int inwardY = lockedDirection == DIR_NORTH ? 1
        : (lockedDirection == DIR_SOUTH ? -1 : 0);
    const int sideX = lockedDirection == DIR_NORTH || lockedDirection == DIR_SOUTH
        ? 1 : 0;
    const int sideY = lockedDirection == DIR_WEST || lockedDirection == DIR_EAST
        ? 1 : 0;
    const int firstLaneX = primaryX < secondaryX ? primaryX : secondaryX;
    const int firstLaneY = primaryY < secondaryY ? primaryY : secondaryY;
    const int secondLaneX = primaryX > secondaryX ? primaryX : secondaryX;
    const int secondLaneY = primaryY > secondaryY ? primaryY : secondaryY;
    for (uint8_t depth = 1; depth <= 5; ++depth)
    {
        const int firstX = primaryX + inwardX * depth;
        const int firstY = primaryY + inwardY * depth;
        const int secondX = secondaryX + inwardX * depth;
        const int secondY = secondaryY + inwardY * depth;
        if (firstX > 0 && firstX < ROOM_WIDTH - 1 &&
            firstY > 0 && firstY < ROOM_HEIGHT - 1)
            room.map.tiles[firstY][firstX] = TILE_FLOOR;
        if (secondX > 0 && secondX < ROOM_WIDTH - 1 &&
            secondY > 0 && secondY < ROOM_HEIGHT - 1)
            room.map.tiles[secondY][secondX] = TILE_FLOOR;

    }

    const DungeonRoom openApproach = room;
    for (uint8_t wallDepth = 5; wallDepth >= 1; --wallDepth)
    {
        DungeonRoom enclosed = openApproach;
        for (uint8_t depth = 1; depth <= wallDepth; ++depth)
        {
            const int firstWallX = firstLaneX + inwardX * depth - sideX;
            const int firstWallY = firstLaneY + inwardY * depth - sideY;
            const int secondWallX = secondLaneX + inwardX * depth + sideX;
            const int secondWallY = secondLaneY + inwardY * depth + sideY;
            if (firstWallX > 0 && firstWallX < ROOM_WIDTH - 1 &&
                firstWallY > 0 && firstWallY < ROOM_HEIGHT - 1)
                enclosed.map.tiles[firstWallY][firstWallX] = TILE_WALL;
            if (secondWallX > 0 && secondWallX < ROOM_WIDTH - 1 &&
                secondWallY > 0 && secondWallY < ROOM_HEIGHT - 1)
                enclosed.map.tiles[secondWallY][secondWallX] = TILE_WALL;
        }
        if (validateRoomConnectivity(enclosed))
        {
            room = enclosed;
            return true;
        }
    }
    return false;
}

bool isKeyFloorAvailable(const DungeonRoom& room, int x, int y)
{
    return x > 0 && x < ROOM_WIDTH - 1 && y > 0 && y < ROOM_HEIGHT - 1 &&
        room.map.tiles[y][x] == TILE_FLOOR &&
        getTrapAt(room, x, y) == nullptr &&
        getDungeonFurnitureAt(room, x, y) == nullptr &&
        !isHealingFountainTile(room, x, y) &&
        !(room.npcSpawn.id != NPC_NONE && room.npcSpawn.x == x && room.npcSpawn.y == y);
}

bool findKeyTileNear(const DungeonRoom& room, int originX, int originY,
                     int8_t& resultX, int8_t& resultY, bool checkEntities)
{
    for (int distance = 1; distance < ROOM_WIDTH + ROOM_HEIGHT; ++distance)
    {
        for (int y = 1; y < ROOM_HEIGHT - 1; ++y)
        {
            for (int x = 1; x < ROOM_WIDTH - 1; ++x)
            {
                if (abs(x - originX) + abs(y - originY) != distance ||
                    !isKeyFloorAvailable(room, x, y)) continue;
                if (checkEntities && getEntityAt(
                        dungeon.entities, dungeon.entityCount, x, y) != nullptr) continue;
                resultX = static_cast<int8_t>(x);
                resultY = static_cast<int8_t>(y);
                return true;
            }
        }
    }
    return false;
}

bool isCatFloorAvailable(const DungeonRoom& room, int x, int y)
{
    return x > 0 && x < ROOM_WIDTH - 1 && y > 0 && y < ROOM_HEIGHT - 1 &&
        room.map.tiles[y][x] == TILE_FLOOR &&
        getTrapAt(room, x, y) == nullptr &&
        getDungeonFurnitureAt(room, x, y) == nullptr &&
        !isHealingFountainTile(room, x, y) &&
        !(room.npcSpawn.id != NPC_NONE &&
          room.npcSpawn.x == x && room.npcSpawn.y == y) &&
        getEntityAt(dungeon.entities, dungeon.entityCount, x, y) == nullptr;
}

Entity* getCurrentRiddleCat()
{
    for (uint8_t index = 0; dungeon.entities != nullptr &&
         index < dungeon.entityCount; ++index)
    {
        if (isBertramRiddleCat(dungeon.entities[index]))
            return &dungeon.entities[index];
    }
    return nullptr;
}

bool findCatSpawnTile(const DungeonRoom& room, const Entity& player,
                      int8_t& resultX, int8_t& resultY)
{
    int bestDistance = -1;
    bool found = false;
    for (int y = 1; y < ROOM_HEIGHT - 1; ++y)
    {
        for (int x = 1; x < ROOM_WIDTH - 1; ++x)
        {
            if (!isCatFloorAvailable(room, x, y)) continue;
            const int distance = abs(x - player.x) + abs(y - player.y);
            if (distance <= bestDistance) continue;
            bestDistance = distance;
            resultX = static_cast<int8_t>(x);
            resultY = static_cast<int8_t>(y);
            found = true;
        }
    }
    return found;
}

bool fleeCatFromPlayer(
    const DungeonRoom& room, Entity& player, Entity& cat, uint8_t catchChance)
{
    const int maximumStep = catchChance >= 80 ? 1 :
        (catchChance >= 60 ? 2 : 3);
    int8_t bestX = -1;
    int8_t bestY = -1;
    int bestPlayerDistance = -1;
    int bestStepDistance = ROOM_WIDTH + ROOM_HEIGHT;

    for (int y = 1; y < ROOM_HEIGHT - 1; ++y)
    {
        for (int x = 1; x < ROOM_WIDTH - 1; ++x)
        {
            const int stepDistance = abs(x - cat.x) + abs(y - cat.y);
            if (stepDistance < 1 || stepDistance > maximumStep ||
                (x != cat.x && y != cat.y))
                continue;
            const int stepX = x == cat.x ? 0 : (x > cat.x ? 1 : -1);
            const int stepY = y == cat.y ? 0 : (y > cat.y ? 1 : -1);
            bool clearPath = true;
            int pathX = cat.x;
            int pathY = cat.y;
            for (int step = 0; step < stepDistance; ++step)
            {
                pathX += stepX;
                pathY += stepY;
                if (!isCatFloorAvailable(room, pathX, pathY))
                {
                    clearPath = false;
                    break;
                }
            }
            if (!clearPath) continue;
            const int playerDistance = abs(x - player.x) + abs(y - player.y);
            if (playerDistance < bestPlayerDistance ||
                (playerDistance == bestPlayerDistance &&
                 stepDistance >= bestStepDistance))
                continue;
            bestPlayerDistance = playerDistance;
            bestStepDistance = stepDistance;
            bestX = static_cast<int8_t>(x);
            bestY = static_cast<int8_t>(y);
        }
    }

    if (bestX < 0 || bestY < 0) return false;
    const int oldX = cat.x;
    const int oldY = cat.y;
    cat.x = static_cast<uint8_t>(bestX);
    cat.y = static_cast<uint8_t>(bestY);
    markTileDirty(oldX, oldY);
    markTileDirty(cat.x, cat.y);
    return true;
}

void retireCurrentRiddleCat(DungeonRoom& room)
{
    Entity* cat = getCurrentRiddleCat();
    if (cat != nullptr)
    {
        const int x = cat->x;
        const int y = cat->y;
        cat->active = false;
        markTileDirty(x, y);
    }
    room.npcSpawn.riddleFlags &= static_cast<uint8_t>(
        ~(RIDDLE_FLAG_CAT_CHASE_ACTIVE | RIDDLE_FLAG_RETRY_REQUIRED |
          RIDDLE_FLAG_CAT_JUST_CAUGHT));
}

void markRiddlemanDoorDirty(const DungeonRoom& room)
{
    const Direction direction = static_cast<Direction>(
        room.npcSpawn.lockedExitDirection);
    uint8_t primaryX = 0;
    uint8_t primaryY = 0;
    uint8_t secondaryX = 0;
    uint8_t secondaryY = 0;
    if (!getRiddlemanBossDoorTiles(
            room, direction,
            primaryX, primaryY, secondaryX, secondaryY))
        return;
    markTileDirty(primaryX, primaryY);
    markTileDirty(secondaryX, secondaryY);
}

void presentRiddlemanMessage(const char* message)
{
    if (!publishSharedGameplayMessage(message, SharedMessageCategory::ROOM))
        setGameMessage(message);
}

bool beginCurrentRiddlemanDoorOpening(DungeonRoom& room, bool bypassed)
{
    if (!canAuthoritativelyChangeMultiplayerRoom() ||
        !isRiddlemanPuzzleRoom(room) ||
        room.npcSpawn.puzzleState == RIDDLE_ROOM_COMPLETE ||
        room.npcSpawn.puzzleState == RIDDLE_ROOM_DOOR_OPENING)
        return false;

    room.puzzleBypassed = bypassed;
    room.completed = false;
    room.npcSpawn.puzzleState = RIDDLE_ROOM_DOOR_OPENING;
    retireCurrentRiddleCat(room);
    RiddleDoorRuntime& runtime =
        dungeon.roomRuntime[dungeon.currentRoom].puzzle.riddleDoor;
    runtime.openingStartedAt = static_cast<uint16_t>(millis());
    runtime.state = RIDDLE_DOOR_SEQUENCE_ACTIVE;
    markRiddlemanDoorDirty(room);
    synchronizeCurrentMultiplayerDungeonRoom();
    return true;
}
}

bool getRiddlemanBossDoorTiles(
    const DungeonRoom& room,
    Direction direction,
    uint8_t& primaryX,
    uint8_t& primaryY,
    uint8_t& secondaryX,
    uint8_t& secondaryY)
{
    const RoomConnection* connection = getRoomConnection(room, direction);
    if (connection == nullptr) return false;

    primaryX = connection->x;
    primaryY = connection->y;
    secondaryX = primaryX;
    secondaryY = primaryY;

    if (direction == DIR_NORTH || direction == DIR_SOUTH)
    {
        const int center = (ROOM_WIDTH - 1) / 2;
        const int offset = primaryX <= center ? 1 : -1;
        const int candidate = static_cast<int>(primaryX) + offset;
        if (candidate <= 0 || candidate >= ROOM_WIDTH - 1) return false;
        secondaryX = static_cast<uint8_t>(candidate);
    }
    else if (direction == DIR_WEST || direction == DIR_EAST)
    {
        const int center = (ROOM_HEIGHT - 1) / 2;
        const int offset = primaryY <= center ? 1 : -1;
        const int candidate = static_cast<int>(primaryY) + offset;
        if (candidate <= 0 || candidate >= ROOM_HEIGHT - 1) return false;
        secondaryY = static_cast<uint8_t>(candidate);
    }
    else
        return false;

    return true;
}

bool isRiddlemanBossDoorTile(
    const DungeonRoom& room,
    int x,
    int y,
    Direction* direction)
{
    if (!isRiddlemanPuzzleRoom(room)) return false;
    const Direction lockedDirection = static_cast<Direction>(
        room.npcSpawn.lockedExitDirection);
    uint8_t primaryX = 0;
    uint8_t primaryY = 0;
    uint8_t secondaryX = 0;
    uint8_t secondaryY = 0;
    if (!getRiddlemanBossDoorTiles(
            room, lockedDirection,
            primaryX, primaryY, secondaryX, secondaryY))
        return false;
    if (!((x == primaryX && y == primaryY) ||
          (x == secondaryX && y == secondaryY)))
        return false;
    if (direction != nullptr) *direction = lockedDirection;
    return true;
}

bool getRiddlemanStudyResidentPosition(
    Direction direction,
    uint8_t& x,
    uint8_t& y)
{
    constexpr uint8_t STUDY_TANGENT = 6;
    constexpr uint8_t STUDY_DEPTH = 3;
    switch (direction)
    {
        case DIR_NORTH:
            x = STUDY_TANGENT;
            y = ROOM_HEIGHT - 1 - STUDY_DEPTH;
            return true;
        case DIR_SOUTH:
            x = STUDY_TANGENT;
            y = STUDY_DEPTH;
            return true;
        case DIR_WEST:
            x = ROOM_WIDTH - 1 - STUDY_DEPTH;
            y = STUDY_TANGENT;
            return true;
        case DIR_EAST:
            x = STUDY_DEPTH;
            y = STUDY_TANGENT;
            return true;
        default:
            return false;
    }
}

bool isRiddlemanPuzzleRoom(const DungeonRoom& room)
{
    return room.type == ROOM_PUZZLE &&
        room.npcSpawn.id == NPC_BERTRAM_RIDDLEMAN &&
        room.npcSpawn.puzzleState != RIDDLE_ROOM_NONE;
}

bool configureRiddlemanPuzzleRoom(DungeonRoom& room, Direction lockedDirection,
                                  RiddleID riddleID, const uint8_t rolls[3])
{
    if (room.type != ROOM_PUZZLE || getRoomConnection(room, lockedDirection) == nullptr)
        return false;

    int preferredX = ROOM_WIDTH / 2;
    int preferredY = ROOM_HEIGHT / 2;
    uint8_t residentX = 0;
    uint8_t residentY = 0;
    if (getRiddlemanStudyResidentPosition(
            lockedDirection, residentX, residentY))
    {
        preferredX = residentX;
        preferredY = residentY;
    }

    for (int distance = 0; distance < ROOM_WIDTH + ROOM_HEIGHT; ++distance)
    {
        for (int y = 2; y < ROOM_HEIGHT - 2; ++y)
        {
            for (int x = 2; x < ROOM_WIDTH - 2; ++x)
            {
                if (abs(x - preferredX) + abs(y - preferredY) != distance ||
                    room.map.tiles[y][x] != TILE_FLOOR) continue;
                DungeonRoom candidate = room;
                if (!prepareRiddlemanStudyLayout(candidate, lockedDirection))
                    continue;
                candidate.puzzleBypassed = false;
                candidate.puzzleType = PUZZLE_RIDDLEMAN;
                if (!placeDungeonNPC(candidate, NPC_BERTRAM_RIDDLEMAN, x, y)) continue;
                candidate.npcSpawn.keyX = -1;
                candidate.npcSpawn.keyY = -1;
                candidate.npcSpawn.puzzleState = RIDDLE_ROOM_UNSOLVED;
                candidate.npcSpawn.lockedExitDirection = lockedDirection;
                candidate.npcSpawn.riddleFlags = RIDDLE_FLAG_NONE;
                candidate.npcSpawn.riddleAttemptsMade = 0;
                candidate.npcSpawn.catForcedEscapeThreshold = 0;
                candidate.npcSpawn.catCatchAttempts = 0;
                initializeRiddleState(candidate.npcSpawn.riddle, riddleID, rolls);
                room = candidate;
                return isValidRiddleAnswerOrder(room.npcSpawn.riddle);
            }
        }
    }
    return false;
}

bool isRiddlemanExitLocked(const DungeonRoom& room, Direction direction)
{
    return isRiddlemanPuzzleRoom(room) &&
        room.npcSpawn.lockedExitDirection == direction &&
        room.npcSpawn.puzzleState != RIDDLE_ROOM_COMPLETE;
}

bool handleCurrentBertramRiddleResult(bool correct)
{
    if (!canAuthoritativelyChangeMultiplayerRoom()) return false;
    if (dungeon.currentRoom >= dungeon.roomCount) return false;
    DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    if (!isRiddlemanPuzzleRoom(room) ||
        room.npcSpawn.puzzleState != RIDDLE_ROOM_UNSOLVED ||
        isRiddleRetryRequired(room) ||
        room.npcSpawn.riddleAttemptsMade >= MAX_RIDDLE_ATTEMPTS) return false;

    if (room.npcSpawn.riddleAttemptsMade < MAX_RIDDLE_ATTEMPTS)
        ++room.npcSpawn.riddleAttemptsMade;

    if (!correct)
    {
        room.npcSpawn.riddle.result = RIDDLE_UNANSWERED;
        room.npcSpawn.riddle.selectedAnswer = 255;
        if (room.npcSpawn.riddleAttemptsMade < MAX_RIDDLE_ATTEMPTS)
            room.npcSpawn.riddleFlags |= RIDDLE_FLAG_RETRY_REQUIRED;
        setGameMessage("Incorrect.");
        return true;
    }

    if (!beginCurrentRiddlemanDoorOpening(room, false)) return false;
    presentRiddlemanMessage("Bertram smiles. Correct!");
    return true;
}

bool collectCurrentRiddleKey(Entity& keyEntity)
{
    if (dungeon.currentRoom >= dungeon.roomCount ||
        keyEntity.type != ENTITY_PUZZLE_KEY || !keyEntity.active) return false;
    DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    if (!isRiddlemanPuzzleRoom(room)) return false;
    const int x = keyEntity.x;
    const int y = keyEntity.y;
    keyEntity.active = false;
    markTileDirty(x, y);
    setGameMessage("The old key crumbles into dust.");
    return true;
}

bool tryUnlockCurrentRiddleExit(Direction direction)
{
    if (dungeon.currentRoom >= dungeon.roomCount) return false;
    DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    if (!isRiddlemanExitLocked(room, direction)) return true;
    if (room.npcSpawn.puzzleState == RIDDLE_ROOM_DOOR_OPENING ||
        room.npcSpawn.puzzleState == RIDDLE_ROOM_LEGACY_KEY_COLLECTED)
    {
        setGameMessage("The ancient doors are still moving.");
        return false;
    }
    setGameMessage("The exit is locked.");
    return false;
}

bool isCurrentRiddlemanDoorOpening()
{
    return gameState == GAME_DUNGEON &&
        dungeon.currentRoom < dungeon.roomCount &&
        isRiddlemanPuzzleRoom(dungeon.rooms[dungeon.currentRoom]) &&
        (dungeon.rooms[dungeon.currentRoom].npcSpawn.puzzleState ==
             RIDDLE_ROOM_DOOR_OPENING ||
         dungeon.rooms[dungeon.currentRoom].npcSpawn.puzzleState ==
             RIDDLE_ROOM_LEGACY_KEY_COLLECTED);
}

bool isCurrentPlayerFacingBertramChallenge()
{
    if (gameState != GAME_DUNGEON ||
        dungeon.currentRoom >= dungeon.roomCount ||
        !isRiddlemanPuzzleRoom(dungeon.rooms[dungeon.currentRoom]))
        return false;
    const Entity* player = getActiveMapPlayer();
    if (player == nullptr) return false;
    const int targetX = player->x + directionOffsets[moveDirection].dx;
    const int targetY = player->y + directionOffsets[moveDirection].dy;
    const Entity* target = getEntityAt(
        dungeon.entities, dungeon.entityCount, targetX, targetY);
    if (target != nullptr && isBertramRiddleman(*target)) return true;
    return player->character.characterClass == CLASS_ROGUE &&
        isRiddlemanBossDoorTile(
            dungeon.rooms[dungeon.currentRoom], targetX, targetY);
}

uint8_t getRiddlemanDoorAnimationFrame(
    const DungeonRoom& room, uint32_t now)
{
    if (room.npcSpawn.puzzleState == RIDDLE_ROOM_COMPLETE)
        return RIDDLEMAN_DOOR_FRAME_COUNT - 1;
    if (room.npcSpawn.puzzleState != RIDDLE_ROOM_DOOR_OPENING ||
        dungeon.currentRoom >= dungeon.roomCount ||
        &room != &dungeon.rooms[dungeon.currentRoom])
        return 0;
    const RiddleDoorRuntime& runtime =
        dungeon.roomRuntime[dungeon.currentRoom].puzzle.riddleDoor;
    if ((runtime.state & RIDDLE_DOOR_SEQUENCE_ACTIVE) == 0) return 0;
    const uint16_t elapsed = riddleDoorElapsed(now, runtime);
    if (elapsed <= RIDDLEMAN_DOOR_PRELUDE_MS) return 0;
    const uint32_t openingElapsed = elapsed - RIDDLEMAN_DOOR_PRELUDE_MS;
    if (openingElapsed >= RIDDLEMAN_DOOR_OPENING_MS)
        return RIDDLEMAN_DOOR_FRAME_COUNT - 1;
    return static_cast<uint8_t>(
        openingElapsed * RIDDLEMAN_DOOR_FRAME_COUNT /
        RIDDLEMAN_DOOR_OPENING_MS);
}

void updateCurrentRiddlemanDoorSequence(uint32_t now)
{
    if (isMultiplayerActivityLoading()) return;
    if (!isCurrentRiddlemanDoorOpening()) return;
    const bool authoritative = canAuthoritativelyChangeMultiplayerRoom();
    DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    if (authoritative &&
        room.npcSpawn.puzzleState == RIDDLE_ROOM_LEGACY_KEY_COLLECTED)
        room.npcSpawn.puzzleState = RIDDLE_ROOM_DOOR_OPENING;
    RiddleDoorRuntime& runtime =
        dungeon.roomRuntime[dungeon.currentRoom].puzzle.riddleDoor;
    if ((runtime.state & RIDDLE_DOOR_SEQUENCE_ACTIVE) == 0)
    {
        runtime.openingStartedAt = static_cast<uint16_t>(now);
        runtime.state = RIDDLE_DOOR_SEQUENCE_ACTIVE;
    }

    const uint16_t elapsed = riddleDoorElapsed(now, runtime);
    if (elapsed >= RIDDLEMAN_DOOR_PRELUDE_MS &&
        (runtime.state & RIDDLE_DOOR_SOUND_STARTED) == 0)
    {
        runtime.state |= RIDDLE_DOOR_SOUND_STARTED;
        playSound(SoundEffect::BOSS_DOOR_OPEN);
    }
    if (elapsed >= RIDDLEMAN_DOOR_PRELUDE_MS &&
        (runtime.state & RIDDLE_DOOR_MESSAGE_SHOWN) == 0)
    {
        runtime.state |= RIDDLE_DOOR_MESSAGE_SHOWN;
        if (authoritative)
            presentRiddlemanMessage(room.puzzleBypassed
                ? "Ancient mechanisms grind in the dark."
                : "Very well. What lies beyond is your burden now.");
    }

    const uint8_t frame = getRiddlemanDoorAnimationFrame(room, now);
    if (frame != (runtime.state & RIDDLE_DOOR_FRAME_MASK))
    {
        runtime.state = static_cast<uint8_t>(
            (runtime.state & ~RIDDLE_DOOR_FRAME_MASK) | frame);
        markRiddlemanDoorDirty(room);
    }
    if (!authoritative ||
        elapsed < RIDDLEMAN_DOOR_PRELUDE_MS + RIDDLEMAN_DOOR_OPENING_MS)
        return;

    room.npcSpawn.puzzleState = RIDDLE_ROOM_COMPLETE;
    room.completed = true;
    runtime.state = RIDDLEMAN_DOOR_FRAME_COUNT - 1;
    markRiddlemanDoorDirty(room);
    presentRiddlemanMessage("The passage stands open.");
    synchronizeCurrentMultiplayerDungeonRoom();
}

int getRiddlemanLockDisableDC(uint8_t challengeLevel)
{
    if (challengeLevel < 1) challengeLevel = 1;
    if (challengeLevel > 20) challengeLevel = 20;
    return CHEST_LOCK_DC + RIDDLEMAN_LOCK_DC_SURCHARGE +
        (static_cast<int>(challengeLevel) + 1) / 2;
}

bool getCurrentRiddlemanExitDirectionAt(int x, int y, Direction& direction)
{
    if (dungeon.currentRoom >= dungeon.roomCount) return false;
    const DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    return isRiddlemanBossDoorTile(room, x, y, &direction);
}

bool noteCurrentRiddlemanBypassAttempt()
{
    if (dungeon.currentRoom >= dungeon.roomCount) return false;
    DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    if (!isRiddlemanPuzzleRoom(room) ||
        (room.npcSpawn.riddleFlags & RIDDLE_FLAG_BYPASS_REACTION_SHOWN) != 0)
        return false;
    room.npcSpawn.riddleFlags |= RIDDLE_FLAG_BYPASS_REACTION_SHOWN;
    return true;
}

RiddlemanDoorBypassResult attemptCurrentRiddlemanDoorBypass(
    Direction direction, int disableDeviceTotal)
{
    if (dungeon.currentRoom >= dungeon.roomCount) return RIDDLEMAN_BYPASS_INVALID;
    DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    if (!isRiddlemanExitLocked(room, direction)) return RIDDLEMAN_BYPASS_INVALID;

    const Entity* player = getPlayerEntity(dungeon.entities, dungeon.entityCount);
    const uint8_t challengeLevel = player != nullptr
        ? player->character.level : 1;
    if (disableDeviceTotal < getRiddlemanLockDisableDC(challengeLevel))
        return RIDDLEMAN_BYPASS_FAILED;

    // The riddle result remains untouched, but every successful route uses
    // the same authoritative, impassable-until-finished opening sequence.
    return beginCurrentRiddlemanDoorOpening(room, true)
        ? RIDDLEMAN_BYPASS_SUCCEEDED : RIDDLEMAN_BYPASS_INVALID;
}

bool refuseCurrentBertramHostileAction(Entity& target)
{
    if (!isBertramRiddleman(target) ||
        dungeon.currentRoom >= dungeon.roomCount)
        return false;
    DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    if (!isRiddlemanPuzzleRoom(room)) return false;

    const bool repeated =
        (room.npcSpawn.riddleFlags & RIDDLE_FLAG_ATTACK_REFUSED) != 0;
    room.npcSpawn.riddleFlags |= RIDDLE_FLAG_ATTACK_REFUSED;
    setGameMessage(repeated
        ? "I am A Riddleman and I refuse your attack."
        : "The Riddleman refuses your attack.");
    return true;
}

uint16_t getRiddleRetryCost(uint8_t attemptsMade, uint8_t level)
{
    static const uint16_t BASE_COSTS[3] = {50, 250, 1000};
    if (attemptsMade < 1 || attemptsMade >= MAX_RIDDLE_ATTEMPTS) return 0;
    if (level < 1) level = 1;
    if (level > 20) level = 20;
    const uint32_t factor = 100U + 5U * (level - 1U);
    return static_cast<uint16_t>(
        static_cast<uint32_t>(BASE_COSTS[attemptsMade - 1]) * factor / 100U);
}

uint8_t selectCatForcedEscapeThreshold(uint8_t randomValue)
{
    return static_cast<uint8_t>(3U + randomValue % 3U);
}

uint8_t getCatCatchChance(
    uint8_t catchAttemptsMade, uint8_t forcedEscapeThreshold)
{
    if (catchAttemptsMade < forcedEscapeThreshold) return 0;
    static const uint8_t CHANCES[5] = {25, 40, 60, 80, 100};
    const uint8_t eligibleAttempt = static_cast<uint8_t>(
        catchAttemptsMade - forcedEscapeThreshold);
    return CHANCES[eligibleAttempt < 4 ? eligibleAttempt : 4];
}

bool isRiddleRetryRequired(const DungeonRoom& room)
{
    return isRiddlemanPuzzleRoom(room) &&
        (room.npcSpawn.riddleFlags & RIDDLE_FLAG_RETRY_REQUIRED) != 0;
}

RiddleRetryPaymentResult payForCurrentRiddleRetry(Entity& player)
{
    if (dungeon.currentRoom >= dungeon.roomCount ||
        player.type != ENTITY_PLAYER || !player.active)
        return RIDDLE_RETRY_PAYMENT_INVALID;
    DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    if (!isRiddleRetryRequired(room) ||
        room.npcSpawn.riddleAttemptsMade >= MAX_RIDDLE_ATTEMPTS)
        return RIDDLE_RETRY_PAYMENT_INVALID;
    const uint16_t cost = getRiddleRetryCost(
        room.npcSpawn.riddleAttemptsMade, player.character.level);
    if (cost == 0) return RIDDLE_RETRY_PAYMENT_INVALID;
    if (player.character.inventory.gold < cost)
        return RIDDLE_RETRY_PAYMENT_INSUFFICIENT_GOLD;
    player.character.inventory.gold -= cost;
    room.npcSpawn.riddleFlags &= static_cast<uint8_t>(
        ~(RIDDLE_FLAG_RETRY_REQUIRED | RIDDLE_FLAG_CAT_JUST_CAUGHT));
    return RIDDLE_RETRY_PAYMENT_GRANTED;
}

bool isBertramRiddleCat(const Entity& entity)
{
    return entity.active && entity.type == ENTITY_RIDDLE_CAT;
}

bool startCurrentRiddleCatChase(uint8_t thresholdRandomValue)
{
    if (dungeon.currentRoom >= dungeon.roomCount) return false;
    DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    if (!isRiddleRetryRequired(room) ||
        room.npcSpawn.riddleAttemptsMade >= MAX_RIDDLE_ATTEMPTS ||
        (room.npcSpawn.riddleFlags & RIDDLE_FLAG_CAT_CHASE_ACTIVE) != 0)
        return false;
    Entity* player = getPlayerEntity(dungeon.entities, dungeon.entityCount);
    if (player == nullptr) return false;
    int8_t catX = -1;
    int8_t catY = -1;
    if (!findCatSpawnTile(room, *player, catX, catY)) return false;
    Entity* cat = spawnEntity(
        dungeon.entities, dungeon.entityCount,
        ENTITY_RIDDLE_CAT, catX, catY);
    if (cat == nullptr) return false;
    cat->character.team = TEAM_NEUTRAL;
    cat->character.state = STATE_ALIVE;
    cat->sprite = bertramCat16x16;
    room.npcSpawn.catForcedEscapeThreshold =
        selectCatForcedEscapeThreshold(thresholdRandomValue);
    room.npcSpawn.catCatchAttempts = 0;
    room.npcSpawn.riddleFlags |= RIDDLE_FLAG_CAT_CHASE_ACTIVE;
    room.npcSpawn.riddleFlags &= static_cast<uint8_t>(~RIDDLE_FLAG_CAT_JUST_CAUGHT);
    markTileDirty(catX, catY);
    return true;
}

RiddleCatCatchResult attemptCatchCurrentRiddleCat(
    Entity& player, Entity& cat, uint8_t percentileRoll)
{
    if (dungeon.currentRoom >= dungeon.roomCount ||
        !isBertramRiddleCat(cat) || player.type != ENTITY_PLAYER)
        return RIDDLE_CAT_NOT_ACTIVE;
    DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    if ((room.npcSpawn.riddleFlags & RIDDLE_FLAG_CAT_CHASE_ACTIVE) == 0)
        return RIDDLE_CAT_NOT_ACTIVE;

    const uint8_t chance = getCatCatchChance(
        room.npcSpawn.catCatchAttempts,
        room.npcSpawn.catForcedEscapeThreshold);
    if (room.npcSpawn.catCatchAttempts < 255)
        ++room.npcSpawn.catCatchAttempts;
    const bool forcedEscape = chance == 0;
    bool caught = !forcedEscape && percentileRoll % 100U < chance;

    if (!caught && !fleeCatFromPlayer(room, player, cat, chance))
    {
        if (forcedEscape) return RIDDLE_CAT_CORNERED;
        caught = true;
    }

    if (!caught) return RIDDLE_CAT_ESCAPED;
    const int catX = cat.x;
    const int catY = cat.y;
    cat.active = false;
    room.npcSpawn.riddleFlags &= static_cast<uint8_t>(
        ~(RIDDLE_FLAG_CAT_CHASE_ACTIVE | RIDDLE_FLAG_RETRY_REQUIRED));
    room.npcSpawn.riddleFlags |= RIDDLE_FLAG_CAT_JUST_CAUGHT;
    markTileDirty(catX, catY);
    setGameMessage("You caught the cat.");
    return RIDDLE_CAT_CAUGHT;
}
