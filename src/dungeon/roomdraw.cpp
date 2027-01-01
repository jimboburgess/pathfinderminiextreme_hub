//
// Created by james on 7/12/2026.
//

#include "roomdraw.h"
#include <Adafruit_ST7789.h>
#include "config.h"
#include "graphics/display.h"
#include "graphics/tiles.h"
#include "graphics/dungeonstone.h"
#include "graphics/dungeonelevationart.h"
#include "graphics/dungeonart.h"
#include "roomdecor.h"
#include "dungeonlighting.h"
#include "graphics/elementalvisual.h"
#include "graphics/torchflame.h"
#include "characters/sheet.h"
#include "input/inventorymenu.h"
#include "input/menu.h"
#include "traps.h"
#include "fountain.h"
#include "roomgen.h"
#include "numbertilepuzzle.h"
#include "brazierpuzzle.h"
#include "bellpuzzle.h"
#include "riddlepuzzle.h"
#include "data/entityspawn.h"

extern Adafruit_ST7789 tft;

constexpr uint16_t COLOR_WALL = 0x7BEF;   // Medium Gray
constexpr uint16_t COLOR_FLOOR = 0xC618;  // Light Gray
constexpr uint16_t COLOR_VOID = ST77XX_BLACK;

namespace
{
DungeonLightTile lightFor(const DungeonRoom& room, int tileX, int tileY)
{
  const EncounterTheme theme = dungeon.encounterTheme == ENCOUNTER_NONE
      ? room.encounterTheme : dungeon.encounterTheme;
  return dungeonLightForTile(room, theme,
      static_cast<uint8_t>(tileX), static_cast<uint8_t>(tileY),
      getCurrentTorchAnimationFrame(0),
      static_cast<uint8_t>((millis() / 450u) & 7u));
}

void drawLitBitmap(const DungeonRoom& room, int tileX, int tileY,
                   const uint16_t* bitmap, bool terrain = false)
{
  const int x = tileX * TILE_SIZE, y = tileY * TILE_SIZE;
  const DungeonElevationArtTile elevationArt = terrain
      ? prepareDungeonElevationArt(room.map, tileX, tileY)
      : DungeonElevationArtTile{};
  const bool elevated = elevationArt.needed;
  if (gameState != GAME_DUNGEON && !elevated) {
    tft.drawRGBBitmap(x, y, bitmap, TILE_SIZE, TILE_SIZE);
    return;
  }
  const bool lit = gameState == GAME_DUNGEON;
  const DungeonLightTile light = lit ? lightFor(room, tileX, tileY)
                                     : DungeonLightTile{};
  uint16_t pixels[TILE_SIZE * TILE_SIZE];
  for (int py = 0; py < TILE_SIZE; ++py)
    for (int px = 0; px < TILE_SIZE; ++px) {
      const int index = py * TILE_SIZE + px;
      uint16_t color = pgm_read_word(&bitmap[index]);
      if (elevated)
        color = dungeonElevationArtPixel(elevationArt, tileX, tileY,
                                         px, py, color,
                                         room.map.tiles[tileY][tileX] == TILE_WALL ||
                                         room.map.tiles[tileY][tileX] == TILE_ENTRANCE_DECOR_WALL);
      pixels[index] = lit ? shadeDungeonLightPixel(light, color, x + px, y + py)
                          : color;
    }
  tft.drawRGBBitmap(x, y, pixels, TILE_SIZE, TILE_SIZE);
}

void drawLitSprite(const DungeonRoom& room, int tileX, int tileY,
                   const uint16_t* sprite)
{
  const int x = tileX * TILE_SIZE, y = tileY * TILE_SIZE;
  if (gameState != GAME_DUNGEON) {
    drawSpriteTransparent(x, y, sprite);
    return;
  }
  const DungeonLightTile light = lightFor(room, tileX, tileY);
  tft.startWrite();
  for (int py = 0; py < TILE_SIZE; ++py)
    for (int px = 0; px < TILE_SIZE; ++px) {
      const uint16_t color = pgm_read_word(&sprite[py * TILE_SIZE + px]);
      if (color != 0xF81F)
        tft.writePixel(x + px, y + py,
            shadeDungeonLightPixel(light, color, x + px, y + py));
    }
  tft.endWrite();
}

const uint16_t* floorStone(const DungeonRoom& room, int tileX, int tileY)
{
  return dungeonFloorTiles[dungeonStoneThemeIndex(
      dungeon.encounterTheme, room.encounterTheme)][dungeonFloorStoneVariant(
      dungeonStoneSeed(dungeon), dungeonStoneRoomKey(room),
      static_cast<uint8_t>(tileX), static_cast<uint8_t>(tileY))];
}

const uint16_t* wallStone(const DungeonRoom& room, int tileX, int tileY)
{
  return dungeonWallTiles[dungeonStoneThemeIndex(
      dungeon.encounterTheme, room.encounterTheme)][dungeonWallStoneVariant(
      dungeonStoneSeed(dungeon), dungeonStoneRoomKey(room),
      static_cast<uint8_t>(tileX), static_cast<uint8_t>(tileY))];
}

constexpr uint8_t NUMBER_DIGIT_ROWS[10][5] = {
  {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7},
  {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1}, {7, 4, 7, 1, 7},
  {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1}, {7, 5, 7, 5, 7},
  {7, 5, 7, 1, 7}
};

void drawCarvedDigit(int x, int y, uint8_t digit, uint16_t color)
{
  if (digit > 9) return;
  for (uint8_t row = 0; row < 5; ++row)
    for (uint8_t column = 0; column < 3; ++column)
      if ((NUMBER_DIGIT_ROWS[digit][row] & (4u >> column)) != 0)
        tft.fillRect(x + column * 2, y + row * 2, 2, 2, color);
}

void drawNumberTile(const DungeonRoom& room, int tileX, int tileY)
{
  const int x = tileX * TILE_SIZE;
  const int y = tileY * TILE_SIZE;
  const Entity* player = dungeon.entities
      ? getPlayerEntity(dungeon.entities,dungeon.entityCount) : nullptr;
  const NumberTileVisualState state =
      getNumberTileVisualState(room, tileX, tileY, player);
  const uint16_t background = state == NUMBER_TILE_FAILED ? 0x5800
      : (state == NUMBER_TILE_SAFE_ACTIVE ? 0x02C0 : 0x18E3);
  const uint16_t border = state == NUMBER_TILE_FAILED ? 0xF800
      : (state == NUMBER_TILE_SAFE_ACTIVE ? 0x07E0 : 0xBDF7);
  tft.fillRect(x, y, TILE_SIZE, TILE_SIZE, background);
  tft.drawRect(x, y, TILE_SIZE, TILE_SIZE, border);
  tft.drawRect(x + 2, y + 2, TILE_SIZE - 4, TILE_SIZE - 4, 0x4208);
  const NumberTilePuzzleState& puzzle = room.numberPuzzle;
  const Direction exitDirection = static_cast<Direction>(
      puzzle.lockedExitDirection);
  const bool startEdge =
      (exitDirection == DIR_EAST && tileX == puzzle.fieldX) ||
      (exitDirection == DIR_WEST &&
       tileX == puzzle.fieldX + puzzle.fieldWidth - 1) ||
      (exitDirection == DIR_SOUTH && tileY == puzzle.fieldY) ||
      (exitDirection == DIR_NORTH &&
       tileY == puzzle.fieldY + puzzle.fieldHeight - 1);
  const bool destinationEdge =
      (exitDirection == DIR_EAST &&
       tileX == puzzle.fieldX + puzzle.fieldWidth - 1) ||
      (exitDirection == DIR_WEST && tileX == puzzle.fieldX) ||
      (exitDirection == DIR_SOUTH &&
       tileY == puzzle.fieldY + puzzle.fieldHeight - 1) ||
      (exitDirection == DIR_NORTH && tileY == puzzle.fieldY);
  if (startEdge)
    tft.drawRect(x + 1, y + 1, TILE_SIZE - 2, TILE_SIZE - 2, 0x07FF);
  else if (destinationEdge)
    tft.drawRect(x + 1, y + 1, TILE_SIZE - 2, TILE_SIZE - 2, 0xFFE0);
  const uint8_t digit = getNumberPuzzleDigitAt(room, tileX, tileY);
  drawCarvedDigit(x + 5, y + 3, digit, ST77XX_WHITE);
}

void drawNumberCluePlaque(const DungeonRoom& room, int tileX, int tileY)
{
  const int x = tileX * TILE_SIZE;
  const int y = tileY * TILE_SIZE;
  drawLitBitmap(room, tileX, tileY, floorStone(room, tileX, tileY), true);
  tft.fillRect(x + 2, y + 13, 12, 3, 0x3186);
  tft.fillRect(x + 4, y + 11, 8, 3, 0x632C);
  tft.fillRoundRect(x + 2, y + 1, 12, 11, 2, 0xA514);
  tft.drawRoundRect(x + 2, y + 1, 12, 11, 2, 0xFFE0);
  tft.drawLine(x + 4, y + 3, x + 11, y + 3, 0xD69A);
  tft.setTextSize(1);
  tft.setTextColor(0x0000, 0xA514);
  tft.setCursor(x + 6, y + 4);
  tft.print('?');
  tft.drawFastHLine(x + 3, y + 8, 3, 0x4208);
  tft.drawFastVLine(x + 4, y + 7, 3, 0x4208);
  tft.drawFastHLine(x + 10, y + 8, 3, 0x4208);
}

// Muted colors keep environmental clues readable at 16x16 without turning
// them into trap icons. The confirmed marker below is intentionally brighter.
constexpr uint16_t COLOR_CLUE_DARK = 0x39E7;
constexpr uint16_t COLOR_CLUE_SHADOW = 0x4228;
constexpr uint16_t COLOR_CLUE_LIGHT = 0x8C71;
constexpr uint16_t COLOR_CLUE_BLOOD = 0x6002;
constexpr uint16_t COLOR_CLUE_BONE = 0xBDF7;
constexpr uint16_t COLOR_CLUE_DUST = 0x5269;

constexpr uint16_t COLOR_TRAP_METAL_DARK = 0x4208;
constexpr uint16_t COLOR_TRAP_METAL = 0x8C71;
constexpr uint16_t COLOR_TRAP_METAL_LIGHT = 0xD69A;
constexpr uint16_t COLOR_TRAP_BRASS = 0xC5A0;
constexpr uint16_t COLOR_TRAP_RUST = 0x7800;
constexpr uint16_t COLOR_TRAP_DEBRIS = 0x5AEB;
constexpr uint16_t COLOR_MIMIC_DISCOVERED = 0xF4A5;
constexpr uint16_t COLOR_PIT_RIM = 0x6B4D;
constexpr uint16_t COLOR_PIT_EDGE = 0x3186;
constexpr uint16_t COLOR_PIT_DEPTH = 0x0841;
constexpr uint16_t COLOR_PIT_BOTTOM = 0x18E3;
constexpr uint16_t COLOR_FOUNTAIN_STONE_DARK = 0x4A49;
constexpr uint16_t COLOR_FOUNTAIN_STONE = 0x8C71;
constexpr uint16_t COLOR_FOUNTAIN_STONE_LIGHT = 0xC618;
constexpr uint16_t COLOR_FOUNTAIN_WATER = 0x041F;
constexpr uint16_t COLOR_FOUNTAIN_WATER_LIGHT = 0x5DDF;
constexpr uint16_t COLOR_FOUNTAIN_SPENT = 0x2945;

struct BertramPalette
{
  uint16_t stoneDark;
  uint16_t stone;
  uint16_t stoneLight;
  uint16_t woodDark;
  uint16_t wood;
  uint16_t woodLight;
  uint16_t clothDark;
  uint16_t cloth;
  uint16_t accent;
};

struct BertramStudyCoordinates
{
  int tangent = 0;
  int farDepth = 0;
  int bossDepth = 0;
};

EncounterTheme getBertramRoomTheme(const DungeonRoom& room)
{
  return room.encounterTheme != ENCOUNTER_NONE
      ? room.encounterTheme : dungeon.encounterTheme;
}

BertramPalette getBertramPalette(const DungeonRoom& room)
{
  switch (getBertramRoomTheme(room))
  {
    case ENCOUNTER_SPIDER:
      return {0x18E3, 0x3186, 0x630C, 0x28C2, 0x5144,
              0x82A8, 0x20C6, 0x3148, 0x738E};
    case ENCOUNTER_UNDEAD:
      return {0x2104, 0x4A49, 0x8C71, 0x28A2, 0x5964,
              0x9B08, 0x28A6, 0x4128, 0x738E};
    case ENCOUNTER_ABERRATION:
      return {0x18A4, 0x31A8, 0x6B70, 0x30C5, 0x6149,
              0xA2CF, 0x18A6, 0x2128, 0x42AA};
    case ENCOUNTER_GOBLIN:
      return {0x2945, 0x5269, 0x8C71, 0x3102, 0x61C4,
              0xA347, 0x40C2, 0x5944, 0x9B86};
    default:
      return {0x2945, 0x52AA, 0x94B2, 0x28C2, 0x61C5,
              0xA348, 0x4008, 0x8010, 0xD5A5};
  }
}

int bertramTangentSpan(Direction direction)
{
  return direction == DIR_NORTH || direction == DIR_SOUTH
      ? ROOM_WIDTH : ROOM_HEIGHT;
}

bool getBertramStudyCoordinates(
    Direction direction,
    int tileX,
    int tileY,
    BertramStudyCoordinates& coordinates)
{
  switch (direction)
  {
    case DIR_NORTH:
      coordinates.tangent = tileX;
      coordinates.farDepth = ROOM_HEIGHT - 1 - tileY;
      coordinates.bossDepth = tileY;
      return true;
    case DIR_SOUTH:
      coordinates.tangent = tileX;
      coordinates.farDepth = tileY;
      coordinates.bossDepth = ROOM_HEIGHT - 1 - tileY;
      return true;
    case DIR_WEST:
      coordinates.tangent = tileY;
      coordinates.farDepth = ROOM_WIDTH - 1 - tileX;
      coordinates.bossDepth = tileX;
      return true;
    case DIR_EAST:
      coordinates.tangent = tileY;
      coordinates.farDepth = tileX;
      coordinates.bossDepth = ROOM_WIDTH - 1 - tileX;
      return true;
    default:
      return false;
  }
}

bool getBertramStudyTile(
    Direction direction,
    int tangent,
    int farDepth,
    int& tileX,
    int& tileY)
{
  switch (direction)
  {
    case DIR_NORTH:
      tileX = tangent;
      tileY = ROOM_HEIGHT - 1 - farDepth;
      return true;
    case DIR_SOUTH:
      tileX = tangent;
      tileY = farDepth;
      return true;
    case DIR_WEST:
      tileX = ROOM_WIDTH - 1 - farDepth;
      tileY = tangent;
      return true;
    case DIR_EAST:
      tileX = farDepth;
      tileY = tangent;
      return true;
    default:
      return false;
  }
}

int getBertramFireplaceCenter(
    const DungeonRoom& room,
    Direction direction)
{
  const int span = bertramTangentSpan(direction);
  for (int center = span - 4; center >= span / 2 + 1; --center)
  {
    bool clear = true;
    for (int tangent = center - 1; tangent <= center + 1; ++tangent)
    {
      int x = 0;
      int y = 0;
      if (!getBertramStudyTile(direction, tangent, 0, x, y) ||
          room.map.tiles[y][x] != TILE_WALL)
      {
        clear = false;
        break;
      }
    }
    if (clear) return center;
  }
  return -1;
}

bool getBertramGateTorchTiles(
    const DungeonRoom& room,
    int& firstX,
    int& firstY,
    int& secondX,
    int& secondY)
{
  if (!isRiddlemanPuzzleRoom(room)) return false;
  const Direction direction = static_cast<Direction>(
      room.npcSpawn.lockedExitDirection);
  uint8_t primaryX = 0;
  uint8_t primaryY = 0;
  uint8_t secondaryX = 0;
  uint8_t secondaryY = 0;
  if (!getRiddlemanBossDoorTiles(
          room, direction,
          primaryX, primaryY, secondaryX, secondaryY))
    return false;

  if (direction == DIR_NORTH || direction == DIR_SOUTH)
  {
    firstX = (primaryX < secondaryX ? primaryX : secondaryX) - 1;
    secondX = (primaryX > secondaryX ? primaryX : secondaryX) + 1;
    firstY = secondY = primaryY;
  }
  else
  {
    firstY = (primaryY < secondaryY ? primaryY : secondaryY) - 1;
    secondY = (primaryY > secondaryY ? primaryY : secondaryY) + 1;
    firstX = secondX = primaryX;
  }
  return firstX >= 0 && firstX < ROOM_WIDTH &&
      secondX >= 0 && secondX < ROOM_WIDTH &&
      firstY >= 0 && firstY < ROOM_HEIGHT &&
      secondY >= 0 && secondY < ROOM_HEIGHT;
}

bool isBertramGateTorchTile(
    const DungeonRoom& room,
    int tileX,
    int tileY)
{
  int firstX = 0;
  int firstY = 0;
  int secondX = 0;
  int secondY = 0;
  if (!getBertramGateTorchTiles(
          room, firstX, firstY, secondX, secondY))
    return false;
  if (!((tileX == firstX && tileY == firstY) ||
        (tileX == secondX && tileY == secondY)))
    return false;
  return room.map.tiles[tileY][tileX] == TILE_WALL;
}

int tileDistance(int firstX, int firstY, int secondX, int secondY)
{
  return abs(firstX - secondX) + abs(firstY - secondY);
}

bool isBertramRugCoordinate(int tangent, int farDepth)
{
  return farDepth >= 4 && farDepth <= 6 &&
      tangent >= 3 && tangent <= 8;
}

void drawBertramStoneSurface(
    const DungeonRoom& room,
    int tileX,
    int tileY,
    const BertramPalette& palette,
    EncounterTheme theme,
    const BertramStudyCoordinates& coordinates)
{
  const TileType tile = room.map.tiles[tileY][tileX];
  if (tile != TILE_FLOOR && tile != TILE_WALL) return;

  const int x = tileX * TILE_SIZE;
  const int y = tileY * TILE_SIZE;
  const uint8_t seed = static_cast<uint8_t>(
      tileX * 17 + tileY * 29 + static_cast<uint8_t>(theme) * 11);
  if (tile == TILE_WALL)
  {
    tft.fillRect(x, y, 16, 16, palette.stoneDark);
    tft.drawFastHLine(x, y + 7 + (seed & 1), 16, 0x18E3);
    tft.drawFastHLine(x, y + 8 + (seed & 1), 16, palette.stone);
    const int upperJoint = 4 + (seed % 6);
    const int lowerJoint = 9 + ((seed / 3) % 5);
    tft.drawFastVLine(x + upperJoint, y, 7 + (seed & 1), palette.stone);
    tft.drawFastVLine(
        x + lowerJoint, y + 9 + (seed & 1),
        7 - (seed & 1), palette.stone);
    tft.drawFastHLine(x + 1, y + 1, 6, palette.stoneLight);
    tft.drawPixel(x + 13, y + 4 + (seed % 3), palette.stoneLight);
  }
  else
  {
    const bool bossSide = coordinates.bossDepth <= 5;
    tft.fillRect(x, y, 16, 16, bossSide
        ? palette.stoneDark : palette.stone);
    tft.drawFastHLine(x, y, 16, 0x2104);
    tft.drawFastVLine(x, y, 16, 0x2104);
    tft.drawFastHLine(x + 1, y + 8 + (seed & 1), 15, palette.stoneDark);
    tft.drawFastVLine(
        x + 5 + (seed % 7), y + 1, 7 + (seed & 1),
        palette.stoneDark);
    tft.drawPixel(x + 2 + (seed % 10), y + 3, palette.stoneLight);
    tft.drawPixel(x + 11, y + 11 + (seed & 1), palette.stoneLight);
    if (seed % 5 == 0)
    {
      tft.drawLine(x + 10, y + 8, x + 8, y + 11, 0x2104);
      tft.drawPixel(x + 7, y + 12, 0x2104);
    }

    if (tileY == 0 || room.map.tiles[tileY - 1][tileX] == TILE_WALL)
      tft.drawFastHLine(x, y, 16, 0x1082);
    if (tileY == ROOM_HEIGHT - 1 ||
        room.map.tiles[tileY + 1][tileX] == TILE_WALL)
      tft.drawFastHLine(x, y + 15, 16, 0x1082);
    if (tileX == 0 || room.map.tiles[tileY][tileX - 1] == TILE_WALL)
      tft.drawFastVLine(x, y, 16, 0x1082);
    if (tileX == ROOM_WIDTH - 1 ||
        room.map.tiles[tileY][tileX + 1] == TILE_WALL)
      tft.drawFastVLine(x + 15, y, 16, 0x1082);
  }

  if (theme == ENCOUNTER_SPIDER)
  {
    tft.drawPixel(x + 12, y + 3 + (seed % 5), 0x38AA);
    tft.drawPixel(x + 3 + (seed % 4), y + 13, 0x2125);
  }
  else if (theme == ENCOUNTER_UNDEAD)
  {
    tft.drawPixel(x + 5 + (seed % 6), y + 5, 0x738E);
  }
  else if (theme == ENCOUNTER_ABERRATION)
  {
    tft.drawPixel(x + 3, y + 11 - (seed % 5), 0x2452);
    if ((seed & 3) == 0)
      tft.drawLine(x + 12, y + 2, x + 14, y + 5, 0x3DDF);
  }
  else if (theme == ENCOUNTER_GOBLIN)
  {
    tft.drawPixel(x + 12, y + 4 + (seed % 6), 0x7940);
  }
}

void drawBertramRug(
    Direction direction,
    int tileX,
    int tileY,
    int x,
    int y,
    const BertramPalette& palette,
    const BertramStudyCoordinates& coordinates)
{
  tft.fillRect(x, y, 16, 16, palette.cloth);

  static constexpr int8_t DX[4] = {-1, 1, 0, 0};
  static constexpr int8_t DY[4] = {0, 0, -1, 1};
  for (uint8_t side = 0; side < 4; ++side)
  {
    BertramStudyCoordinates adjacent;
    const bool hasAdjacent = getBertramStudyCoordinates(
        direction, tileX + DX[side], tileY + DY[side], adjacent) &&
        isBertramRugCoordinate(adjacent.tangent, adjacent.farDepth);
    if (hasAdjacent) continue;
    if (side == 0) tft.drawFastVLine(x, y, 16, palette.woodDark);
    else if (side == 1) tft.drawFastVLine(x + 15, y, 16, palette.woodDark);
    else if (side == 2) tft.drawFastHLine(x, y, 16, palette.woodDark);
    else tft.drawFastHLine(x, y + 15, 16, palette.woodDark);
  }

  const int motif = coordinates.tangent + coordinates.farDepth * 2;
  if (motif % 3 == 0)
  {
    tft.drawLine(x + 5, y + 5, x + 10, y + 10, palette.accent);
    tft.drawLine(x + 10, y + 5, x + 5, y + 10, palette.accent);
    tft.drawPixel(x + 7, y + 7, palette.stoneLight);
    tft.drawPixel(x + 8, y + 8, palette.stoneLight);
  }
  else if (motif % 3 == 1)
  {
    tft.drawFastHLine(x + 5, y + 7, 6, palette.accent);
    tft.drawPixel(x + 7, y + 9, palette.clothDark);
  }
  else
  {
    tft.drawPixel(x + 4, y + 5, palette.clothDark);
    tft.drawPixel(x + 11, y + 10, palette.accent);
  }
}

void drawBertramLight(
    const DungeonRoom& room,
    int tileX,
    int tileY,
    Direction direction,
    int fireplaceCenter)
{
  int distance = ROOM_WIDTH + ROOM_HEIGHT;
  int radius = 0;
  int sourcePhase = 0;
  if (fireplaceCenter >= 0)
  {
    int fireplaceX = 0;
    int fireplaceY = 0;
    getBertramStudyTile(
        direction, fireplaceCenter, 1, fireplaceX, fireplaceY);
    const int fireplaceDistance = tileDistance(
        tileX, tileY, fireplaceX, fireplaceY);
    if (fireplaceDistance <= 3)
    {
      distance = fireplaceDistance;
      radius = 3;
      sourcePhase = 2;
    }
  }

  int candleX = 0;
  int candleY = 0;
  getBertramStudyTile(direction, 4, 2, candleX, candleY);
  const int candleDistance = tileDistance(tileX, tileY, candleX, candleY);
  if (candleDistance <= 1 && candleDistance < distance)
  {
    distance = candleDistance;
    radius = 1;
    sourcePhase = 1;
  }

  int firstX = 0;
  int firstY = 0;
  int secondX = 0;
  int secondY = 0;
  if (getBertramGateTorchTiles(
          room, firstX, firstY, secondX, secondY))
  {
    const int firstDistance = tileDistance(tileX, tileY, firstX, firstY);
    const int secondDistance = tileDistance(tileX, tileY, secondX, secondY);
    if (firstDistance <= 1 && firstDistance < distance)
    {
      distance = firstDistance;
      radius = 1;
      sourcePhase = 0;
    }
    if (secondDistance <= 1 && secondDistance < distance)
    {
      distance = secondDistance;
      radius = 1;
      sourcePhase = 3;
    }
  }
  if (distance > radius) return;

  static constexpr uint16_t LIGHT_COLORS[4][4] = {
      {0xD3C4, 0x9AA4, 0x6A04, 0x49A4},
      {0xCB84, 0x9264, 0x61E4, 0x4184},
      {0xD3A4, 0x9A84, 0x6A24, 0x49A4},
      {0xDBC4, 0xA2C4, 0x7244, 0x51C4}};
  const uint8_t frame = distance == 3
      ? 0 : getCurrentTorchAnimationFrame(sourcePhase);
  const uint16_t color = LIGHT_COLORS[frame][distance];
  const int x = tileX * TILE_SIZE;
  const int y = tileY * TILE_SIZE;
  const uint8_t phaseOffset = static_cast<uint8_t>(
      (tileX * 3 + tileY * 5 + frame) & 1);
  if (distance == 0)
  {
    for (int row = 3; row <= 12; row += 2)
      tft.drawFastHLine(x + 3 + ((row + phaseOffset) & 1), y + row, 10, color);
    tft.drawFastHLine(x + 5, y + 2, 6, 0xE4A4);
  }
  else if (distance == 1)
  {
    for (int row = 4; row <= 12; row += 4)
      tft.drawFastHLine(x + 4 + ((row + phaseOffset) & 2), y + row, 7, color);
    tft.drawFastVLine(x + 3, y + 6, 5, color);
  }
  else if (distance == 2)
  {
    tft.drawFastHLine(x + 5 + phaseOffset, y + 6, 5, color);
    tft.drawFastHLine(x + 4, y + 10, 4, color);
    tft.drawPixel(x + 11, y + 9, color);
  }
  else
  {
    tft.drawFastHLine(x + 6, y + 8, 3, color);
    tft.drawPixel(x + 10 + phaseOffset, y + 11, color);
  }
}

void drawBertramRunner(
    int x,
    int y,
    const BertramPalette& palette,
    EncounterTheme theme,
    int tangent,
    int bossDepth,
    int firstLane,
    int secondLane,
    Direction direction)
{
  tft.fillRect(x, y, 16, 16, 0x18E3);
  tft.drawFastHLine(x, y + ((bossDepth & 1) ? 5 : 10), 16, palette.stone);
  tft.drawFastVLine(x + 7 + ((tangent + bossDepth) & 1), y, 16, palette.stoneDark);
  tft.drawPixel(x + 3, y + 3 + ((tangent * 3 + bossDepth) % 8), palette.stoneLight);
  tft.drawPixel(x + 12, y + 11, palette.stone);

  const bool first = tangent == firstLane;
  const bool second = tangent == secondLane;
  if (direction == DIR_NORTH || direction == DIR_SOUTH)
  {
    if (first) tft.drawFastVLine(x + 1, y, 16, palette.stoneLight);
    else if (second) tft.drawFastVLine(x + 14, y, 16, palette.stoneLight);
  }
  else
  {
    if (first) tft.drawFastHLine(x, y + 1, 16, palette.stoneLight);
    else if (second) tft.drawFastHLine(x, y + 14, 16, palette.stoneLight);
  }

  if (theme == ENCOUNTER_SPIDER)
  {
    if ((bossDepth & 1) == 0)
    {
      tft.drawLine(x + 4, y + 4, x + 11, y + 11, 0x630C);
      tft.drawLine(x + 11, y + 4, x + 4, y + 11, 0x38AA);
    }
  }
  else if (theme == ENCOUNTER_UNDEAD && bossDepth == 3)
  {
    tft.drawPixel(x + 6, y + 6, 0xBDF7);
    tft.drawPixel(x + 9, y + 6, 0xBDF7);
    tft.drawFastHLine(x + 6, y + 9, 4, 0x8C71);
    tft.drawPixel(x + 7, y + 11, 0x8C71);
    tft.drawPixel(x + 9, y + 11, 0x8C71);
  }
  else if (theme == ENCOUNTER_ABERRATION && bossDepth == 2)
  {
    tft.drawLine(x + 4, y + 11, x + 8, y + 4, palette.accent);
    tft.drawLine(x + 8, y + 4, x + 12, y + 11, 0x2452);
    tft.drawPixel(x + 8, y + 8, 0x5DDF);
  }
  else if (theme == ENCOUNTER_GOBLIN && (bossDepth & 1) == 0)
  {
    tft.drawFastHLine(x + 4, y + 7, 8, 0x7920);
    tft.drawPixel(x + 5, y + 6, 0xC5A0);
    tft.drawPixel(x + 10, y + 8, 0xC5A0);
  }
}

void drawBertramHallWall(
    int x,
    int y,
    const BertramPalette& palette,
    EncounterTheme theme,
    int tangent,
    int bossDepth,
    int firstLane,
    int secondLane,
    Direction direction)
{
  const bool firstSide = tangent == firstLane - 1;
  tft.fillRect(x, y, 16, 16, 0x1082);
  tft.drawFastHLine(x, y + 5 + (bossDepth & 1), 16, palette.stoneDark);
  tft.drawFastHLine(x, y + 12, 16, palette.stone);
  tft.drawFastVLine(x + 5 + ((bossDepth * 3) % 6), y, 6, palette.stone);
  tft.drawFastVLine(x + 10 - ((bossDepth * 2) % 5), y + 7, 5,
                    palette.stoneDark);
  if (direction == DIR_NORTH || direction == DIR_SOUTH)
    tft.drawFastVLine(x + (firstSide ? 15 : 0), y, 16, palette.stoneLight);
  else
    tft.drawFastHLine(x, y + (firstSide ? 15 : 0), 16, palette.stoneLight);
  tft.drawPixel(x + 3 + (bossDepth % 8), y + 3, palette.stoneLight);

  if (bossDepth != 3) return;
  if (theme == ENCOUNTER_SPIDER)
  {
    tft.drawLine(x + 4, y + 3, x + 11, y + 10, 0x630C);
    tft.drawLine(x + 11, y + 3, x + 7, y + 7, 0x8C71);
  }
  else if (theme == ENCOUNTER_UNDEAD)
  {
    tft.drawPixel(x + 6, y + 6, 0xBDF7);
    tft.drawPixel(x + 9, y + 6, 0xBDF7);
    tft.drawFastHLine(x + 6, y + 9, 4, 0x738E);
  }
  else if (theme == ENCOUNTER_ABERRATION)
  {
    tft.drawCircle(x + 8, y + 8, 4, palette.accent);
    tft.drawPixel(x + 8, y + 8, 0x0010);
  }
  else if (theme == ENCOUNTER_GOBLIN)
  {
    tft.drawLine(x + 5, y + 5, x + 11, y + 11, 0x7920);
    tft.drawLine(x + 11, y + 5, x + 5, y + 11, 0xC5A0);
  }
}

void drawBertramBookshelf(
    int x,
    int y,
    const BertramPalette& palette,
    EncounterTheme theme,
    int tangent)
{
  tft.fillRect(x, y + 1, 16, 15, 0x18E3);
  tft.fillRect(x + 1, y + 1, 14, 15, palette.woodDark);
  tft.fillRect(x + 3, y + 2, 10, 12, 0x1082);
  tft.drawFastVLine(x + 1, y + 2, 13, palette.woodLight);
  tft.drawFastVLine(x + 14, y + 2, 13, palette.wood);
  tft.drawFastHLine(x + 2, y + 7, 12, palette.woodLight);
  tft.drawFastHLine(x + 2, y + 13, 12, palette.woodLight);
  tft.drawPixel(x + 5 + (tangent % 5), y + 1, palette.woodLight);
  static constexpr uint16_t BOOKS[6] = {
      0x7804, 0x3014, 0x02E8, 0xA3C0, 0x8010, 0x4A6A};
  for (uint8_t shelf = 0; shelf < 2; ++shelf)
    for (uint8_t book = 0; book < 5; ++book)
    {
      const uint16_t color = BOOKS[(tangent + shelf * 2 + book) % 6];
      const int bookX = x + 3 + book * 2;
      const int height = 3 + ((book + tangent + shelf) % 3);
      const int shelfBottom = y + 7 + shelf * 6;
      const int bookY = shelfBottom - height;
      tft.fillRect(bookX, bookY, (book & 1) ? 2 : 1, height, color);
      tft.drawPixel(bookX, bookY, palette.stoneLight);
    }
  if (tangent == 4)
  {
    tft.fillRect(x + 4, y + 10, 6, 2, 0xD69A);
    tft.drawPixel(x + 3, y + 10, 0xA347);
    tft.drawPixel(x + 10, y + 10, 0xA347);
  }
  if (tangent == 6)
  {
    tft.fillRect(x + 5, y + 4, 6, 2, 0x8010);
    tft.drawFastHLine(x + 6, y + 3, 5, 0xC618);
  }
  if (theme == ENCOUNTER_SPIDER)
  {
    tft.drawLine(x + 1, y + 1, x + 8, y + 7, 0xBDF7);
    tft.drawLine(x + 1, y + 6, x + 8, y + 7, 0x8C71);
  }
  else if (theme == ENCOUNTER_UNDEAD && (tangent & 1) == 0)
  {
    tft.drawPixel(x + 11, y + 10, 0xD69A);
    tft.drawPixel(x + 12, y + 10, 0xD69A);
    tft.drawFastHLine(x + 11, y + 12, 2, 0xD69A);
  }
}

void drawBertramFireplace(
    int x,
    int y,
    const BertramPalette& palette,
    int tangent,
    int center)
{
  const int offset = tangent - center;
  tft.fillRect(x, y, TILE_SIZE, TILE_SIZE, palette.stoneDark);
  tft.drawFastHLine(x, y + 2, 16, palette.stoneLight);
  tft.drawFastHLine(x, y + 4, 16, palette.stone);
  tft.drawFastHLine(x, y + 5, 16, palette.stoneLight);
  tft.drawFastVLine(x + 5 + ((tangent + center) & 1) * 5,
                    y + 6, 10, palette.stone);
  tft.drawPixel(x + 2 + ((tangent * 5) % 11), y + 9, palette.stoneLight);
  if (offset != 0)
  {
    const int inner = offset < 0 ? 12 : 1;
    tft.fillRect(x + inner, y + 6, 3, 10, palette.stone);
    tft.drawFastVLine(x + inner, y + 6, 10, palette.stoneLight);
    return;
  }

  tft.fillRoundRect(x + 2, y + 5, 12, 11, 4, 0x0841);
  tft.drawRoundRect(x + 1, y + 4, 14, 13, 4, palette.stoneLight);
  tft.drawFastVLine(x + 7, y + 5, 4, 0x7BEF);
  tft.drawFastVLine(x + 8, y + 5, 4, 0x39E7);
  tft.fillCircle(x + 8, y + 10, 3, 0x1082);
  tft.drawFastHLine(x + 5, y + 9, 7, 0x7BEF);
  tft.drawPixel(x + 5, y + 11, palette.stoneLight);
  tft.drawPixel(x + 11, y + 11, palette.stoneLight);
  drawTorchFlame(
      x + 4, y + 8,
      getCurrentTorchAnimationFrame(2));
}

void drawBertramHearth(
    int x,
    int y,
    const BertramPalette& palette,
    int tangent,
    int center)
{
  tft.fillRect(x, y, 16, 7, palette.stoneDark);
  tft.drawFastHLine(x, y, 16, palette.stoneLight);
  tft.drawFastHLine(x + 1, y + 5, 14, palette.stone);
  if (tangent == center)
  {
    tft.fillRoundRect(x + 4, y + 4, 8, 5, 2, 0x1082);
    tft.drawFastHLine(x + 5, y + 4, 6, 0x7BEF);
    tft.drawLine(x + 3, y + 12, x + 11, y + 9, 0x6980);
    tft.drawLine(x + 5, y + 14, x + 13, y + 11, palette.woodLight);
    tft.drawPixel(x + 8, y + 11, 0xFC80);
  }
  else
  {
    tft.drawLine(x + 2, y + 11, x + 12, y + 7, 0x6980);
    tft.drawLine(x + 4, y + 14, x + 14, y + 10, palette.woodLight);
    tft.drawFastVLine(x + (tangent < center ? 3 : 12), y + 8, 6, palette.woodDark);
    tft.drawPixel(x + 6, y + 10, 0xFC80);
  }
}

void drawBertramDesk(
    int x,
    int y,
    const BertramPalette& palette,
    int tangent)
{
  const bool leftHalf = tangent == 3;
  tft.fillRect(x, y + 4, 16, 9, palette.woodDark);
  tft.fillRect(x, y + 2, 16, 8, palette.wood);
  tft.drawFastHLine(x, y + 2, 16, palette.woodLight);
  // Thin worn plank seams and scratches follow the same upper-left light.
  tft.drawFastHLine(x + 1, y + 5, 14, palette.woodDark);
  tft.drawFastHLine(x + 3, y + 6, 5, palette.woodLight);
  tft.drawFastHLine(x + 10, y + 4, 4, palette.woodLight);
  tft.drawPixel(x + 4, y + 8, palette.woodDark);
  tft.drawPixel(x + 12, y + 7, palette.woodDark);
  tft.drawFastHLine(x + 2, y + 9, 12, palette.woodDark);
  tft.drawFastVLine(x + (leftHalf ? 2 : 13), y + 10, 6, palette.woodDark);
  tft.drawPixel(x + 5 + ((tangent * 3) % 6), y + 7, palette.woodLight);
  if (tangent == 3)
  {
    tft.fillTriangle(x + 7, y + 3, x + 15, y + 3,
                     x + 15, y + 8, 0xE73C);
    tft.drawLine(x + 9, y + 4, x + 14, y + 5, 0x7BEF);
    tft.drawLine(x + 10, y + 6, x + 14, y + 7, 0x7BEF);
    tft.fillRect(x + 2, y + 4, 4, 3, 0xD69A);
    tft.drawPixel(x + 3, y + 5, 0x7BEF);
  }
  else
  {
    tft.fillTriangle(x, y + 3, x + 8, y + 3,
                     x, y + 8, 0xEF7D);
    tft.drawFastVLine(x, y + 3, 5, palette.woodDark);
    tft.fillCircle(x + 10, y + 6, 2, 0x1810);
    tft.drawPixel(x + 11, y + 5, 0x5DDF);
    tft.fillRect(x + 12, y + 6, 2, 3, 0x0450);
    tft.drawPixel(x + 13, y + 5, 0x5DDF);
    tft.drawFastVLine(x + 15, y + 4, 5, 0xD69A);
    const uint8_t frame = getCurrentTorchAnimationFrame(1);
    tft.drawPixel(x + 15 + (frame == 1 ? -1 : 0), y + 3, 0xFD20);
    tft.drawPixel(x + 15, y + 2 + (frame == 3 ? 1 : 0), 0xFFE0);
  }
}

void drawBertramBossDoor(
    const DungeonRoom& room,
    int tileX,
    int tileY,
    const BertramPalette& palette,
    EncounterTheme theme)
{
  const Direction direction = static_cast<Direction>(
      room.npcSpawn.lockedExitDirection);
  BertramStudyCoordinates coordinates;
  getBertramStudyCoordinates(direction, tileX, tileY, coordinates);
  uint8_t primaryX = 0;
  uint8_t primaryY = 0;
  uint8_t secondaryX = 0;
  uint8_t secondaryY = 0;
  getRiddlemanBossDoorTiles(
      room, direction,
      primaryX, primaryY, secondaryX, secondaryY);
  BertramStudyCoordinates primaryCoordinates;
  BertramStudyCoordinates secondaryCoordinates;
  getBertramStudyCoordinates(
      direction, primaryX, primaryY, primaryCoordinates);
  getBertramStudyCoordinates(
      direction, secondaryX, secondaryY, secondaryCoordinates);
  const int firstTangent = primaryCoordinates.tangent <
      secondaryCoordinates.tangent
      ? primaryCoordinates.tangent : secondaryCoordinates.tangent;
  const bool firstLeaf = coordinates.tangent == firstTangent;
  const bool horizontalLeaves =
      direction == DIR_NORTH || direction == DIR_SOUTH;
  const uint8_t frame = getRiddlemanDoorAnimationFrame(room, millis());
  const bool locked = frame == 0;
  const int openedPixels = frame * 9 / (RIDDLEMAN_DOOR_FRAME_COUNT - 1);
  const int panelSpan = 13 - openedPixels;
  const int x = tileX * TILE_SIZE;
  const int y = tileY * TILE_SIZE;
  tft.fillRect(x, y, 16, 16, 0x0000);
  if (horizontalLeaves)
  {
    const int panelX = firstLeaf ? x + 3 : x + 13 - panelSpan;
    tft.fillRect(panelX, y + 3, panelSpan, 13, palette.woodDark);
    if (panelSpan > 2)
      tft.fillRect(panelX + 1, y + 4, panelSpan - 1, 12, palette.wood);
    tft.drawFastHLine(x, y + 1, 16, palette.stoneLight);
    tft.drawFastHLine(x, y + 2, 16, palette.stone);
    tft.drawFastVLine(
        x + (firstLeaf ? 2 : 13), y + 2, 14, palette.stoneLight);
    if (panelSpan > 5)
    {
      for (int plank = 3; plank < panelSpan - 1; plank += 4)
        tft.drawFastVLine(panelX + plank, y + 4, 12, palette.woodDark);
      tft.drawFastHLine(panelX + 1, y + 7, panelSpan - 1, 0x4208);
      tft.drawFastHLine(panelX + 1, y + 13, panelSpan - 1, 0x4208);
      const int handleX = firstLeaf ? panelX + panelSpan - 2 : panelX + 2;
      tft.fillCircle(handleX, y + 10, 1, palette.accent);
    }
    tft.drawFastVLine(
        firstLeaf ? panelX + panelSpan - 1 : panelX,
        y + 3, 13, palette.woodLight);
    if (locked)
    {
      const int outerInset = firstLeaf ? 3 : 0;
      tft.fillRect(x + outerInset + 1, y + 9, 12, 3, 0x4208);
      tft.drawFastHLine(x + outerInset + 2, y + 9, 10, 0x8C71);
      tft.drawPixel(x + (firstLeaf ? 14 : 1), y + 10, 0xC5A0);
    }
  }
  else
  {
    const int panelY = firstLeaf ? y + 3 : y + 13 - panelSpan;
    tft.fillRect(x + 3, panelY, 13, panelSpan, palette.woodDark);
    if (panelSpan > 2)
      tft.fillRect(x + 4, panelY + 1, 12, panelSpan - 1, palette.wood);
    tft.drawFastVLine(x + 1, y, 16, palette.stoneLight);
    tft.drawFastVLine(x + 2, y, 16, palette.stone);
    tft.drawFastHLine(
        x + 2, y + (firstLeaf ? 2 : 13), 14, palette.stoneLight);
    if (panelSpan > 5)
    {
      for (int plank = 3; plank < panelSpan - 1; plank += 4)
        tft.drawFastHLine(x + 4, panelY + plank, 12, palette.woodDark);
      tft.drawFastVLine(x + 7, panelY + 1, panelSpan - 1, 0x4208);
      tft.drawFastVLine(x + 13, panelY + 1, panelSpan - 1, 0x4208);
      const int handleY = firstLeaf ? panelY + panelSpan - 2 : panelY + 2;
      tft.fillCircle(x + 10, handleY, 1, palette.accent);
    }
    tft.drawFastHLine(
        x + 3,
        firstLeaf ? panelY + panelSpan - 1 : panelY,
        13, palette.woodLight);
    if (locked)
    {
      const int outerInset = firstLeaf ? 3 : 0;
      tft.fillRect(x + 9, y + outerInset + 1, 3, 12, 0x4208);
      tft.drawFastVLine(x + 9, y + outerInset + 2, 10, 0x8C71);
      tft.drawPixel(x + 10, y + (firstLeaf ? 14 : 1), 0xC5A0);
    }
  }

  if (frame < 5 && theme == ENCOUNTER_SPIDER)
  {
    tft.drawLine(x + 4, y + 4, x + 14, y + 14, 0x8C71);
    tft.drawLine(x + 14, y + 4, x + 9, y + 9, 0xBDF7);
    tft.drawLine(x + 14, y + 9, x + 9, y + 9, 0x8C71);
  }
  else if (frame < 5 && theme == ENCOUNTER_UNDEAD)
  {
    tft.drawPixel(x + 9, y + 5, 0xD69A);
    tft.drawFastHLine(x + 8, y + 7, 3, 0xD69A);
    tft.drawPixel(x + 8, y + 6, 0xD69A);
    tft.drawPixel(x + 10, y + 6, 0xD69A);
    tft.drawPixel(x + 9, y + 8, 0x7BEF);
  }
  else if (frame < 5 && theme == ENCOUNTER_ABERRATION)
  {
    tft.drawCircle(x + 9, y + 7, 3, palette.accent);
    tft.drawPixel(x + 9, y + 7, 0x0010);
  }
  else if (frame < 5 && theme == ENCOUNTER_GOBLIN)
  {
    tft.drawLine(x + 6, y + 5, x + 12, y + 11, 0x7920);
    tft.drawLine(x + 12, y + 5, x + 6, y + 11, 0xC5A0);
  }
}

void drawBertramClutter(
    int x,
    int y,
    const BertramPalette& palette,
    EncounterTheme theme,
    int tangent,
    int span)
{
  if (tangent == 2)
  {
    tft.fillRect(x + 3, y + 10, 10, 3, 0x7804);
    tft.fillRect(x + 5, y + 7, 8, 3, 0x3014);
    tft.fillRect(x + 4, y + 4, 7, 3, 0xA3C0);
    tft.drawFastHLine(x + 4, y + 4, 7, 0xD69A);
  }
  else if (tangent == span - 3)
  {
    tft.fillRoundRect(x + 4, y + 3, 9, 12, 3, palette.woodDark);
    tft.drawFastHLine(x + 4, y + 7, 9, palette.woodLight);
    tft.drawFastHLine(x + 4, y + 12, 9, palette.woodLight);
    tft.drawPixel(x + 2, y + 12, theme == ENCOUNTER_ABERRATION
        ? 0x5DDF : 0x07E0);
    tft.drawPixel(x + 1, y + 13, 0xC618);
  }
}

void drawBertramRoomThemeDetail(
    int x,
    int y,
    EncounterTheme theme,
    const BertramPalette& palette,
    int tangent,
    int farDepth)
{
  if (theme == ENCOUNTER_SPIDER && farDepth <= 1 && (tangent & 1) == 0)
  {
    tft.drawLine(x, y, x + 7, y + 7, 0x8C71);
    tft.drawLine(x, y + 7, x + 7, y + 7, 0xBDF7);
  }
  else if (theme == ENCOUNTER_UNDEAD && farDepth == 1 && tangent == 7)
  {
    tft.fillRect(x + 5, y + 3, 6, 10, palette.clothDark);
    tft.drawFastVLine(x + 7, y + 4, 8, palette.cloth);
    tft.drawFastHLine(x + 4, y + 2, 8, palette.stoneLight);
  }
  else if (theme == ENCOUNTER_ABERRATION && farDepth == 1 && tangent == 7)
  {
    tft.drawCircle(x + 8, y + 8, 5, palette.accent);
    tft.drawCircle(x + 8, y + 8, 2, palette.cloth);
  }
}

void drawBertramStudyTile(
    const DungeonRoom& room,
    int tileX,
    int tileY)
{
  if (!isRiddlemanPuzzleRoom(room)) return;
  const Direction direction = static_cast<Direction>(
      room.npcSpawn.lockedExitDirection);
  BertramStudyCoordinates coordinates;
  if (!getBertramStudyCoordinates(
          direction, tileX, tileY, coordinates))
    return;
  const BertramPalette palette = getBertramPalette(room);
  const EncounterTheme theme = getBertramRoomTheme(room);
  const int fireplaceCenter = getBertramFireplaceCenter(room, direction);
  const int x = tileX * TILE_SIZE;
  const int y = tileY * TILE_SIZE;
  const TileType tile = room.map.tiles[tileY][tileX];

  drawBertramStoneSurface(
      room, tileX, tileY, palette, theme, coordinates);
  drawBertramLight(
      room, tileX, tileY, direction, fireplaceCenter);

  uint8_t primaryX = 0;
  uint8_t primaryY = 0;
  uint8_t secondaryX = 0;
  uint8_t secondaryY = 0;
  getRiddlemanBossDoorTiles(
      room, direction,
      primaryX, primaryY, secondaryX, secondaryY);
  BertramStudyCoordinates primaryCoordinates;
  BertramStudyCoordinates secondaryCoordinates;
  getBertramStudyCoordinates(
      direction, primaryX, primaryY, primaryCoordinates);
  getBertramStudyCoordinates(
      direction, secondaryX, secondaryY, secondaryCoordinates);
  const int firstLane = primaryCoordinates.tangent <
      secondaryCoordinates.tangent
      ? primaryCoordinates.tangent : secondaryCoordinates.tangent;
  const int secondLane = primaryCoordinates.tangent >
      secondaryCoordinates.tangent
      ? primaryCoordinates.tangent : secondaryCoordinates.tangent;
  const bool inHall = coordinates.bossDepth >= 1 &&
      coordinates.bossDepth <= 5 &&
      (coordinates.tangent == primaryCoordinates.tangent ||
       coordinates.tangent == secondaryCoordinates.tangent);
  if (tile == TILE_FLOOR && inHall)
    drawBertramRunner(
        x, y, palette, theme,
        coordinates.tangent, coordinates.bossDepth,
        firstLane, secondLane, direction);
  if (tile == TILE_WALL && coordinates.bossDepth >= 1 &&
      coordinates.bossDepth <= 5 &&
      (coordinates.tangent == firstLane - 1 ||
       coordinates.tangent == secondLane + 1))
    drawBertramHallWall(
        x, y, palette, theme,
        coordinates.tangent, coordinates.bossDepth,
        firstLane, secondLane, direction);

  if (tile == TILE_FLOOR &&
      isBertramRugCoordinate(coordinates.tangent, coordinates.farDepth))
    drawBertramRug(
        direction, tileX, tileY, x, y,
        palette, coordinates);

  if (tile == TILE_WALL && coordinates.farDepth == 0 &&
      coordinates.tangent >= 2 && coordinates.tangent <= 6)
    drawBertramBookshelf(
        x, y, palette, theme, coordinates.tangent);

  if (tile == TILE_WALL && fireplaceCenter >= 0 &&
      coordinates.farDepth == 0 &&
      abs(coordinates.tangent - fireplaceCenter) <= 1)
    drawBertramFireplace(
        x, y, palette, coordinates.tangent, fireplaceCenter);

  if (tile == TILE_FLOOR && fireplaceCenter >= 0 &&
      coordinates.farDepth == 1 &&
      abs(coordinates.tangent - fireplaceCenter) <= 1)
    drawBertramHearth(
        x, y, palette, coordinates.tangent, fireplaceCenter);

  if (tile == TILE_FLOOR && coordinates.farDepth == 2 &&
      (coordinates.tangent == 3 || coordinates.tangent == 4))
    drawBertramDesk(x, y, palette, coordinates.tangent);

  if (tile == TILE_FLOOR && coordinates.farDepth == 3 &&
      (coordinates.tangent == 2 ||
       coordinates.tangent == bertramTangentSpan(direction) - 3))
    drawBertramClutter(
        x, y, palette, theme,
        coordinates.tangent, bertramTangentSpan(direction));

  if (isRiddlemanBossDoorTile(room, tileX, tileY))
    drawBertramBossDoor(room, tileX, tileY, palette, theme);

  drawBertramRoomThemeDetail(
      x, y, theme, palette,
      coordinates.tangent, coordinates.farDepth);
}

BertramSearchVisual bertramSearchVisualAtInternal(
    const DungeonRoom& room, int tileX, int tileY)
{
  if (!isRiddlemanPuzzleRoom(room) || tileX < 0 || tileY < 0 ||
      tileX >= ROOM_WIDTH || tileY >= ROOM_HEIGHT)
    return BertramSearchVisual::NONE;
  const Direction direction = static_cast<Direction>(
      room.npcSpawn.lockedExitDirection);
  BertramStudyCoordinates coordinates;
  if (!getBertramStudyCoordinates(direction, tileX, tileY, coordinates))
    return BertramSearchVisual::NONE;
  if (isRiddlemanBossDoorTile(room, tileX, tileY))
    return BertramSearchVisual::BOSS_DOOR;
  const TileType tile = room.map.tiles[tileY][tileX];
  const int fireplaceCenter = getBertramFireplaceCenter(room, direction);
  if (tile == TILE_FLOOR && coordinates.farDepth == 3)
    return BertramSearchVisual::CLUTTER;
  if (tile == TILE_FLOOR && coordinates.farDepth == 2 &&
      (coordinates.tangent == 3 || coordinates.tangent == 4))
    return BertramSearchVisual::DESK;
  if (tile == TILE_FLOOR && fireplaceCenter >= 0 &&
      coordinates.farDepth == 1 &&
      abs(coordinates.tangent - fireplaceCenter) <= 1)
    return BertramSearchVisual::HEARTH;
  if (tile == TILE_WALL && fireplaceCenter >= 0 &&
      coordinates.farDepth == 0 &&
      abs(coordinates.tangent - fireplaceCenter) <= 1)
    return BertramSearchVisual::FIREPLACE;
  if (tile == TILE_WALL && coordinates.farDepth == 0 &&
      coordinates.tangent >= 2 && coordinates.tangent <= 6)
    return BertramSearchVisual::BOOKSHELF;
  if (tile == TILE_FLOOR &&
      isBertramRugCoordinate(coordinates.tangent, coordinates.farDepth))
    return BertramSearchVisual::RUG;
  return BertramSearchVisual::NONE;
}

// Draw one rectangle from the shared 32x48 fountain canvas, clipped to the
// tile currently being repainted. Every tile therefore sees the same object
// coordinates, which keeps seams from becoming six disconnected drawings.
void drawFountainCanvasRect(
    int tileX,
    int tileY,
    int localX,
    int localY,
    int width,
    int height,
    int rectX,
    int rectY,
    int rectWidth,
    int rectHeight,
    uint16_t color)
{
  const int left = rectX > localX ? rectX : localX;
  const int top = rectY > localY ? rectY : localY;
  const int right = (rectX + rectWidth) < (localX + width)
      ? (rectX + rectWidth) : (localX + width);
  const int bottom = (rectY + rectHeight) < (localY + height)
      ? (rectY + rectHeight) : (localY + height);

  if (left >= right || top >= bottom)
    return;

  tft.fillRect(tileX * TILE_SIZE + left - localX,
               tileY * TILE_SIZE + top - localY,
               right - left, bottom - top, color);
}

void drawHealingFountainTile(const DungeonRoom& room, int tileX, int tileY)
{
  const HealingFountain* fountain = getHealingFountainAt(room, tileX, tileY);
  if (fountain == nullptr)
    return;

  const int localX = (tileX - fountain->x) * TILE_SIZE;
  const int localY = (tileY - fountain->y) * TILE_SIZE;
  const uint16_t water = fountain->used ? COLOR_FOUNTAIN_SPENT : COLOR_FOUNTAIN_WATER;
  const uint16_t highlight = fountain->used ? COLOR_FOUNTAIN_STONE_DARK : COLOR_FOUNTAIN_WATER_LIGHT;

  drawLitBitmap(room, tileX, tileY, floorStone(room, tileX, tileY), true);

  const auto rect = [&](int x, int y, int w, int h, uint16_t color) {
    drawFountainCanvasRect(tileX, tileY, localX, localY, TILE_SIZE,
                           TILE_SIZE, x, y, w, h, color);
  };

  // One continuous silhouette: arched shrine, central falling water, a wide
  // basin, then a heavy stone base and pool spanning both lower tiles.
  rect(5, 2, 22, 20, COLOR_FOUNTAIN_STONE_DARK);
  rect(7, 3, 18, 17, COLOR_FOUNTAIN_STONE);
  rect(9, 5, 14, 12, COLOR_FOUNTAIN_STONE_LIGHT);
  rect(11, 7, 10, 11, COLOR_FOUNTAIN_STONE_DARK);
  rect(13, 8, 6, 15, water);
  rect(14, 9, 2, 12, highlight);
  rect(17, 11, 1, 8, COLOR_FOUNTAIN_STONE_LIGHT);

  rect(2, 21, 28, 15, COLOR_FOUNTAIN_STONE_DARK);
  rect(4, 23, 24, 11, COLOR_FOUNTAIN_STONE);
  rect(6, 25, 20, 7, water);
  rect(7, 26, 17, 2, highlight);
  rect(5, 33, 22, 2, COLOR_FOUNTAIN_STONE_LIGHT);

  rect(0, 36, 32, 10, COLOR_FOUNTAIN_STONE_DARK);
  rect(2, 38, 28, 7, COLOR_FOUNTAIN_STONE);
  rect(4, 39, 24, 5, water);
  rect(6, 40, 18, 1, highlight);
  rect(3, 46, 26, 2, COLOR_FOUNTAIN_STONE_DARK);
}

void drawSuspicionClue(
    int tileX,
    int tileY,
    SuspicionType suspicion)
{
  const int x = tileX * TILE_SIZE;
  const int y = tileY * TILE_SIZE;

  switch (suspicion)
  {
    case SUSPICION_RAISED_TILE:
      // A short highlight and offset shadow suggest one lifted slab edge.
      tft.drawLine(x + 5, y + 4, x + 11, y + 4, COLOR_CLUE_LIGHT);
      tft.drawLine(x + 4, y + 5, x + 4, y + 10, COLOR_CLUE_LIGHT);
      tft.drawLine(x + 5, y + 11, x + 11, y + 11, COLOR_CLUE_SHADOW);
      tft.drawLine(x + 12, y + 5, x + 12, y + 10, COLOR_CLUE_SHADOW);
      break;

    case SUSPICION_CRACKED_FLOOR:
      tft.drawLine(x + 4, y + 3, x + 7, y + 7, COLOR_CLUE_DARK);
      tft.drawLine(x + 7, y + 7, x + 6, y + 11, COLOR_CLUE_DARK);
      tft.drawLine(x + 7, y + 7, x + 11, y + 9, COLOR_CLUE_DARK);
      tft.drawPixel(x + 12, y + 10, COLOR_CLUE_DARK);
      break;

    case SUSPICION_FLOOR_GROOVES:
      tft.drawLine(x + 3, y + 5, x + 10, y + 5, COLOR_CLUE_SHADOW);
      tft.drawLine(x + 5, y + 10, x + 12, y + 10, COLOR_CLUE_SHADOW);
      tft.drawPixel(x + 11, y + 6, COLOR_CLUE_DARK);
      tft.drawPixel(x + 4, y + 9, COLOR_CLUE_DARK);
      break;

    case SUSPICION_BLOODSTAIN:
      tft.drawLine(x + 7, y + 7, x + 9, y + 8, COLOR_CLUE_BLOOD);
      tft.drawPixel(x + 6, y + 8, COLOR_CLUE_BLOOD);
      tft.drawPixel(x + 8, y + 9, COLOR_CLUE_BLOOD);
      tft.drawPixel(x + 11, y + 6, COLOR_CLUE_BLOOD);
      break;

    case SUSPICION_BONES:
      tft.drawLine(x + 5, y + 6, x + 10, y + 10, COLOR_CLUE_BONE);
      tft.drawLine(x + 10, y + 5, x + 6, y + 10, COLOR_CLUE_BONE);
      tft.drawPixel(x + 4, y + 5, COLOR_CLUE_BONE);
      tft.drawPixel(x + 11, y + 11, COLOR_CLUE_BONE);
      break;

    case SUSPICION_DISTURBED_DUST:
      tft.drawPixel(x + 4, y + 5, COLOR_CLUE_DUST);
      tft.drawPixel(x + 7, y + 4, COLOR_CLUE_DUST);
      tft.drawPixel(x + 10, y + 6, COLOR_CLUE_DUST);
      tft.drawPixel(x + 5, y + 10, COLOR_CLUE_DUST);
      tft.drawLine(x + 8, y + 11, x + 11, y + 10, COLOR_CLUE_DUST);
      break;

    default:
      break;
  }
}

void drawTrapStateArt(int tileX, int tileY, TrapID trapID, TrapVisualState state)
{
  const int x = tileX * TILE_SIZE;
  const int y = tileY * TILE_SIZE;

  switch (state)
  {
    case TRAP_VISUAL_ARMED:
      if (trapID >= TRAP_CONCEALED_PIT && trapID <= TRAP_WEAK_LEDGE) {
        tft.drawRect(x + 2, y + 2, 12, 12, COLOR_TRAP_METAL_DARK);
        tft.drawLine(x + 3, y + 12, x + 8, y + 6, COLOR_TRAP_METAL_LIGHT);
        tft.drawLine(x + 8, y + 6, x + 12, y + 4, COLOR_TRAP_RUST);
        return;
      }
      if (trapID == TRAP_ARROW || trapID == TRAP_POISON_DART) {
        // Exposed launcher holes at the linked trigger tile.
        for (int hole = 0; hole < 3; ++hole) {
          tft.drawPixel(x + 3, y + 4 + hole * 3, COLOR_TRAP_METAL_DARK);
          tft.drawPixel(x + 4, y + 4 + hole * 3, COLOR_TRAP_METAL_LIGHT);
        }
        return;
      }
      if (trapID == TRAP_GREASE || trapID == TRAP_WEB ||
          trapID == TRAP_SLEEP || trapID == TRAP_COLOR_SPRAY ||
          trapID == TRAP_FIRE || trapID == TRAP_FROST ||
          trapID == TRAP_ELECTRIC || trapID == TRAP_ACID) {
        const uint16_t rune = trapID == TRAP_FIRE ? 0xFBE0 :
            trapID == TRAP_FROST ? 0x5DDF :
            trapID == TRAP_ELECTRIC ? 0xFFE0 :
            trapID == TRAP_ACID ? 0x07E0 : 0xAC1F;
        tft.drawCircle(x + 8, y + 8, 4, rune);
        tft.drawLine(x + 8, y + 3, x + 8, y + 12, rune);
        tft.drawPixel(x + 5, y + 8, COLOR_TRAP_METAL_LIGHT);
        return;
      }
      // Intact pressure plate and exposed seam: ready to fire.
      tft.drawRect(x + 3, y + 5, 10, 7, COLOR_TRAP_METAL_DARK);
      tft.drawRect(x + 4, y + 6, 8, 5, COLOR_TRAP_METAL);
      tft.drawLine(x + 5, y + 7, x + 10, y + 7, COLOR_TRAP_METAL_LIGHT);
      tft.drawLine(x + 4, y + 11, x + 11, y + 11, COLOR_TRAP_RUST);
      tft.drawPixel(x + 7, y + 9, COLOR_TRAP_BRASS);
      break;

    case TRAP_VISUAL_TRIGGERED:
      if (trapID == TRAP_COLLAPSING_PIT ||
          (trapID >= TRAP_CONCEALED_PIT && trapID <= TRAP_WEAK_LEDGE))
        break;
      if (trapID != TRAP_SPIKE_PLATE)
      {
        // A spent wall launcher is represented compactly at its linked plate.
        tft.drawRect(x + 4, y + 7, 8, 3, COLOR_TRAP_METAL_DARK);
        tft.drawLine(x + 5, y + 8, x + 10, y + 8, COLOR_TRAP_RUST);
        break;
      }
      // The supplied spike artwork is an overlay: the regular floor beneath
      // it stays intact and the persistent triggered flag selects it again
      // whenever this tile is redrawn or the room is revisited.
      drawSpriteTransparent(x, y, dungeonSpikes16x16);
      break;

    case TRAP_VISUAL_CHARGING:
    {
      uint16_t color = COLOR_TRAP_RUST;
      if (trapID == TRAP_FROST) color = 0x5DDF;
      else if (trapID == TRAP_ELECTRIC) color = 0xFFE0;
      else if (trapID == TRAP_ACID) color = 0x07E0;
      else if (trapID == TRAP_FIRE) color = 0xFBE0;
      tft.drawRect(x + 2, y + 2, 12, 12, color);
      tft.drawLine(x + 4, y + 8, x + 11, y + 8, color);
      tft.drawLine(x + 8, y + 4, x + 8, y + 11, color);
      break;
    }

    case TRAP_VISUAL_DISABLED:
      // Ordered loose spikes, plate pieces, and a tiny exposed gear read as
      // a deliberately dismantled mechanism rather than a sprung one.
      tft.drawLine(x + 3, y + 10, x + 8, y + 6, COLOR_TRAP_METAL_LIGHT);
      tft.drawLine(x + 7, y + 12, x + 12, y + 8, COLOR_TRAP_METAL);
      tft.drawRect(x + 4, y + 11, 4, 2, COLOR_TRAP_METAL_DARK);
      tft.drawPixel(x + 11, y + 11, COLOR_TRAP_BRASS);
      tft.drawPixel(x + 10, y + 12, COLOR_TRAP_BRASS);
      tft.drawPixel(x + 12, y + 12, COLOR_TRAP_BRASS);
      tft.drawPixel(x + 11, y + 13, COLOR_TRAP_BRASS);
      tft.drawPixel(x + 11, y + 12, COLOR_TRAP_METAL_DARK);
      break;

    case TRAP_VISUAL_DESTROYED:
      // Chaotic, smashed fragments distinguish destruction from careful work.
      tft.drawLine(x + 3, y + 6, x + 7, y + 12, COLOR_TRAP_DEBRIS);
      tft.drawLine(x + 6, y + 7, x + 12, y + 10, COLOR_TRAP_METAL_DARK);
      tft.drawLine(x + 4, y + 12, x + 10, y + 13, COLOR_TRAP_DEBRIS);
      tft.drawPixel(x + 11, y + 5, COLOR_TRAP_RUST);
      tft.drawPixel(x + 12, y + 12, COLOR_TRAP_RUST);
      tft.drawPixel(x + 5, y + 8, COLOR_TRAP_METAL_LIGHT);
      break;

    case TRAP_VISUAL_HIDDEN:
    default:
      break;
  }
}

void drawCollapsingPitTile(
    const DungeonRoom& room, int tileX, int tileY,
    const TrapInstance& pit)
{
  const CollapsingPitTile tile = getCollapsingPitTile(pit, tileX, tileY);
  if (!pit.triggered || tile == COLLAPSING_PIT_OUTSIDE)
    return;

  const int x = tileX * TILE_SIZE;
  const int y = tileY * TILE_SIZE;
  if (isEnvironmentalPit(pit)) {
    const int shadow = 2 + getCollapsingPitDepthFeet(pit) / 5;
    tft.drawRect(x + 1, y + 1, 14, 14, COLOR_PIT_EDGE);
    tft.fillRect(x + 2, y + 2, 12, 12, COLOR_PIT_DEPTH);
    tft.fillRect(x + 3, y + shadow, 10, 13 - shadow, COLOR_PIT_BOTTOM);
    tft.drawLine(x + 2, y + 2, x + 13, y + 2, COLOR_PIT_RIM);
    if (pit.id == TRAP_SPIKE_PIT)
      for (int offset = 4; offset <= 10; offset += 3)
        tft.drawLine(x + offset, y + 11, x + offset + 1, y + 7,
                     COLOR_TRAP_METAL_LIGHT);
    return;
  }
  if (tile == COLLAPSING_PIT_STABLE_CORNER)
  {
    const bool left = tileX < pit.x;
    const bool top = tileY < pit.y;
    const int innerX = left ? x + 10 : x;
    const int innerY = top ? y + 10 : y;
    tft.fillRect(innerX, innerY, 6, 6, COLOR_PIT_EDGE);
    tft.drawLine(left ? x + 8 : x + 7, innerY,
                 left ? x + 15 : x, innerY, COLOR_PIT_RIM);
    tft.drawLine(innerX, top ? y + 8 : y + 7,
                 innerX, top ? y + 15 : y, COLOR_PIT_RIM);
    return;
  }

  tft.fillRect(x, y, TILE_SIZE, TILE_SIZE, COLOR_PIT_DEPTH);
  tft.fillRect(x + 3, y + 3, 10, 10, COLOR_PIT_BOTTOM);
  if (tileX == pit.x - 1) tft.drawLine(x, y, x, y + 15, COLOR_PIT_RIM);
  if (tileX == pit.x + 1) tft.drawLine(x + 15, y, x + 15, y + 15, COLOR_PIT_RIM);
  if (tileY == pit.y - 1) tft.drawLine(x, y, x + 15, y, COLOR_PIT_RIM);
  if (tileY == pit.y + 1) tft.drawLine(x, y + 15, x + 15, y + 15, COLOR_PIT_RIM);
  if (hasLoweredPitRope(pit) && tileX == pit.x && tileY == pit.y)
  {
    tft.drawLine(x + 7, y, x + 7, y + 14, 0xC5A0);
    tft.drawPixel(x + 8, y + 13, 0xC5A0);
  }
  if (room.map.tiles[tileY][tileX] == TILE_CRATE)
    drawSpriteTransparent(x, y, dungeonCrate16x16);
}
}

