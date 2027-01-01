#include "dungeon/elevationmovement.h"

#include <Arduino.h>
#include <cstdio>
#include "data/dice.h"
#include "data/entityspawn.h"
#include "data/entities.h"
#include "data/game.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/flight.h"
#include "graphics/actionpose.h"
#include "graphics/display.h"
#include "graphics/messagelog.h"
#include "map/activemap.h"
#include "map/movement.h"
#include "multiplayer/multiplayer_activity.h"

namespace {
constexpr uint32_t EXPLORATION_TRAVERSAL_PAUSE_MS = 1200;
constexpr uint32_t FAILED_CHECK_RETRY_MS = 800;

Direction opposite(Direction direction)
{
    switch (direction) {
        case DIR_NORTH: return DIR_SOUTH;
        case DIR_EAST: return DIR_WEST;
        case DIR_SOUTH: return DIR_NORTH;
        case DIR_WEST: return DIR_EAST;
        default: return DIR_NORTH;
    }
}

void offset(Direction direction, int& dx, int& dy)
{
    dx = direction == DIR_EAST ? 1 : direction == DIR_WEST ? -1 : 0;
    dy = direction == DIR_SOUTH ? 1 : direction == DIR_NORTH ? -1 : 0;
}

ElevationStepPlan cardinalStep(const RoomMap& map, int fromX, int fromY,
                                int toX, int toY, int8_t modifier)
{
    ElevationStepPlan plan;
    ElevationTransition transition;
    ElevationMovement movement;
    uint8_t drop = 0;
    if (!getElevationTransition(map, fromX, fromY, toX, toY, transition) ||
        !getElevationMovement(map, fromX, fromY, toX, toY, movement) ||
        !getPotentialDropFeet(map, fromX, fromY, toX, toY, drop))
        return plan;
    plan.valid = true;
    plan.transition = transition;
    plan.movement = movement;
    plan.dropFeet = drop;
    bool continuous = false;
    plan.continuousSlope = isContinuousSlope(map, fromX, fromY,
                                             toX, toY, continuous) && continuous;
    switch (transition) {
        case ELEVATION_GENTLE_SLOPE:
            if (movement == ELEVATION_UPHILL) plan.cost = 2;
            break;
        case ELEVATION_STEEP_SLOPE:
            plan.needsCheck = true;
            plan.skill = movement == ELEVATION_UPHILL
                ? SKILL_CLIMB : SKILL_ACROBATICS;
            plan.dc = static_cast<uint8_t>(elevationSkillDC(
                map.slopeSurface, plan.skill) + modifier);
            break;
        case ELEVATION_VERTICAL_FACE:
            if (movement == ELEVATION_UPHILL) {
                plan.needsCheck = true;
                plan.skill = SKILL_CLIMB;
                plan.dc = static_cast<uint8_t>(elevationSkillDC(
                    ELEVATION_CRUMBLING_STONE, plan.skill) + modifier);
            } else if (movement == ELEVATION_DOWNHILL) {
                plan.explicitDescent = true;
            }
            break;
        default: break;
    }
    return plan;
}

struct TraverseCache {
    const Entity* actor = nullptr;
    const RoomMap* map = nullptr;
    uint32_t turnSerial = 0;
    uint32_t lastAt = 0;
    uint32_t retryAt = 0;
    int8_t x = -1, y = -1;
    int8_t failedX = -1, failedY = -1;
    uint8_t dc = 0;
    uint8_t skill = 0;
    uint8_t transition = 0;
    uint8_t movement = 0;
    bool valid = false;
    bool standardUsed = false;
};

// Four player slots plus the currently acting monster. Transient, not saved.
TraverseCache caches[5]{};

TraverseCache& cacheFor(const Entity& actor)
{
    for (TraverseCache& cache : caches)
        if (cache.actor == &actor) return cache;
    for (TraverseCache& cache : caches)
        if (cache.actor == nullptr) {
            cache.actor = &actor;
            return cache;
        }
    TraverseCache* oldest = &caches[0];
    for (TraverseCache& cache : caches)
        if (cache.lastAt < oldest->lastAt) oldest = &cache;
    *oldest = TraverseCache{};
    oldest->actor = &actor;
    return *oldest;
}

bool legalLanding(void* context, int x, int y)
{
    const Entity& actor = *static_cast<const Entity*>(context);
    const DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    const uint8_t width = getEntityTileWidth(actor);
    const uint8_t height = getEntityTileHeight(actor);
    if (x < 0 || y < 0 || x + width > ROOM_WIDTH || y + height > ROOM_HEIGHT)
        return false;
    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);
    for (uint8_t dy = 0; dy < height; ++dy)
        for (uint8_t dx = 0; dx < width; ++dx) {
            const int tileX = x + dx, tileY = y + dy;
            if (!isDungeonFloorTerrain(room.map.tiles[tileY][tileX]))
                return false;
            Entity* occupant = entities
                ? getEntityAt(entities, entityCount, tileX, tileY) : nullptr;
            if (occupant && occupant != &actor && occupant->active &&
                occupant->character.state == STATE_ALIVE)
                return false;
        }
    return true;
}

