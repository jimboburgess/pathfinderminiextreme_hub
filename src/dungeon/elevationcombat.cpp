#include "dungeon/elevationcombat.h"

#include <stdlib.h>
#include "data/entities.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "dungeon/dungeon.h"
#include "dungeon/elevation.h"
#include "dungeon/flight.h"
#include "map/activemap.h"

namespace {
const RoomMap* activeElevationMap()
{
    return gameState == GAME_DUNGEON && dungeon.currentRoom < dungeon.roomCount
        ? &dungeon.rooms[dungeon.currentRoom].map : nullptr;
}

int tileLevel(const RoomMap* map, int x, int y)
{
    ElevationTile tile;
    return map && getTileElevation(*map, x, y, tile) ? tile.level : 0;
}

int chebyshev3(int x1, int y1, int z1, int x2, int y2, int z2)
{
    int distance = abs(x2 - x1);
    if (abs(y2 - y1) > distance) distance = abs(y2 - y1);
    if (abs(z2 - z1) > distance) distance = abs(z2 - z1);
    return distance;
}

// A vertical lip on the edge immediately in front of the target gives
// partial cover. A stair or ramp edge never grants ledge cover by itself.
bool verticalLipAtTarget(const RoomMap& map, int previousX, int previousY,
                         int targetX, int targetY)
{
    ElevationTile previous, target;
    if (!getTileElevation(map, previousX, previousY, previous) ||
        !getTileElevation(map, targetX, targetY, target) ||
        target.level <= previous.level) return false;
    ElevationTransition transition;
    if (abs(targetX - previousX) + abs(targetY - previousY) == 1)
        return getElevationTransition(map, previousX, previousY,
                                      targetX, targetY, transition) &&
               transition == ELEVATION_VERTICAL_FACE;
    // Bresenham diagonals cross one of these two cardinal edges.
    return (getElevationTransition(map, previousX, targetY,
                                   targetX, targetY, transition) &&
            transition == ELEVATION_VERTICAL_FACE) ||
           (getElevationTransition(map, targetX, previousY,
                                   targetX, targetY, transition) &&
            transition == ELEVATION_VERTICAL_FACE);
}

bool targetHasLedgeCover(const RoomMap& map, int startX, int startY,
                         int targetX, int targetY)
{
    int x = startX, y = startY;
    const int dx = abs(targetX - startX), dy = abs(targetY - startY);
    const int sx = startX < targetX ? 1 : -1;
    const int sy = startY < targetY ? 1 : -1;
    int error = dx - dy;
    while (x != targetX || y != targetY) {
        const int previousX = x, previousY = y;
        const int doubled = error * 2;
        if (doubled > -dy) { error -= dy; x += sx; }
        if (doubled < dx) { error += dx; y += sy; }
        if (x == targetX && y == targetY)
            return verticalLipAtTarget(map, previousX, previousY, x, y);
    }
    return false;
}
}

int getCombatDistanceTiles(const Entity& attacker, const Entity& target)
{
    int best = 32767;
    for (int ay = attacker.y; ay < attacker.y + getEntityTileHeight(attacker); ++ay)
        for (int ax = attacker.x; ax < attacker.x + getEntityTileWidth(attacker); ++ax)
            for (int ty = target.y; ty < target.y + getEntityTileHeight(target); ++ty)
                for (int tx = target.x; tx < target.x + getEntityTileWidth(target); ++tx) {
                    const int distance = chebyshev3(ax, ay,
                        getEffectiveElevationLevel(attacker, ax, ay),
                        tx, ty, getEffectiveElevationLevel(target, tx, ty));
                    if (distance < best) best = distance;
                }
    return best == 32767 ? 0 : best;
}

int getCombatDistanceToTile(const Entity& attacker, int x, int y)
{
    const RoomMap* map = activeElevationMap();
    int best = 32767;
    for (int ay = attacker.y; ay < attacker.y + getEntityTileHeight(attacker); ++ay)
        for (int ax = attacker.x; ax < attacker.x + getEntityTileWidth(attacker); ++ax) {
            const int distance = chebyshev3(ax, ay,
                                            getEffectiveElevationLevel(attacker, ax, ay),
                                            x, y, tileLevel(map, x, y));
            if (distance < best) best = distance;
        }
    return best == 32767 ? 0 : best;
}

