#ifndef PFME_DUNGEON_LIGHTING_H
#define PFME_DUNGEON_LIGHTING_H

#include <stdint.h>

struct DungeonRoom;
enum EncounterTheme : uint8_t;

struct DungeonLightSource {
  int16_t pixelX = 0;
  int16_t pixelY = 0;
  uint16_t color = 0;
  uint8_t radius = 0;
  uint8_t strength = 0;
};

struct DungeonLightTile {
  DungeonLightSource sources[8] = {};
  uint8_t count = 0;
};

// Source collection and occlusion are tile-based; the fade is pixel-based.
// The callers supply existing animation phases so tests and every display
// target use the same integer RGB565 calculation.
DungeonLightTile dungeonLightForTile(
    const DungeonRoom& room, EncounterTheme theme, uint8_t tileX,
    uint8_t tileY, uint8_t torchFrame, uint8_t fountainPhase);
uint8_t dungeonLightStrengthAt(
    const DungeonLightTile& light, int pixelX, int pixelY);
uint16_t shadeDungeonLightPixel(
    const DungeonLightTile& light, uint16_t original,
    int pixelX, int pixelY);

#endif