BertramSearchVisual bertramSearchVisualAt(
    const DungeonRoom& room, int tileX, int tileY)
{
  return bertramSearchVisualAtInternal(room, tileX, tileY);
}

void drawRoom(const DungeonRoom &room) {
  for (int y = 0; y < ROOM_HEIGHT; y++) {
    for (int x = 0; x < ROOM_WIDTH; x++) {
      drawRoomTile(room, x, y);
    }
  }
}

bool isDungeonTorchTile(const DungeonRoom& room, int tileX, int tileY)
{
  if (isRiddlemanPuzzleRoom(room))
    return isBertramGateTorchTile(room, tileX, tileY);

  if (tileX <= 0 || tileX >= ROOM_WIDTH - 1 ||
      tileY < 0 || tileY >= ROOM_HEIGHT - 1 ||
      room.map.tiles[tileY][tileX] != TILE_WALL)
  {
    return false;
  }

  const TileType below = room.map.tiles[tileY + 1][tileX];
  if (below == TILE_VOID || below == TILE_WALL) return false;

  return (tileX + tileY * 3) % 6 == 1;
}

bool isBertramStudyAnimatedTile(
    const DungeonRoom& room,
    int tileX,
    int tileY)
{
  if (!isRiddlemanPuzzleRoom(room) || tileX < 0 || tileX >= ROOM_WIDTH ||
      tileY < 0 || tileY >= ROOM_HEIGHT)
    return false;

  if (room.npcSpawn.puzzleState == RIDDLE_ROOM_DOOR_OPENING &&
      isRiddlemanBossDoorTile(room, tileX, tileY))
    return true;

  const Direction direction = static_cast<Direction>(
      room.npcSpawn.lockedExitDirection);
  const int fireplaceCenter = getBertramFireplaceCenter(room, direction);
  if (fireplaceCenter >= 0)
  {
    int fireplaceX = 0;
    int fireplaceY = 0;
    getBertramStudyTile(
        direction, fireplaceCenter, 1, fireplaceX, fireplaceY);
    if (tileDistance(tileX, tileY, fireplaceX, fireplaceY) <= 2)
      return true;
  }

  int candleX = 0;
  int candleY = 0;
  getBertramStudyTile(direction, 4, 2, candleX, candleY);
  if (tileDistance(tileX, tileY, candleX, candleY) <= 1)
    return true;

  int firstX = 0;
  int firstY = 0;
  int secondX = 0;
  int secondY = 0;
  if (!getBertramGateTorchTiles(
          room, firstX, firstY, secondX, secondY))
    return false;
  return tileDistance(tileX, tileY, firstX, firstY) <= 1 ||
      tileDistance(tileX, tileY, secondX, secondY) <= 1;
}

