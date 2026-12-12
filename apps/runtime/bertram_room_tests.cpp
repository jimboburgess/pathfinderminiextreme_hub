#include "audio/audio.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "dungeon/riddlepuzzle.h"
#include "dungeon/roomdraw.h"
#include "dungeon/roomgen.h"
#include "graphics/display.h"
#include "graphics/sprites.h"
#include "input/riddlemenu.h"
#include "map/interaction.h"
#include "map/playermovement.h"

#include <array>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

Direction opposite(Direction direction)
{
    switch (direction)
    {
        case DIR_NORTH: return DIR_SOUTH;
        case DIR_SOUTH: return DIR_NORTH;
        case DIR_WEST: return DIR_EAST;
        default: return DIR_WEST;
    }
}

Direction directionForDelta(int x, int y)
{
    if (x > 0 && y < 0) return DIR_NORTHEAST;
    if (x > 0 && y > 0) return DIR_SOUTHEAST;
    if (x < 0 && y > 0) return DIR_SOUTHWEST;
    return DIR_NORTHWEST;
}

RoomConnection connectionFor(Direction direction)
{
    switch (direction)
    {
        case DIR_NORTH: return {DIR_NORTH, ROOM_WIDTH / 2, 0};
        case DIR_SOUTH: return {DIR_SOUTH, ROOM_WIDTH / 2, ROOM_HEIGHT - 1};
        case DIR_WEST: return {DIR_WEST, 0, ROOM_HEIGHT / 2};
        default: return {DIR_EAST, ROOM_WIDTH - 1, ROOM_HEIGHT / 2};
    }
}

DungeonRoom makeStudy(Direction bossDirection)
{
    DungeonRoom room{};
    room.type = ROOM_PUZZLE;
    room.shape = SHAPE_SQUARE;
    fillRoom(room, TILE_WALL);
    check(carveRectangle(room, 1, 1, ROOM_WIDTH - 2, ROOM_HEIGHT - 2),
          "study interior");
    clearRoomConnections(room);
    const RoomConnection boss = connectionFor(bossDirection);
    const RoomConnection entry = connectionFor(opposite(bossDirection));
    check(addRoomConnection(room, boss.direction, boss.x, boss.y),
          "boss connection");
    check(addRoomConnection(room, entry.direction, entry.x, entry.y),
          "entry connection");
    room.map.tiles[boss.y][boss.x] = TILE_DOOR;
    room.map.tiles[entry.y][entry.x] = TILE_DOOR;
    const uint8_t rolls[3] = {0, 1, 2};
    check(configureRiddlemanPuzzleRoom(
              room, bossDirection, RIDDLE_MOUNTAIN, rolls),
          "configure Bertram study");
    return room;
}

void inward(Direction direction, int& x, int& y)
{
    x = direction == DIR_WEST ? 1 : (direction == DIR_EAST ? -1 : 0);
    y = direction == DIR_NORTH ? 1 : (direction == DIR_SOUTH ? -1 : 0);
}

bool walkable(TileType tile)
{
    return tile == TILE_FLOOR || tile == TILE_RUBBLE || tile == TILE_DOOR;
}

bool reachable(
    const DungeonRoom& room,
    int startX,
    int startY,
    int goalX,
    int goalY)
{
    struct Point { int8_t x; int8_t y; };
    Point queue[ROOM_WIDTH * ROOM_HEIGHT]{};
    bool visited[ROOM_HEIGHT][ROOM_WIDTH]{};
    uint16_t read = 0;
    uint16_t write = 0;
    queue[write++] = {static_cast<int8_t>(startX), static_cast<int8_t>(startY)};
    visited[startY][startX] = true;
    static constexpr int8_t DX[4] = {1, 0, -1, 0};
    static constexpr int8_t DY[4] = {0, 1, 0, -1};
    while (read < write)
    {
        const Point point = queue[read++];
        if (point.x == goalX && point.y == goalY) return true;
        for (uint8_t direction = 0; direction < 4; ++direction)
        {
            const int x = point.x + DX[direction];
            const int y = point.y + DY[direction];
            if (x < 0 || x >= ROOM_WIDTH || y < 0 || y >= ROOM_HEIGHT ||
                visited[y][x] || !walkable(room.map.tiles[y][x]))
                continue;
            visited[y][x] = true;
            queue[write++] = {
                static_cast<int8_t>(x), static_cast<int8_t>(y)};
        }
    }
    return false;
}

