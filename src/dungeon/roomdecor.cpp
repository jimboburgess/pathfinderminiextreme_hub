#include "roomdecor.h"

#include "dungeon.h"
#include "graphics/dungeonart.h"
#include "graphics/dungeonstone.h"

namespace {
bool isWall(TileType tile) { return tile == TILE_WALL; }
bool isFloor(TileType tile) { return tile == TILE_FLOOR; }
TileType tileAt(const DungeonRoom& room, int x, int y)
{
  return x >= 0 && x < ROOM_WIDTH && y >= 0 && y < ROOM_HEIGHT
      ? room.map.tiles[y][x] : TILE_VOID;
}

bool nearProtectedContent(const DungeonRoom& room, int x, int y)
{
  for (int dy = -1; dy <= 1; ++dy)
    for (int dx = -1; dx <= 1; ++dx) {
      const TileType tile = tileAt(room, x + dx, y + dy);
      if (tile == TILE_DOOR || tile == TILE_PLAYER_START ||
          tile == TILE_ENEMY_START || tile == TILE_SKELETON_MAGE_START ||
          tile == TILE_SKELETON_START ||
          tile == TILE_GIANT_SPIDER_START ||
          tile == TILE_MEDIUM_SPIDER_START || tile == TILE_CHEST_SPAWN ||
          tile == TILE_MIMIC_CHEST_SPAWN || tile == TILE_LOOT_SPAWN ||
          tile == TILE_NPC_SPAWN || tile == TILE_FOUNTAIN ||
          tile == TILE_NUMBER_PUZZLE || tile == TILE_NUMBER_CLUE_PLAQUE ||
          tile == TILE_BRAZIER || tile == TILE_CRATE ||
          tile == TILE_BARREL || tile == TILE_WOODEN_CHAIR ||
          tile == TILE_WOODEN_DRAWERS)
        return true;
    }
  return false;
}

uint32_t mix(uint32_t value)
{
  value ^= value >> 16;
  value *= 0x7feb352du;
  value ^= value >> 15;
  value *= 0x846ca68bu;
  return value ^ (value >> 16);
}

const uint16_t* themedSprite(EncounterTheme theme, bool wall,
                             uint8_t variation)
{
  switch (theme) {
    case ENCOUNTER_GOBLIN:
      return wall ? (variation & 1 ? dungeonRack16x16 : dungeonShield16x16)
          : (variation & 1 ? dungeonJunk16x16 : dungeonJunkAlt16x16);
    case ENCOUNTER_UNDEAD:
      return wall ? (variation & 1 ? dungeonCoffin16x16
                                   : dungeonSarcophagus16x16)
          : (variation == 0 ? dungeonUrn16x16
              : variation == 1 ? dungeonBones16x16 : dungeonSkull16x16);
    case ENCOUNTER_ABERRATION:
      return wall ? (variation & 1 ? dungeonGrowthEye16x16
                                   : dungeonGrowth16x16)
          : (variation & 1 ? dungeonSlime16x16 : dungeonSlimeAlt16x16);
    case ENCOUNTER_SPIDER:
      return wall ? (variation & 1 ? dungeonWeb16x16 : dungeonWebAlt16x16)
          : (variation == 0 ? dungeonEggSac16x16
              : variation == 1 ? dungeonEggSacAlt16x16 : dungeonClaws16x16);
    default: return nullptr;
  }
}
}

const uint16_t* ordinaryRoomDecoration(
    const Dungeon& world, const DungeonRoom& room, uint8_t x, uint8_t y)
{
  if (room.type != ROOM_EMPTY && room.type != ROOM_COMBAT &&
      room.type != ROOM_AMBUSH)
    return nullptr;
  const EncounterTheme theme = world.encounterTheme == ENCOUNTER_NONE
      ? room.encounterTheme : world.encounterTheme;
  if (theme < ENCOUNTER_GOBLIN || theme > ENCOUNTER_SPIDER ||
      x >= ROOM_WIDTH || y >= ROOM_HEIGHT)
    return nullptr;

  const TileType tile = room.map.tiles[y][x];
  const bool wall = isWall(tile);
  if (!wall && !isFloor(tile)) return nullptr;
  const bool besideWall = isWall(tileAt(room, x, y - 1)) ||
      isWall(tileAt(room, x, y + 1)) ||
      isWall(tileAt(room, x - 1, y)) ||
      isWall(tileAt(room, x + 1, y));
  const bool besideFloor = isFloor(tileAt(room, x, y - 1)) ||
      isFloor(tileAt(room, x, y + 1)) ||
      isFloor(tileAt(room, x - 1, y)) ||
      isFloor(tileAt(room, x + 1, y));
  if ((wall && !besideFloor) || (!wall && !besideWall) ||
      nearProtectedContent(room, x, y))
    return nullptr;

  // An occasional mirrored pair gives Crypt burial recesses an orderly feel.
  // The same floor-side urns remain nonblocking and follow the wall geometry.
  if (theme == ENCOUNTER_UNDEAD && room.shape == SHAPE_SQUARE &&
      (dungeonStoneRoomKey(room) ^ dungeonStoneSeed(world)) % 4u == 0u &&
      (x == 4 || x == ROOM_WIDTH - 5) && (y == 0 || y == 1) &&
      ((wall && y == 0) || (!wall && y == 1)))
    return wall ? dungeonCoffin16x16 : dungeonUrn16x16;

  const uint32_t seed = dungeonStoneSeed(world) ^ dungeonStoneRoomKey(room);
  const uint8_t blockX = x / 4, blockY = y / 4;
  const uint32_t cluster = mix(seed ^ (uint32_t(blockX) * 0x9e3779b9u) ^
                               (uint32_t(blockY) * 0x85ebca6bu));
  if (cluster % 100u >= 10u) return nullptr; // Sparse, room-sized clusters.
  const int centerX = blockX * 4 + ((cluster >> 8) & 3u);
  const int centerY = blockY * 4 + ((cluster >> 10) & 3u);
  const int distance = (x > centerX ? x - centerX : centerX - x) +
      (y > centerY ? y - centerY : centerY - y);
  if (distance > 2) return nullptr;
  const uint8_t variation = static_cast<uint8_t>(
      (cluster >> 16) + x * 3u + y * 5u) % 3u;
  return themedSprite(theme, wall, variation);
}