void forceMove(Entity& actor, int targetX, int targetY,
               uint8_t dropFeet, bool inCombat, uint8_t movementCost = 0)
{
    markEntityFootprintDirty(actor);
    actor.x = static_cast<uint8_t>(targetX);
    actor.y = static_cast<uint8_t>(targetY);
    triggerEntityWalkPose(actor);
    markEntityFootprintDirty(actor);
    if (inCombat) {
        actor.turn.moveActionUsed = true;
        if (movementCost) spendMovementCost(actor, movementCost);
        else actor.turn.movementRemaining = 0;
    }
    if (!resolveEnvironmentalPitLanding(actor, dropFeet)) {
        handleEnteredTile(actor, targetX, targetY);
        resolveElevationFall(actor, dropFeet, 0);
    }
    if (isMultiplayerExplorationActive() && !isMultiplayerCombatActive())
        synchronizeCurrentMultiplayerDungeonRoom();
    if (inCombat && actor.type == ENTITY_PLAYER &&
        !isMultiplayerCombatActive()) checkEndPlayerTurn();
}
}

int elevationSkillDC(ElevationSurface surface, Skill)
{
    static const uint8_t dc[] = {10, 15, 20, 25};
    return surface <= ELEVATION_SLIPPERY_STONE ? dc[surface] : 25;
}

ElevationStepPlan planElevationStep(const RoomMap& map, int fromX, int fromY,
                                    int toX, int toY, int8_t modifier)
{
    ElevationStepPlan invalid;
    if (modifier < -10 || modifier > 10) return invalid;
    const int dx = toX - fromX, dy = toY - fromY;
    if ((dx == 0 && dy == 0) || dx < -1 || dx > 1 || dy < -1 || dy > 1)
        return invalid;
    if (dx == 0 || dy == 0)
        return cardinalStep(map, fromX, fromY, toX, toY, modifier);

    // A diagonal must have a safe cardinal route. For H3, use the simpler
    // path only when neither leg crosses a slope/face; this prevents corner
    // cutting without silently skipping two different skill checks.
    ElevationStepPlan a = cardinalStep(map, fromX, fromY, toX, fromY, modifier);
    ElevationStepPlan b = cardinalStep(map, toX, fromY, toX, toY, modifier);
    ElevationStepPlan c = cardinalStep(map, fromX, fromY, fromX, toY, modifier);
    ElevationStepPlan d = cardinalStep(map, fromX, toY, toX, toY, modifier);
    const bool first = a.valid && b.valid &&
        a.transition == ELEVATION_FLAT && b.transition == ELEVATION_FLAT;
    const bool second = c.valid && d.valid &&
        c.transition == ELEVATION_FLAT && d.transition == ELEVATION_FLAT;
    if (!first && !second) return invalid;
    ElevationStepPlan plan;
    plan.valid = true;
    return plan;
}

ElevationCheckResult resolveElevationCheck(const ElevationStepPlan& plan,
                                            int total)
{
    if (!plan.needsCheck || total >= plan.dc) return ELEVATION_CHECK_SUCCESS;
    const int missed = plan.dc - total;
    return missed < 5 ? ELEVATION_CHECK_STOP :
        missed < 10 ? ELEVATION_CHECK_SLIDE : ELEVATION_CHECK_TUMBLE;
}

uint8_t elevationFallDice(int startFeet, int endFeet)
{
    return startFeet > endFeet
        ? static_cast<uint8_t>((startFeet - endFeet) / 10) : 0;
}

int resolveElevationFall(Entity& actor, int startFeet, int endFeet)
{
    const uint8_t dice = elevationFallDice(startFeet, endFeet);
    if (!dice || !actor.active || actor.character.state != STATE_ALIVE)
        return 0;
    const CombatDamageResult damage = applyCombatDamage(
        actor, rollDice(dice, 6), DAMAGE_BLUDGEONING);
    if (damage.damageApplied > 0 && actor.character.state == STATE_ALIVE)
        addCondition(actor.character, CONDITION_PRONE, 0, 0);
    char message[100];
    snprintf(message, sizeof(message), "%s fall%s %d feet and take%s %d damage%s",
             actor.type == ENTITY_PLAYER ? "You" : "The monster",
             actor.type == ENTITY_PLAYER ? "" : "s",
             startFeet - endFeet,
             actor.type == ENTITY_PLAYER ? "" : "s",
             damage.damageApplied,
             damage.damageApplied > 0 ? "; prone!" : ".");
    setSharedGameMessage(message);
    return damage.damageApplied;
}