uint32_t framebufferFingerprint()
{
    uint32_t hash = 2166136261u;
    const uint16_t* pixels = tft.getBuffer();
    for (size_t index = 0; index < 240u * 240u; ++index)
    {
        hash ^= pixels[index];
        hash *= 16777619u;
    }
    return hash;
}

void installStudy(const DungeonRoom& room, EncounterTheme theme)
{
    dungeon = Dungeon{};
    dungeon.roomCount = 1;
    dungeon.currentRoom = 0;
    dungeon.loadedRoom = 0;
    dungeon.encounterTheme = theme;
    dungeon.rooms[0] = room;
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.entityCount = 0;
    gameState = GAME_DUNGEON;

    Entity* bertram = spawnNPC(
        dungeon.entities, dungeon.entityCount,
        NPC_BERTRAM_RIDDLEMAN,
        room.npcSpawn.x, room.npcSpawn.y);
    check(bertram != nullptr, "Bertram render entity");

    const Direction direction = static_cast<Direction>(
        room.npcSpawn.lockedExitDirection);
    uint8_t primaryX = 0;
    uint8_t primaryY = 0;
    uint8_t secondaryX = 0;
    uint8_t secondaryY = 0;
    check(getRiddlemanBossDoorTiles(
              room, direction,
              primaryX, primaryY, secondaryX, secondaryY),
          "render door tiles");
    int inwardX = 0;
    int inwardY = 0;
    inward(direction, inwardX, inwardY);
    Entity* actor = spawnEntity(
        dungeon.entities, dungeon.entityCount, ENTITY_PLAYER,
        static_cast<uint8_t>(secondaryX + inwardX * 4),
        static_cast<uint8_t>(secondaryY + inwardY * 4));
    check(actor != nullptr, "player render entity");
    actor->sprite = fighter16x16;
    actor->spriteWidth = SPRITE_W;
    actor->spriteHeight = SPRITE_H;
    actor->character.state = STATE_ALIVE;
    actor->character.health.currentHP = 10;
    actor->character.health.maxHP = 10;
    moveDirection = direction;
}

uint32_t renderStudy(const DungeonRoom& room, EncounterTheme theme)
{
    installStudy(room, theme);
    if (room.npcSpawn.puzzleState == RIDDLE_ROOM_DOOR_OPENING)
        updateCurrentRiddlemanDoorSequence(
            millis() - RIDDLEMAN_DOOR_PRELUDE_MS -
            RIDDLEMAN_DOOR_OPENING_MS / 2);
    const RoomMap before = dungeon.rooms[0].map;
    tft.fillScreen(ST77XX_BLACK);
    drawMapBackground();
    drawMapEntities();
    drawMapCursor();
    check(std::memcmp(
              &before, &dungeon.rooms[0].map, sizeof(RoomMap)) == 0,
          "rendering remains cosmetic");
    return framebufferFingerprint();
}

void writeRaw(const std::string& path)
{
    std::ofstream output(path.c_str(), std::ios::binary);
    check(static_cast<bool>(output), "open capture output");
    const uint16_t* pixels = tft.getBuffer();
    for (size_t index = 0; index < 240u * 240u; ++index)
    {
        output.put(static_cast<char>(pixels[index] & 0xff));
        output.put(static_cast<char>(pixels[index] >> 8));
    }
    check(static_cast<bool>(output), "write capture output");
}

const char* themeName(EncounterTheme theme)
{
    switch (theme)
    {
        case ENCOUNTER_GOBLIN: return "goblin";
        case ENCOUNTER_UNDEAD: return "undead";
        case ENCOUNTER_ABERRATION: return "aberration";
        case ENCOUNTER_SPIDER: return "spider";
        default: return "unknown";
    }
}

void writeCaptures(const DungeonRoom& room, const char* directory)
{
    std::string prefix = directory;
    if (!prefix.empty() && prefix.back() != '/' && prefix.back() != '\\')
        prefix += '/';
    static constexpr EncounterTheme THEMES[4] = {
        ENCOUNTER_GOBLIN,
        ENCOUNTER_UNDEAD,
        ENCOUNTER_ABERRATION,
        ENCOUNTER_SPIDER
    };
    for (EncounterTheme theme : THEMES)
        for (uint8_t state = 0; state < 3; ++state)
        {
            DungeonRoom capture = room;
            capture.npcSpawn.puzzleState = state == 0
                ? RIDDLE_ROOM_UNSOLVED
                : (state == 1 ? RIDDLE_ROOM_DOOR_OPENING
                              : RIDDLE_ROOM_COMPLETE);
            check(isRiddlemanExitLocked(
                      capture,
                      static_cast<Direction>(capture.npcSpawn.lockedExitDirection)) ==
                      (state != 2),
                  "capture lock state");
            renderStudy(capture, theme);
            writeRaw(prefix + "bertram-" + themeName(theme) + "-" +
                     (state == 0 ? "closed" :
                      (state == 1 ? "partial" : "open")) + ".rgb565");
        }
}