int getElevationAttackModifier(const Entity& attacker, const Entity& target)
{
    if (!activeElevationMap()) return 0;
    int best = 32767, difference = 0;
    for (int ay = attacker.y; ay < attacker.y + getEntityTileHeight(attacker); ++ay)
        for (int ax = attacker.x; ax < attacker.x + getEntityTileWidth(attacker); ++ax)
            for (int ty = target.y; ty < target.y + getEntityTileHeight(target); ++ty)
                for (int tx = target.x; tx < target.x + getEntityTileWidth(target); ++tx) {
                    const int from = getEffectiveElevationLevel(attacker, ax, ay);
                    const int to = getEffectiveElevationLevel(target, tx, ty);
                    const int distance = chebyshev3(ax, ay, from, tx, ty, to);
                    if (distance < best ||
                        (distance == best && abs(from - to) < abs(difference))) {
                        best = distance;
                        difference = from - to;
                    }
                }
    return difference > 0 ? 1 : difference < 0 ? -1 : 0;
}

bool canCombatMeleeReach(const Entity& attacker, const Entity& target,
                         int reachTiles)
{
    const int distance = getCombatDistanceTiles(attacker, target);
    return distance >= 1 && distance <= reachTiles &&
           hasLineOfSightBetweenFootprintsAt(attacker, attacker.x,
                                             attacker.y, target);
}

int getCombatEyeHeightFeet(const Entity& entity, int x, int y)
{
    const int sizeTiles = getEntityTileWidth(entity) > getEntityTileHeight(entity)
        ? getEntityTileWidth(entity) : getEntityTileHeight(entity);
    return getEffectiveElevationFeet(entity, x, y) + sizeTiles * 5;
}

int getTileEyeHeightFeet(int x, int y)
{
    return tileLevel(activeElevationMap(), x, y) * 5 + 5;
}

bool elevationBlocksSightAt(const RoomMap& map, int startX, int startY,
                            int endX, int endY, int currentX, int currentY,
                            int step, int totalSteps,
                            int sourceEyeFeet, int targetEyeFeet)
{
    if (totalSteps <= 0 || step <= 0) return false;
    if (step < totalSteps) {
        const int terrainFeet = tileLevel(&map, currentX, currentY) * 5;
        return terrainFeet * totalSteps >=
            sourceEyeFeet * (totalSteps - step) + targetEyeFeet * step;
    }
    if (totalSteps == 1 &&
        verticalLipAtTarget(map, startX, startY, endX, endY)) {
        const int targetBaseFeet = tileLevel(&map, endX, endY) * 5;
        return targetBaseFeet - sourceEyeFeet >= 5;
    }
    return false;
}

int getElevationLedgeCover(const Entity& attacker, const Entity& target)
{
    const RoomMap* map = activeElevationMap();
    if (!map) return 0;
    bool hasLine = false;
    int best = 2;
    for (int ay = attacker.y; ay < attacker.y + getEntityTileHeight(attacker); ++ay)
        for (int ax = attacker.x; ax < attacker.x + getEntityTileWidth(attacker); ++ax)
            for (int ty = target.y; ty < target.y + getEntityTileHeight(target); ++ty)
                for (int tx = target.x; tx < target.x + getEntityTileWidth(target); ++tx) {
                    if (!hasLineOfSightAtHeights(ax, ay, tx, ty,
                            getCombatEyeHeightFeet(attacker, ax, ay),
                            getCombatEyeHeightFeet(target, tx, ty), true)) continue;
                    hasLine = true;
                    const bool pitRim =
                        getEffectiveElevationFeet(target, tx, ty) < tileLevel(map, tx, ty) * 5 ||
                        getEffectiveElevationFeet(attacker, ax, ay) < tileLevel(map, ax, ay) * 5;
                    const int cover = pitRim || (!isAirborne(target) &&
                        getEffectiveElevationFeet(attacker, ax, ay) <
                            (tileLevel(map, tx, ty) + 1) * 5 &&
                        targetHasLedgeCover(*map, ax, ay, tx, ty)) ? 1 : 0;
                    if (cover < best) best = cover;
                }
    if (hasLine) return best;
    if (hasCondition(attacker.character, CONDITION_PIT_BOTTOM) ||
        hasCondition(target.character, CONDITION_PIT_BOTTOM)) return 2;
    // Existing flat-room cover queries did not classify intervening walls.
    // Leave that behavior to the existing LOS validator in flat rooms.
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            if (map->elevation[y][x] != 0) return 2;
    return 0;
}