bool isEntranceDecorFloorTile(const DungeonRoom& room, int x, int y)
{
  if (room.type != ROOM_ENTRANCE || x < 1 || y < 1 ||
      x >= ROOM_WIDTH - 1 || y >= ROOM_HEIGHT - 1 ||
      room.map.tiles[y][x] != TILE_FLOOR) return false;
  return room.map.tiles[y - 1][x] == TILE_ENTRANCE_DECOR_WALL ||
      room.map.tiles[y + 1][x] == TILE_ENTRANCE_DECOR_WALL ||
      room.map.tiles[y][x - 1] == TILE_ENTRANCE_DECOR_WALL ||
      room.map.tiles[y][x + 1] == TILE_ENTRANCE_DECOR_WALL;
}

static bool isEnvironmentalAnimationTile(const DungeonRoom& room, int x, int y)
{
  if (isHealingFountainTile(room, x, y)) return true;
  if (room.type == ROOM_ENTRANCE)
    return room.map.tiles[y][x] == TILE_ENTRANCE_DECOR_WALL ||
        isEntranceDecorFloorTile(room, x, y);
  return ordinaryRoomDecoration(dungeon, room,
      static_cast<uint8_t>(x), static_cast<uint8_t>(y)) != nullptr;
}

static void drawEnvironmentalAccent(const DungeonRoom& room, int tileX, int tileY)
{
  if (gameState != GAME_DUNGEON) return;
  const int x = tileX * TILE_SIZE, y = tileY * TILE_SIZE;
  const uint8_t phase = static_cast<uint8_t>(
      (millis() / 450u + tileX * 3 + tileY * 5) % 3u);
  if (isHealingFountainTile(room, tileX, tileY)) {
    const int ripple = 3 + ((tileX + tileY + phase * 2) % 8);
    tft.drawFastHLine(x + ripple, y + 9 + phase, 3, 0x4DFF);
    tft.drawPixel(x + 12 - phase, y + 5 + phase * 2, 0xBFFF);
    if (phase == 1) tft.drawPixel(x + 5, y + 3, 0xD7FF);
    return;
  }

  if (isDungeonTorchTile(room, tileX, tileY)) {
    const TorchFlamePalette& palette = entranceTorchPalette(
        dungeon.encounterTheme == ENCOUNTER_NONE
            ? room.encounterTheme : dungeon.encounterTheme);
    tft.drawPixel(x + 7 - phase, y + 4 - phase, palette.inner);
    if (phase == 2) tft.drawPixel(x + 9, y + 1, palette.middle);
  }
  if (!isEnvironmentalAnimationTile(room, tileX, tileY)) return;

  const EncounterTheme theme = dungeon.encounterTheme == ENCOUNTER_NONE
      ? room.encounterTheme : dungeon.encounterTheme;
  const bool wall = room.map.tiles[tileY][tileX] == TILE_WALL ||
      room.map.tiles[tileY][tileX] == TILE_ENTRANCE_DECOR_WALL;
  switch (theme) {
    case ENCOUNTER_UNDEAD:
      tft.drawPixel(x + 4 + phase * 2, y + 10 - phase, 0x4475);
      if (!wall) tft.drawFastHLine(x + 2 + phase, y + 13, 5, 0x4A2D);
      break;
    case ENCOUNTER_ABERRATION:
      if (wall) {
        tft.drawPixel(x + 5 + phase, y + 8, phase == 1 ? 0xA414 : 0x72B0);
        const bool eye = room.type == ROOM_ENTRANCE
            ? (tileX * 5 + tileY * 3) % 3 == 0
            : ordinaryRoomDecoration(dungeon, room,
                  static_cast<uint8_t>(tileX),
                  static_cast<uint8_t>(tileY)) == dungeonGrowthEye16x16;
        if (eye && (millis() / 1200u + tileX + tileY * 2) % 7u == 0u)
          tft.drawFastHLine(x + 6, y + 7, 4, 0x3909);
      } else {
        tft.drawPixel(x + 5 + phase * 2, y + 10 - (phase & 1), 0x7C66);
        if (phase == 2) tft.drawPixel(x + 9, y + 9, 0xB60A);
      }
      break;
    case ENCOUNTER_SPIDER:
      if (wall) {
        tft.drawPixel(x + 4 + phase, y + 5 + (phase & 1), 0x9CB1);
      } else {
        tft.drawPixel(x + 6 + phase, y + 8, phase == 1 ? 0xD6B6 : 0x9CF2);
        if ((tileX + tileY) % 3 == 0)
          tft.drawPixel(x + 11 - phase, y + 3 + phase, 0xAD53);
      }
      break;
    default: break;
  }
}