void verifyOrientation(Direction direction)
{
    DungeonRoom room = makeStudy(direction);
    uint8_t primaryX = 0;
    uint8_t primaryY = 0;
    uint8_t secondaryX = 0;
    uint8_t secondaryY = 0;
    check(getRiddlemanBossDoorTiles(
              room, direction,
              primaryX, primaryY, secondaryX, secondaryY),
          "double door geometry");
    check(room.connectionCount == 2,
          "double leaf does not add a graph connection");
    check(room.map.tiles[primaryY][primaryX] == TILE_DOOR &&
          room.map.tiles[secondaryY][secondaryX] == TILE_DOOR,
          "both boss leaves are doors");

    int inwardX = 0;
    int inwardY = 0;
    inward(direction, inwardX, inwardY);
    for (uint8_t depth = 1; depth <= 5; ++depth)
    {
        check(room.map.tiles[primaryY + inwardY * depth]
                            [primaryX + inwardX * depth] == TILE_FLOOR,
              "primary hallway lane");
        check(room.map.tiles[secondaryY + inwardY * depth]
                            [secondaryX + inwardX * depth] == TILE_FLOOR,
              "secondary hallway lane");

        const int sideX = direction == DIR_NORTH || direction == DIR_SOUTH
            ? 1 : 0;
        const int sideY = direction == DIR_WEST || direction == DIR_EAST
            ? 1 : 0;
        const int lowX = primaryX < secondaryX ? primaryX : secondaryX;
        const int lowY = primaryY < secondaryY ? primaryY : secondaryY;
        const int highX = primaryX > secondaryX ? primaryX : secondaryX;
        const int highY = primaryY > secondaryY ? primaryY : secondaryY;
        check(room.map.tiles[lowY + inwardY * depth - sideY]
                            [lowX + inwardX * depth - sideX] == TILE_WALL,
              "first solid hallway wall");
        check(room.map.tiles[highY + inwardY * depth + sideY]
                            [highX + inwardX * depth + sideX] == TILE_WALL,
              "second solid hallway wall");
    }

    const RoomConnection entry = connectionFor(opposite(direction));
    int entryInwardX = 0;
    int entryInwardY = 0;
    inward(opposite(direction), entryInwardX, entryInwardY);
    const int startX = entry.x + entryInwardX;
    const int startY = entry.y + entryInwardY;
    check(reachable(
              room, startX, startY,
              primaryX + inwardX, primaryY + inwardY),
          "primary door approach reachable");
    check(reachable(
              room, startX, startY,
              secondaryX + inwardX, secondaryY + inwardY),
          "secondary door approach reachable");

    bool bertramAccessible = false;
    static constexpr int8_t DX[4] = {1, 0, -1, 0};
    static constexpr int8_t DY[4] = {0, 1, 0, -1};
    for (uint8_t index = 0; index < 4; ++index)
    {
        const int x = room.npcSpawn.x + DX[index];
        const int y = room.npcSpawn.y + DY[index];
        if (x > 0 && x < ROOM_WIDTH - 1 && y > 0 && y < ROOM_HEIGHT - 1 &&
            walkable(room.map.tiles[y][x]) &&
            reachable(room, startX, startY, x, y))
            bertramAccessible = true;
    }
    check(bertramAccessible, "Bertram remains interactable");
    check(renderStudy(room, ENCOUNTER_UNDEAD) != 0,
          "orientation artwork renders");

    installStudy(room, ENCOUNTER_UNDEAD);
    Entity* diagonalActor = getPlayerEntity(
        dungeon.entities, dungeon.entityCount);
    check(diagonalActor != nullptr, "diagonal collision actor");
    const int sideX = direction == DIR_NORTH || direction == DIR_SOUTH ? 1 : 0;
    const int sideY = direction == DIR_WEST || direction == DIR_EAST ? 1 : 0;
    const int lowX = primaryX < secondaryX ? primaryX : secondaryX;
    const int lowY = primaryY < secondaryY ? primaryY : secondaryY;
    diagonalActor->x = static_cast<uint8_t>(lowX + inwardX * 6 - sideX);
    diagonalActor->y = static_cast<uint8_t>(lowY + inwardY * 6 - sideY);
    const int targetX = lowX + inwardX * 5;
    const int targetY = lowY + inwardY * 5;
    bool roomChanged = false;
    check(!tryMovePlayerAuthoritative(
              dungeon, SINGLE_PLAYER_ID,
              directionForDelta(
                  targetX - diagonalActor->x,
                  targetY - diagonalActor->y),
              false, roomChanged),
          "hallway wall prevents diagonal corner clipping");

    check(handleCurrentBertramRiddleResult(false),
          "incorrect answer resolves normally");
    check(dungeon.rooms[0].npcSpawn.puzzleState == RIDDLE_ROOM_UNSOLVED &&
          isRiddlemanExitLocked(dungeon.rooms[0], direction) &&
          dungeon.entityCount == 2,
          "incorrect answer leaves closed doors and no reward");

    installStudy(room, ENCOUNTER_UNDEAD);

    Direction found = DIR_NORTH;
    check(getCurrentRiddlemanExitDirectionAt(
              primaryX, primaryY, found) && found == direction,
          "primary leaf resolves locked direction");
    check(getCurrentRiddlemanExitDirectionAt(
              secondaryX, secondaryY, found) && found == direction,
          "secondary leaf resolves locked direction");
    check(getCurrentPuzzleExitDirectionAt(
              primaryX, primaryY, found) && found == direction,
          "primary leaf uses puzzle interaction");
    check(getCurrentPuzzleExitDirectionAt(
              secondaryX, secondaryY, found) && found == direction,
          "secondary leaf uses puzzle interaction");
    check(!tryUnlockCurrentRiddleExit(direction),
          "unsolved riddle locks both leaves");
    const uint8_t entityCountBefore = dungeon.entityCount;
    const RiddleDefinition* definition = getRiddleDefinition(
        dungeon.rooms[0].npcSpawn.riddle.id);
    check(definition != nullptr && openBertramRiddle(dungeon.entities[0]),
          "Bertram riddle menu opens");
    uint8_t correctDisplayIndex = 0;
    while (correctDisplayIndex < 4 &&
           dungeon.rooms[0].npcSpawn.riddle.answerOrder[correctDisplayIndex] !=
               definition->correctAnswerIndex)
        ++correctDisplayIndex;
    check(correctDisplayIndex < 4, "displayed correct answer exists");
    answerActiveBertramRiddle(correctDisplayIndex);
    check(dungeon.rooms[0].npcSpawn.puzzleState ==
              RIDDLE_ROOM_DOOR_OPENING &&
          dungeon.entityCount == entityCountBefore,
          "correct answer awards no puzzle key");
    check(!tryUnlockCurrentRiddleExit(direction),
          "opening leaves remain impassable");
    const uint32_t startedAt = millis();
    initAudio();
    updateCurrentRiddlemanDoorSequence(
        startedAt + RIDDLEMAN_DOOR_PRELUDE_MS);
    check(isSoundPlaying(), "ominous door sound begins once");
    stopSound();
    updateCurrentRiddlemanDoorSequence(
        startedAt + RIDDLEMAN_DOOR_PRELUDE_MS + 1);
    check(!isSoundPlaying(), "door sound does not restart");
    updateCurrentRiddlemanDoorSequence(
        startedAt + RIDDLEMAN_DOOR_PRELUDE_MS +
        RIDDLEMAN_DOOR_OPENING_MS / 2);
    const uint8_t partialFrame = getRiddlemanDoorAnimationFrame(
        dungeon.rooms[0],
        startedAt + RIDDLEMAN_DOOR_PRELUDE_MS +
        RIDDLEMAN_DOOR_OPENING_MS / 2);
    check(partialFrame >= 3 && partialFrame <= 5,
          "door reaches a partial animation frame");
    updateCurrentRiddlemanDoorSequence(
        startedAt + RIDDLEMAN_DOOR_PRELUDE_MS +
        RIDDLEMAN_DOOR_OPENING_MS);
    check(dungeon.rooms[0].npcSpawn.puzzleState == RIDDLE_ROOM_COMPLETE &&
          tryUnlockCurrentRiddleExit(direction),
          "one completed sequence unlocks both leaves");
    const DungeonRoom persistedOpen = dungeon.rooms[0];
    installStudy(persistedOpen, ENCOUNTER_UNDEAD);
    initAudio();
    updateCurrentRiddlemanDoorSequence(millis());
    check(!isSoundPlaying() &&
          dungeon.rooms[0].npcSpawn.puzzleState == RIDDLE_ROOM_COMPLETE,
          "returning to persisted open room does not replay sequence");

    DungeonRoom legacy = room;
    legacy.npcSpawn.puzzleState = RIDDLE_ROOM_LEGACY_KEY_COLLECTED;
    installStudy(legacy, ENCOUNTER_UNDEAD);
    const uint32_t legacyStartedAt = millis();
    updateCurrentRiddlemanDoorSequence(legacyStartedAt);
    check(dungeon.rooms[0].npcSpawn.puzzleState ==
              RIDDLE_ROOM_DOOR_OPENING,
          "legacy collected-key state migrates to door opening");
    updateCurrentRiddlemanDoorSequence(
        legacyStartedAt + RIDDLEMAN_DOOR_PRELUDE_MS +
        RIDDLEMAN_DOOR_OPENING_MS);
    check(dungeon.rooms[0].npcSpawn.puzzleState == RIDDLE_ROOM_COMPLETE,
          "legacy state finishes as an open passage");
    stopSound();

    installStudy(room, ENCOUNTER_UNDEAD);
    Entity* actor = getPlayerEntity(dungeon.entities, dungeon.entityCount);
    check(actor != nullptr, "bypass actor");
    actor->character.characterClass = CLASS_ROGUE;
    check(attemptCurrentRiddlemanDoorBypass(direction, 100) ==
              RIDDLEMAN_BYPASS_SUCCEEDED &&
          dungeon.rooms[0].puzzleBypassed &&
          dungeon.rooms[0].npcSpawn.puzzleState == RIDDLE_ROOM_DOOR_OPENING &&
          isRiddlemanExitLocked(dungeon.rooms[0], direction),
          "lock bypass uses the same opening sequence");
}
}

