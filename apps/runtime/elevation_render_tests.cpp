#include "runtime.h"
#include "data/game.h"
#include "dungeon/dungeon.h"
#include "dungeon/elevation.h"
#include "dungeon/roomdraw.h"
#include "graphics/dungeonelevationart.h"
#include "map/search.h"
#include <Adafruit_ST7789.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

extern Adafruit_ST7789 tft;

namespace {
void check(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

void baseRoom()
{
    dungeon.roomCount = 1;
    dungeon.currentRoom = 0;
    dungeon.encounterTheme = ENCOUNTER_GOBLIN;
    DungeonRoom& room = dungeon.rooms[0];
    room = DungeonRoom{};
    room.type = ROOM_EMPTY;
    room.encounterTheme = ENCOUNTER_GOBLIN;
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            room.map.tiles[y][x] = (x == 0 || y == 0 ||
                x == ROOM_WIDTH - 1 || y == ROOM_HEIGHT - 1)
                ? TILE_WALL : TILE_FLOOR;
    gameState = GAME_DUNGEON;
}

void set(int x, int y, uint8_t level, ElevationTransition transition = ELEVATION_FLAT,
         Direction uphill = DIR_NORTH)
{
    check(setTileElevation(dungeon.rooms[0].map, x, y, level, transition, uphill),
          "fixture elevation rejected");
}

void fixture(int index)
{
    baseRoom();
    switch (index) {
        case 0: // Raised platform and east-facing stairs.
            for (int y = 4; y <= 8; ++y)
                for (int x = 6; x <= 10; ++x) set(x, y, 2);
            for (int y = 5; y <= 7; ++y) set(5, y, 0, ELEVATION_STAIRS, DIR_EAST);
            break;
        case 1: // Broad gentle incline, with flat rest at the top.
            for (int y = 2; y <= 11; ++y)
                for (int x = 2; x <= 11; ++x)
                    set(x, y, x >= 9 ? 3 : static_cast<uint8_t>((x - 2) / 2),
                        x >= 9 ? ELEVATION_FLAT : ELEVATION_GENTLE_SLOPE,
                        x >= 9 ? DIR_NORTH : DIR_EAST);
            break;
        case 2: // Steep south-facing slope over three elevations.
            for (int y = 3; y <= 10; ++y)
                for (int x = 3; x <= 11; ++x)
                    set(x, y, static_cast<uint8_t>((y - 3) / 2),
                        ELEVATION_STEEP_SLOPE, DIR_SOUTH);
            break;
        case 3: // One-tile 20-foot face and corner shading.
            for (int y = 4; y <= 8; ++y)
                for (int x = 5; x <= 9; ++x) set(x, y, 4);
            for (int x = 5; x <= 9; ++x)
                set(x, 8, 4, ELEVATION_VERTICAL_FACE, DIR_NORTH);
            break;
        case 4: // Sunken chamber with an elevated perimeter.
            for (int y = 2; y <= 11; ++y)
                for (int x = 2; x <= 12; ++x) set(x, y, 2);
            for (int y = 5; y <= 8; ++y)
                for (int x = 5; x <= 9; ++x) set(x, y, 0);
            break;
        case 5: // Entire walkable room slopes north across level bands.
            for (int y = 1; y < ROOM_HEIGHT - 1; ++y)
                for (int x = 1; x < ROOM_WIDTH - 1; ++x)
                    set(x, y, static_cast<uint8_t>((ROOM_HEIGHT - 2 - y) / 3),
                        ELEVATION_GENTLE_SLOPE, DIR_NORTH);
            break;
    }
}

void preview(const std::string& path)
{
    drawRoom(dungeon.rooms[0]);
    const uint16_t* frame = tft.getBuffer();
    check(frame != nullptr, "native framebuffer unavailable");
    std::ofstream out(path, std::ios::binary);
    check(out.good(), "cannot create visual preview");
    out << "P6\n240 240\n255\n";
    for (int i = 0; i < 240 * 240; ++i) {
        const uint16_t p = frame[i];
        const char rgb[3] = {
            static_cast<char>(((p >> 11) & 31) * 255 / 31),
            static_cast<char>(((p >> 5) & 63) * 255 / 63),
            static_cast<char>((p & 31) * 255 / 31)};
        out.write(rgb, 3);
    }
}

void testArt()
{
    RoomMap map{};
    const uint16_t stone = 0x8410;
    check(!dungeonElevationArtNeeded(map, 4, 4), "flat art changed");
    check(dungeonElevationArtPixel(map, 4, 4, 7, 7, stone, false) == stone,
          "flat pixel changed");
    for (uint8_t level = 0; level <= 4; ++level) {
        setTileElevation(map, 4, 4, level);
        check(dungeonElevationArtPixel(map, 4, 4, 7, 7, stone, false) >= stone,
              "higher floor not distinguishable");
    }
    const ElevationTransition types[] = {ELEVATION_STAIRS,
        ELEVATION_GENTLE_SLOPE, ELEVATION_STEEP_SLOPE, ELEVATION_VERTICAL_FACE};
    const Direction directions[] = {DIR_NORTH, DIR_EAST, DIR_SOUTH, DIR_WEST};
    for (auto type : types) {
      uint32_t orientationHashes[4] = {};
      for (int orientation = 0; orientation < 4; ++orientation) {
        const Direction direction = directions[orientation];
        setTileElevation(map, 4, 4, 2, type, direction);
        unsigned differences = 0;
        for (int py = 0; py < 16; ++py)
            for (int px = 0; px < 16; ++px)
            {
                const uint16_t color = dungeonElevationArtPixel(map, 4, 4,
                    px, py, stone, false);
                differences += color != stone;
                orientationHashes[orientation] = orientationHashes[orientation] *
                    33u + color;
            }
        check(differences > 40, "transition orientation lacks artwork");
      }
      check(orientationHashes[0] != orientationHashes[1] &&
            orientationHashes[0] != orientationHashes[2] &&
            orientationHashes[1] != orientationHashes[3],
            "terrain artwork ignores uphill direction");
    }
    setTileElevation(map, 4, 4, 4, ELEVATION_VERTICAL_FACE, DIR_NORTH);
    setTileElevation(map, 4, 3, 0);
    setTileElevation(map, 3, 4, 0);
    check(dungeonElevationArtPixel(map, 4, 4, 0, 0, stone, false) !=
          dungeonElevationArtPixel(map, 4, 4, 7, 7, stone, false),
          "platform corner not shaded");
    setTileElevation(map, 5, 4, 4, ELEVATION_VERTICAL_FACE, DIR_NORTH);
    check(dungeonElevationArtPixel(map, 4, 4, 15, 7, stone, false) ==
          dungeonElevationArtPixel(map, 5, 4, 0, 7, stone, false),
          "continuous ledge gained a side boundary");
}

void testRenderer()
{
    for (int i = 0; i < 6; ++i) {
        fixture(i);
        uint32_t themeHashes[4] = {};
        int themeIndex = 0;
        for (EncounterTheme theme : {ENCOUNTER_GOBLIN, ENCOUNTER_UNDEAD,
                                     ENCOUNTER_ABERRATION, ENCOUNTER_SPIDER}) {
            dungeon.encounterTheme = theme;
            drawRoomTile(dungeon.rooms[0], 6, 6);
            const uint16_t* frame = tft.getBuffer();
            check(frame != nullptr, "theme render failed");
            for (int py = 0; py < 16; ++py)
                for (int px = 0; px < 16; ++px)
                    themeHashes[themeIndex] = themeHashes[themeIndex] * 33u +
                        frame[(6 * 16 + py) * 240 + 6 * 16 + px];
            ++themeIndex;
        }
        check(themeHashes[0] != themeHashes[1] &&
              themeHashes[1] != themeHashes[2] &&
              themeHashes[2] != themeHashes[3],
              "elevation lost dungeon theme palette");
    }
    fixture(0);
    tft.fillScreen(0x1234);
    drawRoomTile(dungeon.rooms[0], 6, 6);
    check(tft.getBuffer()[1 * 240 + 1] == 0x1234,
          "dirty redraw touched another tile");
    check(tft.getBuffer()[6 * 16 * 240 + 6 * 16] != 0x1234,
          "dirty redraw omitted elevated tile");
    const uint16_t lit = tft.getBuffer()[(6 * 16 + 8) * 240 + 6 * 16 + 8];
    gameState = GAME_TOWN;
    drawRoomTile(dungeon.rooms[0], 6, 6);
    const uint16_t unlit = tft.getBuffer()[(6 * 16 + 8) * 240 + 6 * 16 + 8];
    check(lit != unlit, "dungeon light no longer shades elevated stone");
    gameState = GAME_DUNGEON;
    SearchOutcome observed;
    observed.result = SearchResult::EMPTY;
    observed.elevationFeet = 15;
    observed.elevationTransition = ELEVATION_STEEP_SLOPE;
    observed.elevationUphill = DIR_EAST;
    char message[128];
    formatSearchOutcomeMessage(observed, message, sizeof(message));
    check(std::string(message).find("15 ft. Steep slope - uphill east") !=
          std::string::npos, "compact terrain inspection missing");
}
}

int main(int argc, char** argv)
{
    try {
        pfme::runtime::initialize(42);
        testArt();
        testRenderer();
        if (argc == 2) {
            const char* names[] = {"platform", "gentle", "steep",
                "vertical", "sunken", "sloped_room"};
            for (int i = 0; i < 6; ++i) {
                fixture(i);
                preview(std::string(argv[1]) + "/" + names[i] + ".ppm");
            }
        }
        std::cout << "PASS elevation art, themes, fixtures, inspection and dirty redraw\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