void requestDungeonTorchAnimationRedraw()
{
  if (gameState != GAME_DUNGEON || menuState.isOpen ||
      isCharacterSheetVisible() || isInventoryMenuOpen() ||
      dungeon.currentRoom >= dungeon.roomCount)
  {
    return;
  }

  const DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
  for (int tileY = 0; tileY < ROOM_HEIGHT; ++tileY)
    for (int tileX = 0; tileX < ROOM_WIDTH; ++tileX)
      if (isDungeonTorchTile(room, tileX, tileY) ||
          isBertramStudyAnimatedTile(room, tileX, tileY) ||
          isHealingFountainTile(room, tileX, tileY))
        markTileDirty(tileX, tileY);

  // The existing queue holds 32 tiles. Rotate through lit tiles over flame
  // frames instead of requesting a full-room redraw or starving later tiles.
  const int tileCount = ROOM_WIDTH * ROOM_HEIGHT;
  const int first = static_cast<int>(
      ((millis() / TORCH_FLAME_FRAME_DURATION_MS) * 29u) % tileCount);
  const EncounterTheme theme = dungeon.encounterTheme == ENCOUNTER_NONE
      ? room.encounterTheme : dungeon.encounterTheme;
  for (int offset = 0; offset < tileCount &&
       dirtyTileCount < MAX_DIRTY_TILES; ++offset) {
    const int index = (first + offset) % tileCount;
    const int x = index % ROOM_WIDTH, y = index / ROOM_WIDTH;
    if (isEnvironmentalAnimationTile(room, x, y) ||
        dungeonLightForTile(room, theme,
            static_cast<uint8_t>(x), static_cast<uint8_t>(y),
            getCurrentTorchAnimationFrame(0),
            static_cast<uint8_t>((millis() / 450u) & 7u)).count != 0)
      markTileDirty(x, y);
  }
}

