#include "runtime.h"
#include "data/game.h"
#include "dungeon/dungeon.h"
#include "dungeon/roomgen.h"
#include "dungeon/roomdecor.h"
#include "dungeon/roomdraw.h"
#include "dungeon/furniture.h"
#include <Adafruit_ST7789.h>
#include <Arduino.h>
#include <iostream>
#include <stdexcept>

extern Adafruit_ST7789 tft;

namespace {
void check(bool ok, const char* message)
{
  if (!ok) throw std::runtime_error(message);
}

bool nearWall(const DungeonRoom& room, int x, int y)
{
  return room.map.tiles[y - 1][x] == TILE_WALL ||
      room.map.tiles[y + 1][x] == TILE_WALL ||
      room.map.tiles[y][x - 1] == TILE_WALL ||
      room.map.tiles[y][x + 1] == TILE_WALL;
}

void testFurniture()
{
  DungeonRoom room{};
  room.type = ROOM_EMPTY;
  room.shape = SHAPE_SQUARE;
  room.encounterTheme = ENCOUNTER_GOBLIN;
  randomSeed(177);
  generateRoom(room, 5);
  room.map.tiles[2][2] = TILE_ENEMY_START;
  unsigned placed = populateDungeonFurniture(room, 0, 0, 99, 99);
  check(placed >= 2 && placed <= 5 && validateRoomConnectivity(room),
        "mixed wall-side storage cluster and connected floor");
  unsigned barrels = 0, crates = 0, occupied = 0;
  int firstX = -1, firstY = -1;
  for (const DungeonFurnitureInstance& item : room.furniture) {
    if (item.type == FURNITURE_NONE) continue;
    ++occupied;
    barrels += item.type == FURNITURE_BARREL;
    crates += item.type == FURNITURE_CRATE;
    check(item.x > 0 && item.y > 0 &&
          (item.x > 3 || item.y > 3),
          "furniture does not crowd an encounter spawn");
    if (firstX < 0) { firstX = item.x; firstY = item.y; }
    const int distance = (item.x > firstX ? item.x - firstX : firstX - item.x) +
        (item.y > firstY ? item.y - firstY : firstY - item.y);
    check(distance <= 3, "furniture stays in a small related cluster");
    bool accessible = false;
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx)
        if ((dx == 0) != (dy == 0) &&
            room.map.tiles[item.y + dy][item.x + dx] == TILE_FLOOR)
          accessible = true;
    check(accessible, "each furnishing retains an adjacent approach tile");
  }
  check(occupied == placed && barrels && crates,
        "same cluster contains both barrels and crates");
  room.type = ROOM_PUZZLE;
  check(populateDungeonFurniture(room, 0, 0, 0, 0) == 0,
        "puzzle room mechanisms are excluded from random furniture");
  room.type = ROOM_ENTRANCE;
  check(populateDungeonFurniture(room, 0, 0, 0, 0) == 0,
        "safe entrance receives no blocking furniture");
}

void testEntranceGroups()
{
  for (EncounterTheme theme : {ENCOUNTER_GOBLIN, ENCOUNTER_UNDEAD,
                               ENCOUNTER_ABERRATION, ENCOUNTER_SPIDER}) {
    DungeonRoom room{};
    room.type = ROOM_ENTRANCE;
    room.encounterTheme = theme;
    room.east = 1;
    populateRoomConnections(room);
    randomSeed(612 + theme);
    generateRoom(room, 1);
    unsigned markers = 0;
    for (int y = 0; y < ROOM_HEIGHT; ++y)
      for (int x = 0; x < ROOM_WIDTH; ++x)
        markers += room.map.tiles[y][x] == TILE_ENTRANCE_DECOR_WALL;
    check(markers >= 3 && markers <= 7 && validateRoomConnectivity(room),
          "entrance has sparse wall clusters and a connected path");
    check(room.map.tiles[ENTRANCE_PLAYER_START_Y]
                        [ENTRANCE_PLAYER_START_X] == TILE_FLOOR &&
          placeHealingFountain(room),
          "spawn and healing fountain remain usable");
    uint8_t x = 0, y = 0;
    check(getRoomEntryPosition(room, ENTRY_EAST, x, y),
          "entrance door remains reachable");
  }
}

void testOrdinaryDecor()
{
  static Dungeon replicaWorld;
  unsigned overall = 0;
  for (EncounterTheme theme : {ENCOUNTER_GOBLIN, ENCOUNTER_UNDEAD,
                               ENCOUNTER_ABERRATION, ENCOUNTER_SPIDER}) {
    unsigned themeCount = 0;
    for (uint8_t run = 0; run < 12; ++run) {
      DungeonRoom room{};
      room.type = ROOM_EMPTY;
      room.shape = SHAPE_SQUARE;
      room.dungeonX = run;
      room.encounterTheme = theme;
      generateRoom(room, 6);
      dungeon.roomCount = 1;
      dungeon.encounterTheme = theme;
      dungeon.rooms[0] = room;
      DungeonRoom replica = room;
      replicaWorld.roomCount = 1;
      replicaWorld.encounterTheme = theme;
      replicaWorld.rooms[0] = replica;
      unsigned count = 0;
      for (uint8_t y = 0; y < ROOM_HEIGHT; ++y)
        for (uint8_t x = 0; x < ROOM_WIDTH; ++x) {
          const uint16_t* sprite = ordinaryRoomDecoration(
              dungeon, room, x, y);
          check(sprite == ordinaryRoomDecoration(
                    replicaWorld, replicaWorld.rooms[0], x, y),
                "replicated room has identical decoration positions and art");
          if (!sprite) continue;
          ++count;
          check(room.map.tiles[y][x] == TILE_WALL ||
                room.map.tiles[y][x] == TILE_FLOOR,
                "dressing does not replace mechanisms or objects");
          if (room.map.tiles[y][x] == TILE_FLOOR)
            check(x > 0 && x < ROOM_WIDTH - 1 &&
                  y > 0 && y < ROOM_HEIGHT - 1 && nearWall(room, x, y),
                  "floor dressing stays against wall-side stone");
          if (run == 0 && count == 1) {
            drawRoomTile(room, x, y);
            const uint16_t* framebuffer = tft.getBuffer();
            bool visible = false;
            for (int py = 0; py < 16; ++py)
              for (int px = 0; px < 16; ++px)
                if (sprite[py * 16 + px] != 0xF81F &&
                    framebuffer[(y * 16 + py) * 240 + x * 16 + px] ==
                        sprite[py * 16 + px])
                  visible = true;
            check(visible, "selected decoration renders in the native frame");
          }
        }
      check(count <= 24, "ordinary room dressing stays sparse");
      themeCount += count;
    }
    check(themeCount > 0, "every theme furnishes some ordinary rooms");
    overall += themeCount;
  }
  check(overall > 40, "small clusters appear over varied dungeon runs");
  dungeon.rooms[0].type = ROOM_PUZZLE;
  check(ordinaryRoomDecoration(dungeon, dungeon.rooms[0], 0, 1) == nullptr,
        "puzzle room avoids ordinary visual dressing");
}
}

int main()
{
  try {
    pfme::runtime::initialize(77);
    testFurniture();
    testEntranceGroups();
    testOrdinaryDecor();
    std::cout << "PASS clustered furniture, safe entrances and synced dressing\n";
  } catch (const std::exception& error) {
    std::cerr << "FAIL " << error.what() << '\n';
    return 1;
  }
}
