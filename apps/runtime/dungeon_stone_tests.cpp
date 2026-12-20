#include "runtime.h"
#include "dungeon/dungeon.h"
#include "dungeon/roomdraw.h"
#include "graphics/dungeonstone.h"
#include "graphics/tiles.h"
#include "data/game.h"
#include <Adafruit_ST7789.h>
#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>

extern Adafruit_ST7789 tft;

namespace {
void check(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

void testVisualSeedAndWeights()
{
    Dungeon& world = dungeon;
    world.roomCount = 2;
    world.bossRoom = 1;
    world.treasureRoom = 1;
    world.riddleRoom = 1;
    world.rooms[0].type = ROOM_ENTRANCE;
    world.rooms[0].dungeonX = 0;
    world.rooms[0].dungeonY = 0;
    world.rooms[0].east = 1;
    world.rooms[1].type = ROOM_BOSS;
    world.rooms[1].dungeonX = 1;
    world.rooms[1].dungeonY = 0;
    world.rooms[1].west = 0;
    const uint32_t seed = dungeonStoneSeed(world);
    const uint32_t roomKey = dungeonStoneRoomKey(world.rooms[0]);
    world.rooms[0].discovered = true;
    world.rooms[0].completed = true;
    world.rooms[0].map.tiles[3][3] = TILE_RUBBLE;
    check(dungeonStoneSeed(world) == seed &&
          dungeonStoneRoomKey(world.rooms[0]) == roomKey,
          "exploration and map changes must not alter stone texture");
    static Dungeon replica{};
    replica.roomCount = world.roomCount;
    replica.bossRoom = world.bossRoom;
    replica.treasureRoom = world.treasureRoom;
    replica.riddleRoom = world.riddleRoom;
    replica.rooms[0] = world.rooms[0];
    replica.rooms[1] = world.rooms[1];
    check(dungeonStoneSeed(replica) == seed,
          "replicated graph must select identical stone textures");
    world.rooms[1].dungeonY = 1;
    check(dungeonStoneSeed(world) != seed,
          "different generated dungeon graph must vary textures");
    world.rooms[1].dungeonY = 0;

    std::array<unsigned, 6> counts{};
    for (uint32_t run = 0; run < 400; ++run)
        for (uint8_t y = 0; y < ROOM_HEIGHT; ++y)
            for (uint8_t x = 0; x < ROOM_WIDTH; ++x) {
                const uint32_t visualSeed = seed ^ (run * 0x9e3779b9u);
                const uint8_t choice = dungeonFloorStoneVariant(
                    visualSeed, roomKey, x, y);
                check(choice == dungeonFloorStoneVariant(
                    visualSeed, roomKey, x, y), "redraw changed floor variant");
                check(dungeonWallStoneVariant(visualSeed, roomKey, x, y) < 3,
                      "wall variant out of range");
                ++counts[choice];
            }
    const unsigned expected[] = {46200, 12600, 8400, 8400, 4200, 4200};
    for (unsigned i = 0; i < counts.size(); ++i)
        check(counts[i] > expected[i] * 9 / 10 &&
              counts[i] < expected[i] * 11 / 10,
              "floor variation deviates from requested weights");
}

void testStoneArtAndRendering()
{
    const EncounterTheme themes[] = {ENCOUNTER_GOBLIN, ENCOUNTER_UNDEAD,
                                     ENCOUNTER_ABERRATION, ENCOUNTER_SPIDER};
    DungeonRoom& room = dungeon.rooms[0];
    dungeon.currentRoom = 0;
    for (unsigned theme = 0; theme < 4; ++theme) {
        dungeon.encounterTheme = themes[theme];
        room.encounterTheme = ENCOUNTER_NONE; // Puzzle-room local theme.
        check(dungeonStoneThemeIndex(dungeon.encounterTheme,
                                    room.encounterTheme) == theme,
              "dungeon theme must govern local unthemed rooms");
        for (unsigned v = 1; v < 6; ++v)
            check(std::memcmp(dungeonFloorTiles[theme][v],
                              dungeonFloorTiles[theme][0],
                              256 * sizeof(uint16_t)) != 0,
                  "floor art variant is identical to plain stone");
        for (unsigned v = 1; v < 3; ++v)
            check(std::memcmp(dungeonWallTiles[theme][v],
                              dungeonWallTiles[theme][0],
                              256 * sizeof(uint16_t)) != 0,
                  "wall art variant is identical to standard masonry");
        unsigned floorLight = 0, wallLight = 0;
        for (unsigned i = 0; i < 256; ++i) {
            floorLight += dungeonFloorTiles[theme][0][i] & 0x7e0;
            wallLight += dungeonWallTiles[theme][0][i] & 0x7e0;
        }
        check(floorLight > wallLight,
              "themed wall art must stay darker than its floor art");
        if (theme != 0)
            check(std::memcmp(dungeonFloorTiles[theme][0],
                              dungeonFloorTiles[0][0],
                              256 * sizeof(uint16_t)) != 0 &&
                  std::memcmp(dungeonWallTiles[theme][0],
                              dungeonWallTiles[0][0],
                              256 * sizeof(uint16_t)) != 0,
                  "theme palettes must differ");

        const uint32_t seed = dungeonStoneSeed(dungeon);
        const uint32_t key = dungeonStoneRoomKey(room);
        for (TileType type : {TILE_FLOOR, TILE_WALL}) {
            room.map.tiles[2][2] = type;
            drawRoomTile(room, 2, 2); // Entrance room uses the same painter.
            const uint16_t* bitmap = type == TILE_FLOOR
                ? dungeonFloorTiles[theme][dungeonFloorStoneVariant(seed, key, 2, 2)]
                : dungeonWallTiles[theme][dungeonWallStoneVariant(seed, key, 2, 2)];
            const uint16_t* frame = tft.getBuffer();
            check(frame != nullptr, "native framebuffer unavailable");
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x)
                    check(frame[(32 + y) * 240 + 32 + x] == bitmap[y * 16 + x],
                          "themed entrance painter used wrong RGB565 tile");
        }
    }
    dungeon.encounterTheme = ENCOUNTER_NONE;
    room.encounterTheme = ENCOUNTER_UNDEAD;
    check(dungeonStoneThemeIndex(dungeon.encounterTheme,
                                room.encounterTheme) == 1,
          "isolated room rendering must use its own theme");
}
}

int main()
{
    try {
        pfme::runtime::initialize(42);
        testVisualSeedAndWeights();
        testStoneArtAndRendering();
        std::cout << "PASS dungeon stone seed, weights, art and framebuffer\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