static void drawDungeonWallTorch(
    const DungeonRoom& room,
    int tileX,
    int tileY)
{
  const int16_t x = tileX * TILE_SIZE;
  const int16_t y = tileY * TILE_SIZE;
  if (isBertramGateTorchTile(room, tileX, tileY))
  {
    const BertramPalette palette = getBertramPalette(room);
    const EncounterTheme theme = getBertramRoomTheme(room);
    tft.fillRect(x + 1, y, 14, 16, palette.stoneDark);
    tft.fillRect(x + 3, y + 1, 10, 15, palette.stone);
    tft.drawFastHLine(x + 1, y + 1, 14, palette.stoneLight);
    tft.drawFastHLine(x + 2, y + 14, 12, palette.stoneLight);
    tft.drawFastHLine(x + 3, y + 7, 10, palette.stoneDark);
    tft.drawFastVLine(x + 3, y + 2, 12, palette.stoneLight);
    if (theme == ENCOUNTER_SPIDER)
    {
      tft.drawLine(x + 4, y + 3, x + 11, y + 10, 0x8C71);
      tft.drawLine(x + 11, y + 3, x + 7, y + 7, 0xBDF7);
    }
    else if (theme == ENCOUNTER_UNDEAD)
    {
      tft.drawPixel(x + 6, y + 10, 0xD69A);
      tft.drawPixel(x + 9, y + 10, 0xD69A);
      tft.drawFastHLine(x + 6, y + 12, 4, 0x8C71);
    }
    else if (theme == ENCOUNTER_ABERRATION)
    {
      tft.drawLine(x + 5, y + 13, x + 8, y + 8, palette.accent);
      tft.drawLine(x + 8, y + 8, x + 11, y + 13, 0x2452);
    }
    else
    {
      tft.drawPixel(x + 5, y + 11, 0xC5A0);
      tft.drawPixel(x + 10, y + 11, 0x7920);
    }
  }
  tft.fillRect(x + 7, y + 8, 2, 6, 0x4964);
  tft.drawPixel(x + 8, y + 10, 0xB48C);
  tft.drawFastHLine(x + 5, y + 13, 3, 0x39E7);
  const uint8_t frame = getCurrentTorchAnimationFrame(
      static_cast<uint8_t>((tileX + tileY * 2) & 3));
  const EncounterTheme theme = dungeon.encounterTheme == ENCOUNTER_NONE
      ? room.encounterTheme : dungeon.encounterTheme;
  drawTorchFlame(x + 4, y + 1, frame, entranceTorchPalette(theme));
}