ElevationTumbleResult resolveElevationTumble(
    const RoomMap& map, int startX, int startY, uint8_t maxSteps,
    int recoveryTotal, int recoveryDC,
    ElevationLandingCheck canLand, void* context)
{
    ElevationTumbleResult result;
    result.x = static_cast<int8_t>(startX);
    result.y = static_cast<int8_t>(startY);
    ElevationTile start;
    if (!getTileElevation(map, startX, startY, start)) return result;
    for (uint8_t step = 0; step < maxSteps; ++step) {
        ElevationTile current;
        if (!getTileElevation(map, result.x, result.y, current)) break;
        Direction downhill = opposite(current.uphill);
        int dx = 0, dy = 0;
        offset(downhill, dx, dy);
        int nx = result.x + dx, ny = result.y + dy;
        ElevationTile next;
        bool usable = current.transition != ELEVATION_FLAT &&
            getTileElevation(map, nx, ny, next) && next.level <= current.level &&
            (!canLand || canLand(context, nx, ny));
        if (!usable && current.transition == ELEVATION_FLAT) {
            const Direction directions[] = {DIR_NORTH, DIR_EAST, DIR_SOUTH, DIR_WEST};
            int best = current.level;
            for (Direction direction : directions) {
                offset(direction, dx, dy);
                ElevationTile candidate;
                const int cx = result.x + dx, cy = result.y + dy;
                if (getTileElevation(map, cx, cy, candidate) &&
                    candidate.level < best &&
                    (!canLand || canLand(context, cx, cy))) {
                    best = candidate.level;
                    nx = cx; ny = cy; usable = true;
                }
            }
        }
        if (!usable) break;
        result.x = static_cast<int8_t>(nx);
        result.y = static_cast<int8_t>(ny);
        ++result.steps;
        if (gameState == GAME_DUNGEON && dungeon.currentRoom < dungeon.roomCount) {
            const auto& room = dungeon.rooms[dungeon.currentRoom];
            const auto* trap = getTrapAt(room, nx, ny);
            if (&room.map == &map && trap && isEnvironmentalPit(*trap) &&
                (trap->triggered || isTrapActive(*trap)) &&
                !hasTerrainPlank(room, nx, ny)) break;
        }
        if (result.steps == 1 && maxSteps > 1 && recoveryTotal >= recoveryDC) {
            result.recovered = true;
            break;
        }
    }
    ElevationTile finish;
    if (getTileElevation(map, result.x, result.y, finish) &&
        start.level > finish.level)
        result.dropFeet = static_cast<uint8_t>((start.level - finish.level) * 5);
    return result;
}

void clearElevationTraversal(const Entity& actor)
{
    for (TraverseCache& cache : caches)
        if (cache.actor == &actor) cache = TraverseCache{};
}

void clearAllElevationTraversal()
{
    for (TraverseCache& cache : caches) cache = TraverseCache{};
}

ElevationStepPlan planEntityElevationStep(const Entity& actor,
    const RoomMap& map, int fromX, int fromY, int toX, int toY)
{
    if (isAirborne(actor)) {
        uint8_t targetAltitude = 0;
        ElevationStepPlan flight;
        flight.cost = planFlightStep(actor, map, fromX, fromY, toX, toY,
                                     targetAltitude);
        flight.valid = flight.cost != 0;
        return flight;
    }
    const int width = getEntityTileWidth(actor), height = getEntityTileHeight(actor);
    if (width == 1 && height == 1) {
        if (terrainRoute(map, fromX, fromY, toX, toY) == TerrainGearKind::Ladder) {
            ElevationStepPlan ladder;
            ladder.valid = true;
            return ladder;
        }
        return planElevationStep(map, fromX, fromY, toX, toY);
    }
    // Treat a rising slope or stair run as one supporting surface across
    // the footprint. A multi-tile body cannot straddle a sheer face.
    if (!hasElevationFootprintSupport(map, toX, toY, width, height))
        return ElevationStepPlan{};
    ElevationStepPlan combined;
    combined.valid = true;
    for (int dy = 0; dy < height; ++dy)
        for (int dx = 0; dx < width; ++dx) {
            const int x = toX + dx, y = toY + dy;
            const auto plan = planElevationStep(map, fromX + dx, fromY + dy, x, y);
            if (!plan.valid) return ElevationStepPlan{};
            if (plan.cost > combined.cost) combined.cost = plan.cost;
            if (plan.explicitDescent) combined.explicitDescent = true;
            if (plan.needsCheck && (!combined.needsCheck || plan.dc > combined.dc)) {
                const uint8_t cost = combined.cost;
                const bool explicitDescent = combined.explicitDescent;
                combined = plan;
                combined.cost = cost;
                combined.explicitDescent = explicitDescent;
            }
        }
    return combined;
}

