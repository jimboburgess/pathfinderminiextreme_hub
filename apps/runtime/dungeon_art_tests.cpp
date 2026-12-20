#include "runtime.h"
#include "data/game.h"
#include "dungeon/dungeon.h"
#include "dungeon/furniture.h"
#include "dungeon/roomdraw.h"
#include "graphics/dungeonart.h"
#include "graphics/tiles.h"
#include <Adafruit_ST7789.h>
#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>

extern Adafruit_ST7789 tft;

namespace {
void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

std::array<uint16_t, 256> capture(int tileX, int tileY)
{
    std::array<uint16_t, 256> image{};
    const uint16_t* frame = tft.getBuffer();
    check(frame != nullptr, "native framebuffer unavailable");
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
            image[y * 16 + x] = frame[(tileY * 16 + y) * 240 + tileX * 16 + x];
    return image;
}

void checkOverlay(const std::array<uint16_t, 256>& rendered,
                  const uint16_t* sprite)
{
    unsigned opaque = 0, transparent = 0;
    for (int i = 0; i < 256; ++i) {
        if (sprite[i] == 0xF81F) { ++transparent; continue; }
        check(rendered[i] == sprite[i], "sprite pixel missing from room render");
        ++opaque;
    }
    check(opaque >= 8 && transparent >= 8,
          "furniture/decor must retain a recognizable transparent silhouette");
}

void testFurnitureArt(DungeonRoom& room)
{
    struct Furnishing { TileType tile; const uint16_t* sprite; };
    const Furnishing furnishings[] = {
        {TILE_CRATE, dungeonCrate16x16},
        {TILE_BARREL, dungeonBarrel16x16},
        {TILE_WOODEN_CHAIR, dungeonChair16x16},
        {TILE_WOODEN_DRAWERS, dungeonDrawers16x16},
        {TILE_BARREL_DEBRIS, dungeonBarrelDebris16x16},
    };
    room.type = ROOM_EMPTY;
    for (const Furnishing& item : furnishings) {
        room.map.tiles[5][5] = item.tile;
        drawRoomTile(room, 5, 5);
        const auto first = capture(5, 5);
        checkOverlay(first, item.sprite);
        drawRoomTile(room, 5, 5);
        check(capture(5, 5) == first, "furniture redraw changed its appearance");
    }
    check(chestclosed[0] == 0xF81F &&
          std::memcmp(chestclosed, chestopenwith, 512) != 0 &&
          std::memcmp(chestopenwith, chestopenwithout, 512) != 0,
          "closed, treasure-filled and empty chests need distinct transparent art");
    room.map.tiles[5][5] = TILE_WOODEN_CHAIR;
    room.furniture[0].type = FURNITURE_WOODEN_CHAIR;
    room.furniture[0].x = 5;
    room.furniture[0].y = 5;
    room.furniture[0].mimicDisguised = false;
    drawRoomTile(room, 5, 5);
    const auto ordinary = capture(5, 5);
    room.furniture[0].mimicDisguised = true;
    drawRoomTile(room, 5, 5);
    check(capture(5, 5) == ordinary,
          "disguised Mimic must render exactly like ordinary furniture");
}

void testThemedEntranceArt(DungeonRoom& room)
{
    struct ThemeSprites {
        EncounterTheme theme;
        const uint16_t* wall;
        const uint16_t* floor;
    };
    const ThemeSprites cases[] = {
        {ENCOUNTER_GOBLIN, dungeonShield16x16, dungeonJunkAlt16x16},
        {ENCOUNTER_UNDEAD, dungeonBones16x16, dungeonSkull16x16},
        {ENCOUNTER_ABERRATION, dungeonGrowth16x16, dungeonSlimeAlt16x16},
        {ENCOUNTER_SPIDER, dungeonClaws16x16, dungeonClawsAlt16x16},
    };
    room.type = ROOM_ENTRANCE;
    room.map.tiles[1][1] = TILE_ENTRANCE_DECOR_WALL;
    room.map.tiles[2][1] = TILE_FLOOR;
    for (const ThemeSprites& entry : cases) {
        dungeon.encounterTheme = entry.theme;
        room.encounterTheme = entry.theme;
        drawRoomTile(room, 1, 1); // Existing wall marker placement.
        checkOverlay(capture(1, 1), entry.wall);
        drawRoomTile(room, 1, 2); // Existing adjacent-floor placement.
        // Aberration's established one-pixel pulse may overlay the puddle.
        if (entry.theme != ENCOUNTER_ABERRATION)
            checkOverlay(capture(1, 2), entry.floor);
        const auto first = capture(1, 2);
        drawRoomTile(room, 1, 2);
        check(capture(1, 2) == first,
              "themed entrance decoration changed on immediate redraw");
    }
    check(std::memcmp(dungeonJunk16x16, dungeonJunkAlt16x16, 512) != 0 &&
          std::memcmp(dungeonBones16x16, dungeonBonesAlt16x16, 512) != 0 &&
          std::memcmp(dungeonGrowth16x16, dungeonGrowthEye16x16, 512) != 0 &&
          std::memcmp(dungeonSlime16x16, dungeonSlimeAlt16x16, 512) != 0 &&
          std::memcmp(dungeonWeb16x16, dungeonWebAlt16x16, 512) != 0 &&
          std::memcmp(dungeonEggSac16x16, dungeonEggSacAlt16x16, 512) != 0,
          "selected entrance decorations need distinct variations");
}
}

int main()
{
    try {
        pfme::runtime::initialize(77);
        dungeon.roomCount = 1;
        dungeon.currentRoom = 0;
        DungeonRoom& room = dungeon.rooms[0];
        testFurnitureArt(room);
        testThemedEntranceArt(room);
        std::cout << "PASS transparent furniture, Mimic disguise and themed entrance art\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