void drawTile(const DungeonRoom& room, int tileX, int tileY, TileType tile) {
  uint16_t color = COLOR_VOID;

  switch (tile) {
    case TILE_WALL:
      drawLitBitmap(room, tileX, tileY, wallStone(room, tileX, tileY), true);
      return;

    case TILE_FLOOR:
      drawLitBitmap(room, tileX, tileY, floorStone(room, tileX, tileY), true);
      return;

    case TILE_RUBBLE:
      // The supplied rubble art is transparent, so retain the regular floor
      // beneath its broken-stone overlay rather than drawing magenta pixels.
      drawLitBitmap(room, tileX, tileY, floorStone(room, tileX, tileY), true);
      {
        const uint8_t variant = dungeonFloorStoneVariant(
            dungeonStoneSeed(dungeon) ^ 0x53656172u,
            dungeonStoneRoomKey(room), uint8_t(tileX), uint8_t(tileY)) % 3;
        const uint16_t* rubble = variant == 0 ? dungeonRubble16x16 :
            dungeonRubbleVariation16x16[variant - 1];
        drawLitSprite(room, tileX, tileY, rubble);
      }
      return;

    case TILE_BARREL_DEBRIS:
    {
      drawLitBitmap(room, tileX, tileY, floorStone(room, tileX, tileY), true);
      drawLitSprite(room, tileX, tileY, dungeonBarrelDebris16x16);
      return;
    }

    case TILE_PILLAR:
      // Pillars are transparent blocking dressing over the normal floor.
      drawLitBitmap(room, tileX, tileY, floorStone(room, tileX, tileY), true);
      drawLitSprite(room, tileX, tileY, dungeonPillar16x16);
      return;

    case TILE_STATUE:
    case TILE_BRAZIER:
    case TILE_CRATE:
    case TILE_BARREL:
    case TILE_WOODEN_CHAIR:
    case TILE_WOODEN_DRAWERS:
    case TILE_BELL_LOW:
    case TILE_BELL_MID:
    case TILE_BELL_HIGH:
    {
      const uint16_t* furnishing = dungeonStatue16x16;
      if (tile == TILE_BRAZIER)
        furnishing = dungeonBrazier16x16;
      else if (tile == TILE_CRATE)
        furnishing = dungeonCrate16x16;
      else if (tile == TILE_BARREL)
        furnishing = dungeonBarrel16x16;
      else if (tile == TILE_WOODEN_CHAIR)
        furnishing = dungeonChair16x16;
      else if (tile == TILE_WOODEN_DRAWERS)
        furnishing = dungeonDrawers16x16;
      else if (tile == TILE_BELL_LOW)
        furnishing = bellLow16x16;
      else if (tile == TILE_BELL_MID)
        furnishing = bellMid16x16;
      else if (tile == TILE_BELL_HIGH)
        furnishing = bellHigh16x16;

      drawLitBitmap(room, tileX, tileY, floorStone(room, tileX, tileY), true);
      drawLitSprite(room, tileX, tileY, furnishing);
      return;
    }

    case TILE_BELL_LISTEN_RUNE:
      drawLitBitmap(room, tileX, tileY, floorStone(room, tileX, tileY), true);
      drawLitSprite(room, tileX, tileY, bellListenRune16x16);
        tft.drawRoundRect(tileX*TILE_SIZE+1,tileY*TILE_SIZE+1,14,14,2,ST77XX_WHITE);
      return;

    case TILE_DOOR:
      drawLitBitmap(room, tileX, tileY, dungeonDoor16x16);
      return;

    case TILE_TRAP:
      // A trap marker is a hidden feature, not visible terrain.
      drawLitBitmap(room, tileX, tileY, floorStone(room, tileX, tileY), true);
      return;

    case TILE_FOUNTAIN:
      // The room-aware painter supplies the proper multi-tile artwork.
      return;

    default:
      color = COLOR_VOID;
      break;
  }

  tft.fillRect(
    tileX * TILE_SIZE,
    tileY * TILE_SIZE,
    TILE_SIZE,
    TILE_SIZE,
    color);
}