bool canEntityTraverseElevation(const Entity& actor, const RoomMap& map,
    int fromX, int fromY, int toX, int toY)
{
    const auto plan = planEntityElevationStep(actor, map, fromX, fromY, toX, toY);
    return plan.valid && (canNaturallyClimb(actor) || !plan.explicitDescent);
}

ElevationAttemptResult attemptElevationMove(Entity& actor,
    const RoomMap& map, int targetX, int targetY, bool inCombat,
    int checkTotal, int recoveryTotal)
{
    ElevationStepPlan plan = planEntityElevationStep(
        actor, map, actor.x, actor.y, targetX, targetY);
    const TerrainGearKind gear = terrainRoute(map, actor.x, actor.y, targetX, targetY);
    const bool ladder = gear == TerrainGearKind::Ladder &&
        getEntityTileWidth(actor) == 1 && getEntityTileHeight(actor) == 1;
    const bool secured = isTerrainRope(gear);
    if (secured && plan.transition == ELEVATION_VERTICAL_FACE)
        plan.dc = 10;
    if ((!plan.valid && !isAirborne(actor)) ||
        (plan.explicitDescent && !ladder && !canNaturallyClimb(actor) &&
         !isAirborne(actor)) ||
        !canEntityTraverseElevation(actor, map, actor.x, actor.y,
                                    targetX, targetY)) {
        setGameMessage(plan.explicitDescent
            ? "Use Climb or Jump Down to descend the ledge."
            : "That elevation cannot be crossed here.");
        clearElevationTraversal(actor);
        return ELEVATION_ATTEMPT_BLOCKED;
    }
    if (ladder || isAirborne(actor) || canNaturallyClimb(actor))
        return ELEVATION_ATTEMPT_ALLOWED;
    if (inCombat && actor.turn.movementRemaining < plan.cost) {
        setGameMessage("Not enough movement.");
        return ELEVATION_ATTEMPT_BLOCKED;
    }
    TraverseCache& cache = cacheFor(actor);
    const uint32_t now = millis();
    if (cache.actor == &actor && cache.failedX == targetX &&
        cache.failedY == targetY && now < cache.retryAt) {
        setGameMessage("Regain your footing before trying again.");
        return ELEVATION_ATTEMPT_BLOCKED;
    }
    if (!plan.needsCheck) {
        clearElevationTraversal(actor);
        return ELEVATION_ATTEMPT_ALLOWED;
    }
    const bool reuse = !secured && cache.valid && cache.map == &map &&
        cache.x == actor.x && cache.y == actor.y &&
        cache.skill == plan.skill && cache.dc == plan.dc &&
        cache.transition == plan.transition && cache.movement == plan.movement &&
        cache.standardUsed == actor.turn.standardActionUsed &&
        plan.continuousSlope &&
        (!inCombat || cache.turnSerial == combat.turnSerial) &&
        (inCombat || now - cache.lastAt <= EXPLORATION_TRAVERSAL_PAUSE_MS);
    if (reuse) {
        cache.x = static_cast<int8_t>(targetX);
        cache.y = static_cast<int8_t>(targetY);
        cache.lastAt = now;
        return ELEVATION_ATTEMPT_ALLOWED;
    }
    const bool slopeRope = secured && plan.transition == ELEVATION_STEEP_SLOPE;
    const int bonus = plan.skill == SKILL_CLIMB
        ? terrainClimbingBonus(actor.character, slopeRope)
        : (slopeRope ? 5 : 0);
    const int total = (checkTotal == -32768
        ? rollDie(20) + getSkillBonus(actor.character, plan.skill) : checkTotal) + bonus;
    const ElevationCheckResult result = resolveElevationCheck(plan, total);
    char message[100];
    snprintf(message, sizeof(message), "%s %d vs DC %u (%+d gear): %s",
             plan.skill == SKILL_CLIMB ? "Climb" : "Acrobatics",
             total, unsigned(plan.dc), bonus,
             result == ELEVATION_CHECK_SUCCESS ? "Success!" : "Failed!");
    setSharedGameMessage(message);
    if (result == ELEVATION_CHECK_SUCCESS) {
        cache.valid = !secured;
        cache.map = &map;
        cache.x = static_cast<int8_t>(targetX);
        cache.y = static_cast<int8_t>(targetY);
        cache.skill = plan.skill;
        cache.dc = plan.dc;
        cache.transition = plan.transition;
        cache.movement = plan.movement;
        cache.turnSerial = combat.turnSerial;
        cache.standardUsed = actor.turn.standardActionUsed;
        cache.lastAt = now;
        cache.failedX = cache.failedY = -1;
        return ELEVATION_ATTEMPT_ALLOWED;
    }
    cache.valid = false;
    cache.failedX = static_cast<int8_t>(targetX);
    cache.failedY = static_cast<int8_t>(targetY);
    cache.retryAt = now + FAILED_CHECK_RETRY_MS;
    cache.lastAt = now;
    if (inCombat) {
        actor.turn.moveActionUsed = true;
        actor.turn.movementRemaining = 0;
    }
    if (secured) {
        setSharedGameMessage("The secured rope catches you.");
        return ELEVATION_ATTEMPT_BLOCKED;
    }
    if (result == ELEVATION_CHECK_STOP) return ELEVATION_ATTEMPT_BLOCKED;
    const uint8_t maxSteps = result == ELEVATION_CHECK_SLIDE ?
        (plan.skill == SKILL_CLIMB ? 1 : 3) : ROOM_WIDTH + ROOM_HEIGHT;
    const int recovery = recoveryTotal == -32768
        ? rollDie(20) + getSkillBonus(actor.character, SKILL_ACROBATICS)
        : recoveryTotal;
    const ElevationTumbleResult tumble = resolveElevationTumble(
        map, actor.x, actor.y, maxSteps, recovery,
        elevationSkillDC(map.slopeSurface, SKILL_ACROBATICS),
        legalLanding, &actor);
    if (!tumble.steps) return ELEVATION_ATTEMPT_BLOCKED;
    setSharedGameMessage(tumble.recovered
        ? "You catch yourself on the slope!"
        : "You lose your footing and tumble downhill!");
    forceMove(actor, tumble.x, tumble.y, tumble.dropFeet, inCombat);
    return ELEVATION_ATTEMPT_FORCED_MOVE;
}