int main(int argc, char** argv)
{
    try
    {
        verifyOrientation(DIR_NORTH);
        verifyOrientation(DIR_EAST);
        verifyOrientation(DIR_SOUTH);
        verifyOrientation(DIR_WEST);

        const DungeonRoom room = makeStudy(DIR_NORTH);
        uint8_t torchCount = 0;
        uint8_t animatedCount = 0;
        for (int y = 0; y < ROOM_HEIGHT; ++y)
            for (int x = 0; x < ROOM_WIDTH; ++x)
            {
                if (isDungeonTorchTile(room, x, y)) ++torchCount;
                if (isBertramStudyAnimatedTile(room, x, y)) ++animatedCount;
            }
        check(torchCount == 2, "boss gate has two authored torches");
        check(animatedCount >= 12 && animatedCount <= MAX_DIRTY_TILES,
              "lighting animation fits dirty-tile budget");

        std::array<uint32_t, 4> fingerprints{};
        std::array<uint32_t, 4> partialFingerprints{};
        std::array<uint32_t, 4> openFingerprints{};
        static constexpr EncounterTheme THEMES[4] = {
            ENCOUNTER_GOBLIN,
            ENCOUNTER_UNDEAD,
            ENCOUNTER_ABERRATION,
            ENCOUNTER_SPIDER
        };
        for (size_t index = 0; index < fingerprints.size(); ++index)
        {
            fingerprints[index] = renderStudy(room, THEMES[index]);
            DungeonRoom partial = room;
            partial.npcSpawn.puzzleState = RIDDLE_ROOM_DOOR_OPENING;
            partialFingerprints[index] = renderStudy(partial, THEMES[index]);
            DungeonRoom open = room;
            open.npcSpawn.puzzleState = RIDDLE_ROOM_COMPLETE;
            openFingerprints[index] = renderStudy(open, THEMES[index]);
            check(fingerprints[index] != partialFingerprints[index] &&
                  partialFingerprints[index] != openFingerprints[index] &&
                  fingerprints[index] != openFingerprints[index],
                  "closed partial and open doors render distinctly");
        }
        for (size_t first = 0; first < fingerprints.size(); ++first)
            for (size_t second = first + 1;
                 second < fingerprints.size(); ++second)
                check(fingerprints[first] != fingerprints[second],
                      "supported themes render distinctly");

        if (argc > 1)
            writeCaptures(room, argv[1]);

        std::cout << "PASS Bertram study double door, navigation, themes, "
                     "lighting, lock states, and cosmetic rendering ("
                  << static_cast<int>(animatedCount) << " dirty tiles)\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