// Compact original 16x16 RGB565 pixel art. The masks live in flash; no room
// sprite buffers or per-frame allocations are needed. Magenta is transparent.
struct EntrancePixelSprite {
  uint16_t rows[16];
  uint16_t color;
};

static constexpr EntrancePixelSprite entranceBanner = {{
  0x1FF8,0x1FF8,0x0FF0,0x0FF0,0x0FF0,0x0FF0,0x0FF0,0x0FF0,
  0x0FF0,0x0FF0,0x0FF0,0x0FF0,0x0DB0,0x0DB0,0x0920,0x0000}, 0xA003};

static void drawEntrancePixelSprite(int x, int y,
                                    const EntrancePixelSprite& sprite)
{
  for (uint8_t row = 0; row < 16; ++row)
    for (uint8_t column = 0; column < 16; ++column)
      if (sprite.rows[row] & (0x8000u >> column))
        tft.drawPixel(x + column, y + row, sprite.color);
}

static void drawEntranceWallDecor(const DungeonRoom& room, int tileX, int tileY)
{
  const int x = tileX * TILE_SIZE, y = tileY * TILE_SIZE;
  const uint8_t kind = static_cast<uint8_t>((tileX * 5 + tileY * 3) % 3);
  switch (room.encounterTheme) {
    case ENCOUNTER_GOBLIN:
      if (kind == 0) {
        drawEntrancePixelSprite(x, y, entranceBanner);
        tft.drawFastVLine(x + 7, y + 3, 7, 0xFBA0);
      } else drawLitSprite(room, tileX, tileY, kind == 1
          ? dungeonRack16x16 : dungeonShield16x16);
      break;
    case ENCOUNTER_UNDEAD:
      drawLitSprite(room, tileX, tileY, kind == 0 ? dungeonSkull16x16
          : kind == 1 ? dungeonWeb16x16 : dungeonBones16x16);
      break;
    case ENCOUNTER_ABERRATION:
      drawLitSprite(room, tileX, tileY, kind == 0
          ? dungeonGrowthEye16x16 : dungeonGrowth16x16);
      break;
    case ENCOUNTER_SPIDER:
      drawLitSprite(room, tileX, tileY, kind == 0 ? dungeonWeb16x16
          : kind == 1 ? dungeonWebAlt16x16 : dungeonClaws16x16);
      break;
    default: break;
  }
}

