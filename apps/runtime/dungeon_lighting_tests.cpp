#include "runtime.h"
#include "data/game.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeonlighting.h"
#include "dungeon/roomdraw.h"
#include "graphics/display.h"
#include "graphics/dungeonart.h"
#include <Adafruit_ST7789.h>
#include <Arduino.h>
#include <array>
#include <iostream>
#include <stdexcept>

extern Adafruit_ST7789 tft;

namespace {
void check(bool ok, const char* message)
{
  if (!ok) throw std::runtime_error(message);
}

DungeonRoom torchRoom()
{
  DungeonRoom room{};
  room.type = ROOM_EMPTY;
  room.encounterTheme = ENCOUNTER_GOBLIN;
  for (int y = 0; y < ROOM_HEIGHT; ++y)
    for (int x = 0; x < ROOM_WIDTH; ++x)
      room.map.tiles[y][x] = TILE_WALL;
  for (int y = 4; y < 10; ++y)
    for (int x = 2; x < 9; ++x)
      room.map.tiles[y][x] = TILE_FLOOR;
  // (4 + 3*3) % 6 == 1: a normal wall torch above open floor.
  room.map.tiles[3][4] = TILE_WALL;
  return room;
}

uint8_t sample(const DungeonRoom& room, EncounterTheme theme,
               uint8_t x, uint8_t y, int px, int py, uint8_t frame = 0)
{
  const DungeonLightTile light = dungeonLightForTile(
      room, theme, x, y, frame, 0);
  return dungeonLightStrengthAt(light, px, py);
}

void testFalloffAndPalettes()
{
  DungeonRoom room = torchRoom();
  check(isDungeonTorchTile(room, 4, 3), "fixture has a real dungeon torch");
  const uint8_t near = sample(room, ENCOUNTER_GOBLIN, 4, 4, 72, 72);
  const uint8_t middle = sample(room, ENCOUNTER_GOBLIN, 4, 5, 72, 88);
  const uint8_t edge = sample(room, ENCOUNTER_GOBLIN, 4, 6, 72, 104);
  check(near > middle && middle > edge && edge > 0 &&
        sample(room, ENCOUNTER_GOBLIN, 4, 8, 72, 136) == 0,
        "torch glow fades gradually over about three tiles");
  const uint16_t stone = 0x7BEF;
  const EncounterTheme themes[] = {ENCOUNTER_GOBLIN, ENCOUNTER_UNDEAD,
      ENCOUNTER_ABERRATION, ENCOUNTER_SPIDER};
  uint16_t shaded[4]{};
  for (int i = 0; i < 4; ++i) {
    const DungeonLightTile light = dungeonLightForTile(
        room, themes[i], 4, 4, 0, 0);
    shaded[i] = shadeDungeonLightPixel(light, stone, 72, 72);
    check(shaded[i] != stone && light.count > 0,
          "each theme lights nearby stone");
  }
  check(shaded[0] != shaded[1] && shaded[1] != shaded[2] &&
        shaded[2] != shaded[3], "four theme palettes remain distinct");
  check(((shaded[0] >> 11) & 31) > (shaded[0] & 31) &&
        (shaded[1] & 31) > ((shaded[1] >> 11) & 31) &&
        (shaded[2] & 31) > ((shaded[2] >> 5) & 63) / 2,
        "amber, cyan and purple light retain their hue");
  const DungeonLightTile unlit = dungeonLightForTile(
      room, ENCOUNTER_GOBLIN, 4, 8, 0, 0);
  check(shadeDungeonLightPixel(unlit, stone, 72, 136) != stone,
        "unlit stone is subtly darkened");
  const int firstFrame = sample(room, ENCOUNTER_GOBLIN, 4, 4, 72, 72, 0);
  const int nextFrame = sample(room, ENCOUNTER_GOBLIN, 4, 4, 72, 72, 1);
  check(firstFrame != nextFrame &&
        (firstFrame > nextFrame ? firstFrame - nextFrame : nextFrame - firstFrame) <= 5,
        "flame-frame flicker is gentle");
}

void testOcclusionAndOverlap()
{
  DungeonRoom room = torchRoom();
  const uint8_t before = sample(room, ENCOUNTER_GOBLIN, 4, 6, 72, 104);
  room.map.tiles[4][4] = TILE_WALL;
  check(sample(room, ENCOUNTER_GOBLIN, 4, 6, 72, 104) == 0,
        "solid wall blocks torch light");
  room.map.tiles[4][4] = TILE_DOOR;
  check(sample(room, ENCOUNTER_GOBLIN, 4, 6, 72, 104) == 0,
        "closed door blocks torch light");
  room.map.tiles[4][4] = TILE_FLOOR;
  check(sample(room, ENCOUNTER_GOBLIN, 4, 6, 72, 104) == before,
        "opening the path restores the glow");
  const uint8_t single = sample(room, ENCOUNTER_GOBLIN, 5, 5, 88, 88);
  room.map.tiles[5][4] = TILE_WALL;
  room.map.tiles[6][4] = TILE_FLOOR; // A second valid wall torch at (4,5).
  check(isDungeonTorchTile(room, 4, 5), "second torch is eligible");
  const uint8_t combined = sample(room, ENCOUNTER_GOBLIN, 5, 5, 88, 88);
  check(combined > single && combined <= 72,
        "overlapping torches brighten with a capped intensity");
}

void testFountainAndDrawing()
{
  DungeonRoom room = torchRoom();
  room.fountain.active = true;
  room.fountain.x = 5;
  room.fountain.y = 5;
  for (int y = 0; y < ROOM_HEIGHT; ++y)
    for (int x = 0; x < ROOM_WIDTH; ++x)
      room.map.tiles[y][x] = TILE_FLOOR; // Fountain-only light fixture.
  const DungeonLightTile fountain = dungeonLightForTile(
      room, ENCOUNTER_SPIDER, 6, 8, 0, 0);
  check(fountain.count > 0 &&
        dungeonLightStrengthAt(fountain, 104, 136) > 0,
        "fountain softly lights stone two tiles from its base");
  const uint16_t color = shadeDungeonLightPixel(fountain, 0x7BEF, 104, 136);
  check((color & 31) > ((color >> 11) & 31),
        "fountain blue is independent of dungeon theme");
  const uint16_t pulseA = shadeDungeonLightPixel(
      dungeonLightForTile(room, ENCOUNTER_SPIDER, 6, 7, 0, 0),
      0x7BEF, 96, 120);
  const uint16_t pulseB = shadeDungeonLightPixel(
      dungeonLightForTile(room, ENCOUNTER_SPIDER, 6, 7, 0, 4),
      0x7BEF, 96, 120);
  check(pulseA != pulseB, "fountain pulse changes gently");

  dungeon.roomCount = 1;
  dungeon.currentRoom = 0;
  dungeon.encounterTheme = ENCOUNTER_GOBLIN;
  dungeon.rooms[0] = torchRoom();
  DungeonRoom& active = dungeon.rooms[0];
  gameState = GAME_TOWN;
  drawRoomTile(active, 4, 4);
  const uint16_t plain = tft.getBuffer()[72 * 240 + 72];
  gameState = GAME_DUNGEON;
  drawRoomTile(active, 4, 4);
  const uint16_t lit = tft.getBuffer()[72 * 240 + 72];
  check(plain != lit, "native dungeon tile painter applies lighting");
  active.map.tiles[4][4] = TILE_BARREL;
  gameState = GAME_TOWN;
  drawRoomTile(active, 4, 4);
  uint16_t ordinary[256]{};
  for (int py = 0; py < 16; ++py)
    for (int px = 0; px < 16; ++px)
      ordinary[py * 16 + px] = tft.getBuffer()[
          (4 * 16 + py) * 240 + 4 * 16 + px];
  gameState = GAME_DUNGEON;
  drawRoomTile(active, 4, 4);
  bool furnishedGlow = false;
  for (int py = 0; py < 16; ++py)
    for (int px = 0; px < 16; ++px)
      if (dungeonBarrel16x16[py * 16 + px] != 0xF81F &&
          ordinary[py * 16 + px] != tft.getBuffer()[
              (4 * 16 + py) * 240 + 4 * 16 + px])
        furnishedGlow = true;
  check(furnishedGlow, "torch light also shades dungeon furniture");
  DungeonRoom copy = active;
  check(sample(copy, ENCOUNTER_GOBLIN, 4, 4, 72, 72) ==
        sample(active, ENCOUNTER_GOBLIN, 4, 4, 72, 72),
        "room transition or copied snapshot retains source geometry");
}

void testDirtyTiles()
{
  dungeon.rooms[0] = torchRoom();
  gameState = GAME_DUNGEON;
  dirtyTileCount = 0;
  requestDungeonTorchAnimationRedraw();
  check(dirtyTileCount > 1 && dirtyTileCount <= MAX_DIRTY_TILES,
        "animated glow uses the bounded dirty tile queue");
  bool sourceMarked = false;
  for (uint8_t i = 0; i < dirtyTileCount; ++i)
    sourceMarked |= dirtyTiles[i].x == 4 && dirtyTiles[i].y == 3;
  check(sourceMarked, "flame tile keeps redraw priority");
}

std::array<uint16_t, 256> captureTile(int x, int y)
{
  std::array<uint16_t, 256> pixels{};
  for (int py = 0; py < 16; ++py)
    for (int px = 0; px < 16; ++px)
      pixels[py * 16 + px] = tft.getBuffer()[
          (y * 16 + py) * 240 + x * 16 + px];
  return pixels;
}

void testEnvironmentalFrames()
{
  gameState = GAME_DUNGEON;
  dungeon.roomCount = 1;
  dungeon.currentRoom = 0;
  for (EncounterTheme theme : {ENCOUNTER_UNDEAD, ENCOUNTER_ABERRATION,
                               ENCOUNTER_SPIDER}) {
    DungeonRoom& room = dungeon.rooms[0];
    const DungeonRoom emptyRoom{};
    room = emptyRoom;
    room.type = ROOM_ENTRANCE;
    room.encounterTheme = theme;
    dungeon.encounterTheme = theme;
    for (int y = 0; y < ROOM_HEIGHT; ++y)
      for (int x = 0; x < ROOM_WIDTH; ++x)
        room.map.tiles[y][x] = TILE_FLOOR;
    room.map.tiles[4][4] = TILE_ENTRANCE_DECOR_WALL;
    drawRoomTile(room, 4, 4);
    const auto first = captureTile(4, 4);
    delay(450);
    drawRoomTile(room, 4, 4);
    check(first != captureTile(4, 4),
          "theme decoration changes in short nonblocking frames");
  }

  dungeon.encounterTheme = ENCOUNTER_GOBLIN;
  dungeon.rooms[0] = torchRoom();
  DungeonRoom& room = dungeon.rooms[0];
  drawRoomTile(room, 4, 3);
  const auto ember = captureTile(4, 3);
  delay(450);
  drawRoomTile(room, 4, 3);
  check(ember != captureTile(4, 3),
        "torch embers drift between frames");

  room.fountain.active = true;
  room.fountain.x = 5;
  room.fountain.y = 5;
  drawRoomTile(room, 5, 5);
  const auto water = captureTile(5, 5);
  delay(450);
  drawRoomTile(room, 5, 5);
  check(water != captureTile(5, 5),
        "fountain flow and ripple highlights animate");
}
}

int main()
{
  try {
    pfme::runtime::initialize(91);
    testFalloffAndPalettes();
    testOcclusionAndOverlap();
    testFountainAndDrawing();
    testDirtyTiles();
    testEnvironmentalFrames();
    std::cout << "PASS localized dungeon lighting\n";
  } catch (const std::exception& error) {
    std::cerr << "FAIL " << error.what() << '\n';
    return 1;
  }
}
