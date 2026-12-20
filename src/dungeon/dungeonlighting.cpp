#include "dungeonlighting.h"

#include "dungeon.h"
#include "fountain.h"
#include "roomdraw.h"
#include "graphics/elementalvisual.h"
#include "graphics/torchflame.h"

namespace {
bool opaque(TileType tile)
{
  return tile == TILE_WALL || tile == TILE_ENTRANCE_DECOR_WALL ||
      tile == TILE_DOOR;
}

bool lightPathOpen(const DungeonRoom& room, int sourceX, int sourceY,
                   int targetX, int targetY)
{
  int x = sourceX, y = sourceY;
  const int dx = targetX > sourceX ? targetX - sourceX : sourceX - targetX;
  const int dy = targetY > sourceY ? targetY - sourceY : sourceY - targetY;
  const int stepX = targetX > sourceX ? 1 : -1;
  const int stepY = targetY > sourceY ? 1 : -1;
  int error = dx - dy;
  while (x != targetX || y != targetY) {
    const int twice = error * 2;
    const bool moveX = twice > -dy;
    const bool moveY = twice < dx;
    const int nextX = x + (moveX ? stepX : 0);
    const int nextY = y + (moveY ? stepY : 0);
    if (moveX && moveY &&
        opaque(room.map.tiles[y][nextX]) &&
        opaque(room.map.tiles[nextY][x])) return false;
    if ((nextX != targetX || nextY != targetY) &&
        opaque(room.map.tiles[nextY][nextX])) return false;
    x = nextX;
    y = nextY;
    if (moveX) error -= dy;
    if (moveY) error += dx;
  }
  return true;
}

void addSource(DungeonLightTile& light, int px, int py,
               uint16_t color, uint8_t radius, uint8_t strength)
{
  if (light.count >= sizeof(light.sources) / sizeof(light.sources[0]))
    return;
  DungeonLightSource& source = light.sources[light.count++];
  source.pixelX = static_cast<int16_t>(px);
  source.pixelY = static_cast<int16_t>(py);
  source.color = color;
  source.radius = radius;
  source.strength = strength;
}

int approximateDistance(int dx, int dy)
{
  if (dx < 0) dx = -dx;
  if (dy < 0) dy = -dy;
  return dx > dy ? dx + dy / 2 : dy + dx / 2;
}

uint8_t sourceStrength(const DungeonLightSource& source,
                       int pixelX, int pixelY)
{
  // A one-pixel stable variation softens visible circular bands.
  const int jitter = ((pixelX * 13 + pixelY * 7) & 3) - 1;
  const int distance = approximateDistance(
      pixelX - source.pixelX, pixelY - source.pixelY) + jitter;
  if (distance >= source.radius) return 0;
  const int remaining = source.radius - (distance > 0 ? distance : 0);
  return static_cast<uint8_t>(remaining * source.strength / source.radius);
}
}

DungeonLightTile dungeonLightForTile(
    const DungeonRoom& room, EncounterTheme theme, uint8_t tileX,
    uint8_t tileY, uint8_t torchFrame, uint8_t fountainPhase)
{
  DungeonLightTile light{};
  if (tileX >= ROOM_WIDTH || tileY >= ROOM_HEIGHT) return light;
  const TorchFlamePalette& palette = entranceTorchPalette(theme);
  static constexpr int8_t flicker[4] = {-2, 1, 3, 0};
  for (int sy = tileY > 3 ? tileY - 3 : 0;
       sy <= tileY + 3 && sy < ROOM_HEIGHT; ++sy)
    for (int sx = tileX > 3 ? tileX - 3 : 0;
         sx <= tileX + 3 && sx < ROOM_WIDTH; ++sx) {
      if (!isDungeonTorchTile(room, sx, sy) ||
          !lightPathOpen(room, sx, sy, tileX, tileY)) continue;
      const uint8_t frame = static_cast<uint8_t>(
          (torchFrame + ((sx + sy * 2) & 3)) & 3);
      addSource(light, sx * 16 + 8, sy * 16 + 7,
                palette.middle, 50,
                static_cast<uint8_t>(43 + flicker[frame]));
    }

  if (room.fountain.active) {
    const int sourceX = room.fountain.x;
    const int sourceY = room.fountain.y + HEALING_FOUNTAIN_HEIGHT - 1;
    const int dx = sourceX + 1 > tileX
        ? sourceX + 1 - tileX : tileX - sourceX - 1;
    const int dy = sourceY > tileY ? sourceY - tileY : tileY - sourceY;
    if (dx <= 2 && dy <= 2 &&
        lightPathOpen(room, sourceX + 1, sourceY, tileX, tileY)) {
      static constexpr int8_t pulse[8] = {-6, -4, -1, 3, 6, 3, -1, -4};
      addSource(light, (sourceX + 1) * 16, sourceY * 16 + 8,
                0x5DFF, 38,
                static_cast<uint8_t>(34 + pulse[fountainPhase & 7]));
    }
  }
  return light;
}

uint8_t dungeonLightStrengthAt(
    const DungeonLightTile& light, int pixelX, int pixelY)
{
  unsigned strength = 0;
  for (uint8_t i = 0; i < light.count; ++i)
    strength += sourceStrength(light.sources[i], pixelX, pixelY);
  return static_cast<uint8_t>(strength > 72 ? 72 : strength);
}

uint16_t shadeDungeonLightPixel(
    const DungeonLightTile& light, uint16_t original,
    int pixelX, int pixelY)
{
  // The unlit baseline remains legible. Light colors blend after darkening;
  // overlapping sources average their hue and cap total intensity.
  const uint16_t ambient = blendRGB565(original, 0x0000, 14);
  unsigned total = 0, red = 0, green = 0, blue = 0;
  for (uint8_t i = 0; i < light.count; ++i) {
    const DungeonLightSource& source = light.sources[i];
    const uint8_t strength = sourceStrength(source, pixelX, pixelY);
    if (!strength) continue;
    total += strength;
    red += ((source.color >> 11) & 31u) * strength;
    green += ((source.color >> 5) & 63u) * strength;
    blue += (source.color & 31u) * strength;
  }
  if (!total) return ambient;
  const uint16_t hue = static_cast<uint16_t>(
      ((red / total) << 11) | ((green / total) << 5) | (blue / total));
  return blendRGB565(ambient, hue,
      static_cast<uint8_t>(total > 72 ? 72 : total));
}