static void drawEntranceFloorDecor(const DungeonRoom& room, int tileX, int tileY)
{
  if (!isEntranceDecorFloorTile(room, tileX, tileY)) return;
  const int x = tileX * TILE_SIZE, y = tileY * TILE_SIZE;
  const bool alcove = tileY >= ENTRANCE_SERVICE_ALCOVE_Y;
  const uint8_t kind = static_cast<uint8_t>((tileX + tileY * 7) % 3);
  switch (room.encounterTheme) {
    case ENCOUNTER_GOBLIN:
      if (alcove) drawLitSprite(room, tileX, tileY, kind == 0
          ? dungeonBarrel16x16 : dungeonCrate16x16);
      else drawLitSprite(room, tileX, tileY, kind == 0
          ? dungeonJunkAlt16x16 : dungeonJunk16x16);
      break;
    case ENCOUNTER_UNDEAD:
      drawLitSprite(room, tileX, tileY, alcove
          ? (kind == 0 ? dungeonSarcophagus16x16
              : kind == 1 ? dungeonCoffin16x16 : dungeonUrn16x16)
          : (kind == 0 ? dungeonSkull16x16
              : kind == 1 ? dungeonBones16x16 : dungeonBonesAlt16x16));
      break;
    case ENCOUNTER_ABERRATION:
    {
      const bool bright = (getCurrentTorchAnimationFrame(
          static_cast<uint8_t>(tileX + tileY)) & 1) != 0;
      drawLitSprite(room, tileX, tileY, kind == 0
          ? dungeonSlimeAlt16x16 : dungeonSlime16x16);
      if (bright) tft.drawPixel(x + 7, y + 11, 0x8C86);
      if (alcove) {
        tft.fillTriangle(x + 7, y + 3, x + 3, y + 12,
                         x + 11, y + 12, bright ? 0xA4B4 : 0x7BF1);
        tft.drawPixel(x + 7, y + 4, 0xC5D8);
      }
      break;
    }
    case ENCOUNTER_SPIDER:
      drawLitSprite(room, tileX, tileY, alcove
          ? (kind == 0 ? dungeonEggSacAlt16x16 : dungeonEggSac16x16)
          : (kind == 0 ? dungeonClawsAlt16x16 : dungeonClaws16x16));
      break;
    default: break;
  }
}

void drawRoomTile(const DungeonRoom& room, int tileX, int tileY)
{
  if (tileX < 0 || tileX >= ROOM_WIDTH ||
      tileY < 0 || tileY >= ROOM_HEIGHT)
  {
    return;
  }

  if (room.map.tiles[tileY][tileX] == TILE_NUMBER_PUZZLE)
    drawNumberTile(room, tileX, tileY);
  else if (room.map.tiles[tileY][tileX] == TILE_NUMBER_CLUE_PLAQUE)
    drawNumberCluePlaque(room, tileX, tileY);
  else if (isHealingFountainTile(room, tileX, tileY))
    drawHealingFountainTile(room, tileX, tileY);
  else if (room.map.tiles[tileY][tileX] == TILE_BRAZIER &&
           getBrazierPuzzleIndexAt(room, tileX, tileY) >= 0)
  {
    drawLitBitmap(room, tileX, tileY, floorStone(room, tileX, tileY), true);
    drawLitSprite(room, tileX, tileY,
                  getBrazierSpriteForRoomTile(room, tileX, tileY));
  }
  else if (room.type == ROOM_ENTRANCE &&
           room.map.tiles[tileY][tileX] == TILE_ENTRANCE_DECOR_WALL) {
    drawTile(room, tileX, tileY, TILE_WALL);
    drawEntranceWallDecor(room, tileX, tileY);
  }
  else
    drawTile(room, tileX, tileY, room.map.tiles[tileY][tileX]);

  if (const uint16_t* dressing = ordinaryRoomDecoration(
          dungeon, room, static_cast<uint8_t>(tileX),
          static_cast<uint8_t>(tileY)))
    drawLitSprite(room, tileX, tileY, dressing);

  if (room.type == ROOM_ENTRANCE)
    drawEntranceFloorDecor(room, tileX, tileY);

  drawBertramStudyTile(room, tileX, tileY);

  const TrapInstance* collapsedPit =
      getTriggeredCollapsingPitAt(room, tileX, tileY);
  if (collapsedPit != nullptr)
    drawCollapsingPitTile(room, tileX, tileY, *collapsedPit);
  if (room.secret.kind != SECRET_NONE && room.secret.state != SECRET_HIDDEN &&
      room.secret.tile == tileY * ROOM_WIDTH + tileX) {
    const int x = tileX * TILE_SIZE, y = tileY * TILE_SIZE;
    if (room.secret.kind == SECRET_POOL) {
      tft.fillCircle(x + 8, y + 8, 5, 0x1228);
      tft.drawLine(x + 5, y + 7, x + 10, y + 7, 0x34B0);
      if (room.secret.state == SECRET_REVEALED)
        tft.drawPixel(x + 9, y + 10, COLOR_TRAP_BRASS);
    } else if (room.secret.kind == SECRET_BRANCH && room.secret.state == SECRET_REVEALED) {
      tft.drawRect(x + 3, y + 2, 10, 13, COLOR_PIT_RIM);
      tft.drawPixel(x + 10, y + 9, COLOR_TRAP_BRASS);
    } else if (room.secret.state == SECRET_REVEALED) {
      tft.drawLine(x + 4, y + 10, x + 7, y + 6, COLOR_PIT_RIM);
      tft.drawLine(x + 7, y + 6, x + 12, y + 8, COLOR_TRAP_BRASS);
    }
  }
  for (const auto& gear : room.terrainGear) {
    if (!terrainGearCoversTile(gear, tileX, tileY)) continue;
    const int x = tileX * TILE_SIZE, y = tileY * TILE_SIZE;
    const int index = tileY * ROOM_WIDTH + tileX;
    if (gear.kind == TerrainGearKind::Gap) {
      if (!hasTerrainPlank(room, tileX, tileY))
        tft.fillRect(x + 1, y + 1, 14, 14, 0x18C3);
    }
    else if (gear.kind == TerrainGearKind::Plank) {
      const bool horizontal = gear.first / ROOM_WIDTH == gear.second / ROOM_WIDTH;
      tft.fillRect(x + (horizontal ? 0 : 4), y + (horizontal ? 4 : 0),
                   horizontal ? 16 : 8, horizontal ? 8 : 16, 0xA5AA);
      for (int row = 5; row < 12; row += 3)
        if (horizontal) tft.drawFastHLine(x, y + row, 16, 0x6BC6);
        else tft.drawFastVLine(x + row, y, 16, 0x6BC6);
    } else if (isTerrainRope(gear.kind) || gear.kind == TerrainGearKind::Ladder) {
      const int other = index == gear.first ? gear.second : gear.first;
      const int edgeX = other % ROOM_WIDTH == tileX ? 8 :
                        other % ROOM_WIDTH < tileX ? 0 : 15;
      const int edgeY = other / ROOM_WIDTH == tileY ? 8 :
                        other / ROOM_WIDTH < tileY ? 0 : 15;
      const bool ladder = gear.kind == TerrainGearKind::Ladder;
      const int dx = ladder && edgeX == 8 ? 3 : 0;
      const int dy = ladder && edgeY == 8 ? 3 : 0;
      tft.drawLine(x + 8 - dx, y + 8 - dy, x + edgeX - dx, y + edgeY - dy, 0x6BC6);
      tft.drawLine(x + 8 + dx, y + 8 + dy, x + edgeX + dx, y + edgeY + dy, 0xD6B1);
      if (ladder) {
        tft.drawLine(x + 8 - dx, y + 8 - dy, x + 8 + dx, y + 8 + dy, 0xC58E);
        tft.drawLine(x + (8 + edgeX) / 2 - dx, y + (8 + edgeY) / 2 - dy,
                     x + (8 + edgeX) / 2 + dx, y + (8 + edgeY) / 2 + dy, 0xC58E);
      } else if (index == gear.first) {
        tft.drawCircle(x + 8, y + 8, 2, 0xBDD6);
      }
    } else if (gear.kind == TerrainGearKind::Chalk) {
      tft.drawLine(x + 4, y + 10, x + 8, y + 5, 0xDEDB);
      tft.drawLine(x + 8, y + 5, x + 12, y + 9, 0xDEDB);
    } else if (gear.kind == TerrainGearKind::Piton ||
               gear.kind == TerrainGearKind::Anchor ||
               gear.kind == TerrainGearKind::DifficultAnchor) {
      tft.drawCircle(x + 8, y + 8, 2, 0xBDD6);
      tft.drawPixel(x + 8, y + 10, 0x7BEF);
    } else if (gear.kind == TerrainGearKind::Wedge) {
      tft.drawLine(x + 5, y + 11, x + 10, y + 7, 0xC618);
    }
  }
  if (dungeon.currentRoom<dungeon.roomCount && &room==&dungeon.rooms[dungeon.currentRoom] &&
      isCurrentBellVisuallyRingingAt(tileX,tileY,millis())) {
    const int x=tileX*TILE_SIZE,y=tileY*TILE_SIZE;
    tft.drawLine(x,y+4,x+1,y+6,ST77XX_WHITE);
    tft.drawLine(x,y+9,x+1,y+11,ST77XX_WHITE);
    tft.drawLine(x+15,y+4,x+14,y+6,ST77XX_WHITE);
    tft.drawLine(x+15,y+9,x+14,y+11,ST77XX_WHITE);
  }
  drawSuspicionClue(tileX, tileY, getSuspicionAt(room, tileX, tileY));

  const TrapInstance* trap = getTrapAt(room, tileX, tileY);
  if (trap != nullptr)
    drawTrapStateArt(tileX, tileY, trap->id, getTrapVisualState(*trap));
  if (isDungeonTorchTile(room, tileX, tileY))
    drawDungeonWallTorch(room, tileX, tileY);
  drawEnvironmentalAccent(room, tileX, tileY);
  drawElementalVisualOverlay(tileX, tileY);
  const DungeonFurnitureInstance* furniture =
      getDungeonFurnitureAt(room, tileX, tileY);
  if (furniture && furniture->mimicDetected) {
    const int x = tileX * TILE_SIZE, y = tileY * TILE_SIZE;
    tft.drawLine(x + 2, y + 2, x + 5, y + 2, COLOR_MIMIC_DISCOVERED);
    tft.drawLine(x + 2, y + 2, x + 2, y + 5, COLOR_MIMIC_DISCOVERED);
    tft.drawLine(x + 10, y + 13, x + 13, y + 13, COLOR_MIMIC_DISCOVERED);
    tft.drawLine(x + 13, y + 10, x + 13, y + 13, COLOR_MIMIC_DISCOVERED);
  }
}
