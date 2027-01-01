#include "map/movement.h"

#include "map/activemap.h"
#include "map/mapeffects.h"
#include "characters/conditions.h"
#include "data/entities.h"
#include "data/entityspawn.h"
#include "dungeon/dungeon.h"
#include "dungeon/elevationmovement.h"
#include "dungeon/flight.h"
#include "dungeon/traps.h"
#include "multiplayer/multiplayer_activity.h"
#include "multiplayer/multiplayer_session.h"

namespace
{
uint8_t calculateMovementCost(
    const Entity& mover,
    int targetX,
    int targetY,
    TileType checkedTerrain,
    bool terrainCheckSucceeded,
    bool hasTerrainCheck)
{
    if (hasCondition(mover.character, CONDITION_ABERRATION_GRABBED) ||
        hasCondition(mover.character, CONDITION_GRAPPLED) ||
        hasCondition(mover.character, CONDITION_WEBBED))
        return 0;

    if (gameState == GAME_DUNGEON && dungeon.currentRoom < MAX_ROOMS)
    {
        const DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
        const TrapInstance* targetPit =
            getTriggeredCollapsingPitAt(room, targetX, targetY);
        const TrapInstance* currentPit =
            getTriggeredCollapsingPitAt(room, mover.x, mover.y);
        const bool atBottom =
            hasCondition(mover.character, CONDITION_PIT_BOTTOM);
        const bool flying = isAirborne(mover);
        const bool onBridge = hasTerrainPlank(room, mover.x, mover.y);
        const bool toGap = isTerrainGap(room, targetX, targetY);
        if (!atBottom && !flying && (toGap || onBridge) &&
            (getEntityTileWidth(mover) != 1 || getEntityTileHeight(mover) != 1 ||
             !canTraverseTerrainPlank(room, mover.x, mover.y, targetX, targetY)))
            return 0;
        if (atBottom && !flying &&
            (targetPit == nullptr || targetPit != currentPit ||
             getCollapsingPitTile(*targetPit, targetX, targetY) !=
                 COLLAPSING_PIT_OPEN))
        {
            return 0;
        }
    }

    uint8_t width = getEntityTileWidth(mover);
    uint8_t height = getEntityTileHeight(mover);

    if (targetX < 0 || targetY < 0 ||
        targetX + width > getActiveMapWidth() ||
        targetY + height > getActiveMapHeight())
    {
        return 0;
    }

    uint8_t movementCost = 1;
    if (gameState == GAME_DUNGEON && dungeon.currentRoom < dungeon.roomCount) {
        const RoomMap& map = dungeon.rooms[dungeon.currentRoom].map;
        // Allied pass-through prices a farther flat tile during its complete
        // straight-line preflight. Its caller checks every intervening tile.
        const bool farther = targetX > mover.x + 1 || targetX + 1 < mover.x ||
            targetY > mover.y + 1 || targetY + 1 < mover.y;
        if (farther) {
            const int dx = targetX > mover.x ? 1 : targetX < mover.x ? -1 : 0;
            const int dy = targetY > mover.y ? 1 : targetY < mover.y ? -1 : 0;
            int x = mover.x, y = mover.y;
            while (true) {
                if (map.elevation[y][x] != 0) return 0;
                if (x == targetX && y == targetY) break;
                if (x != targetX) x += dx;
                if (y != targetY) y += dy;
            }
        } else if (isAirborne(mover)) {
            uint8_t nextAltitude = 0;
            movementCost = planFlightStep(mover, map, mover.x, mover.y,
                targetX, targetY, nextAltitude);
            if (movementCost == 0) return 0;
        } else {
            const ElevationStepPlan plan = planEntityElevationStep(
                mover, map, mover.x, mover.y, targetX, targetY);
            if (!plan.valid || (plan.explicitDescent && !canNaturallyClimb(mover)))
                return 0;
            movementCost = plan.cost;
        }
    }

    for (uint8_t offsetY = 0; offsetY < height; offsetY++)
    {
        for (uint8_t offsetX = 0; offsetX < width; offsetX++)
        {
            int x = targetX + offsetX;
            int y = targetY + offsetY;

            const TileType tile = getActiveMapTile(x, y);
            const uint8_t terrainCost =
                hasTerrainCheck && tile == checkedTerrain
                    ? resolveTerrainMovementCost(
                          tile, terrainCheckSucceeded)
                    : getTerrainMovementCost(tile);

            if (!isAirborne(mover) && terrainCost > movementCost)
                movementCost = terrainCost;

            if (!isAirborne(mover) &&
                hasDifficultMapEffectForEntityAt(mover, x, y) &&
                movementCost < 2)
                movementCost = 2;
        }
    }

    return movementCost;
}
}

uint8_t getMovementCost(
    const Entity& mover,
    int targetX,
    int targetY)
{
    return calculateMovementCost(
        mover, targetX, targetY, TILE_VOID, false, false);
}

uint8_t getMovementCostWithTerrainCheck(
    const Entity& mover,
    int targetX,
    int targetY,
    TileType checkedTerrain,
    bool terrainCheckSucceeded)
{
    return calculateMovementCost(
        mover, targetX, targetY,
        checkedTerrain, terrainCheckSucceeded, true);
}

bool canAffordMovementCost(
    const Entity& mover,
    int targetX,
    int targetY)
{
    uint8_t cost = getMovementCost(mover, targetX, targetY);
    return canAffordMovementCost(mover, cost);
}

bool canAffordMovementCost(
    const Entity& mover,
    uint8_t resolvedCost)
{
    return canPayMovementCost(
        mover.turn.movementRemaining, resolvedCost);
}

void spendMovementCost(
    Entity& mover,
    int targetX,
    int targetY)
{
    uint8_t cost = getMovementCost(mover, targetX, targetY);

    spendMovementCost(mover, cost);
}

void spendMovementCost(Entity& mover, uint8_t resolvedCost)
{
    const uint8_t cost = resolvedCost;

    if (cost == 0)
        return;

    if (mover.turn.movementRemaining <= cost)
        mover.turn.movementRemaining = 0;
    else
        mover.turn.movementRemaining -= cost;
    if (mover.turn.movementRemaining == 0)
        clearElevationTraversal(mover);
}

StandForMovementResult tryStandForMovement(
    Entity& mover,
    bool inCombat)
{
    if (!hasCondition(mover.character, CONDITION_PRONE))
        return STAND_NOT_PRONE;

    if (inCombat && mover.turn.moveActionUsed)
        return STAND_NO_MOVEMENT;

    if (inCombat)
    {
        mover.turn.moveActionUsed = true;
        mover.turn.movementRemaining = 0;
    }

    removeCondition(mover.character, CONDITION_PRONE);
    return STAND_COMPLETED;
}

ConditionType handleEnteredTile(
    Entity& mover,
    int targetX,
    int targetY,
    bool* trapTriggered)
{
    const ConditionType conditionApplied = handleEnteredMapEffects(
        mover, targetX, targetY).conditionApplied;

    // Persistent room features share the same post-commit movement seam as
    // Grease and Web. This runs once per successful step, never per frame.
    const bool triggered = triggerTrapForEntityAt(mover, targetX, targetY);
    if (trapTriggered != nullptr)
        *trapTriggered = triggered;
    if (!triggered && gameState == GAME_DUNGEON && dungeon.runActive &&
        (!isMultiplayerExplorationActive() || multiplayerSession.isHost()))
        noticeNearbySecret(dungeon, mover);

    return conditionApplied;
}