bool attemptExplicitElevationDescent(Entity& actor, const RoomMap& map,
    int targetX, int targetY, bool jump, bool inCombat, int checkTotal)
{
    if (!actor.active || actor.character.state != STATE_ALIVE ||
        !canCharacterAct(actor.character)) return false;
    if (!jump && attemptEnvironmentalPitEscape(actor, inCombat)) return true;
    if (jump && enterOpenEnvironmentalPit(actor, targetX, targetY, inCombat))
        return true;
    const ElevationStepPlan plan = planElevationStep(
        map, actor.x, actor.y, targetX, targetY);
    if (!plan.valid || !plan.explicitDescent ||
        plan.transition != ELEVATION_VERTICAL_FACE ||
        !legalLanding(&actor, targetX, targetY) ||
        (inCombat && actor.turn.movementRemaining == 0)) return false;
    bool rappel = false;
    if (!jump) {
        const auto gear = terrainRoute(map, actor.x, actor.y, targetX, targetY);
        rappel = isTerrainRope(gear);
        const int dc = rappel ? 5 : 20;
        const int total = (checkTotal == -32768
            ? rollDie(20) + getSkillBonus(actor.character,
                rappel ? SKILL_ACROBATICS : SKILL_CLIMB)
            : checkTotal) + (rappel ? 0 : carriedClimbingBonus(actor.character));
        char message[80];
        snprintf(message, sizeof(message), "%s: %d vs DC %d. %s",
                 rappel ? "Rappel" : "Climb down", total, dc,
                 total >= dc ? "Success!" : "Failed!");
        setSharedGameMessage(message);
        if (total < dc) {
            if (inCombat) {
                actor.turn.moveActionUsed = true;
                actor.turn.movementRemaining = 0;
            }
            clearElevationTraversal(actor);
            return true;
        }
    } else setSharedGameMessage("You jump down from the ledge!");
    clearElevationTraversal(actor);
    forceMove(actor, targetX, targetY, jump ? plan.dropFeet : 0, inCombat,
              rappel ? 1 : 0);
    return true;
}
