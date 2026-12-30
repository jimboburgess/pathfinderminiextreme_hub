#ifndef PATHFINDERMINIEXTREME_025_ROOMDRAW_H
#define PATHFINDERMINIEXTREME_025_ROOMDRAW_H

#include "dungeon.h"

void drawRoom(const DungeonRoom& room);
void drawTile(const DungeonRoom& room, int tileX, int tileY, TileType tile);

// Draws persistent room dressing over the base terrain. Suspicion clues are
// deliberately independent of traps, so this renders harmless clues too.
void drawRoomTile(const DungeonRoom& room, int tileX, int tileY);
bool isDungeonTorchTile(const DungeonRoom& room, int tileX, int tileY);
bool isEntranceDecorFloorTile(const DungeonRoom& room, int x, int y);
enum class BertramSearchVisual : uint8_t {
  NONE, BOOKSHELF, FIREPLACE, HEARTH, RUG, DESK, CLUTTER, BOSS_DOOR
};
// Read-only mirror of the study artwork selection for Search narration.
BertramSearchVisual bertramSearchVisualAt(
    const DungeonRoom& room, int tileX, int tileY);
bool isBertramStudyAnimatedTile(
    const DungeonRoom& room, int tileX, int tileY);
void requestDungeonTorchAnimationRedraw();

#endif // PATHFINDERMINIEXTREME_025_ROOMDRAW_H
