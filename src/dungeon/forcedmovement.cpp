#include "dungeon/forcedmovement.h"

#include <cstdio>

#include "characters/conditions.h"
#include "data/dice.h"
#include "data/entities.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "data/progression.h"
#include "dungeon/aberrationabilities.h"
#include "dungeon/dungeon.h"
#include "dungeon/elevationcombat.h"
#include "dungeon/elevationmovement.h"
#include "dungeon/flight.h"
#include "dungeon/npcs.h"
#include "dungeon/traps.h"
#include "graphics/actionpose.h"
#include "graphics/display.h"
#include "graphics/messagelog.h"
#include "map/activemap.h"
#include "map/movement.h"

namespace {
int sign(int value) { return (value > 0) - (value < 0); }

bool isSmallGoblin(MonsterID id)
{
    switch (id) {
        case MONSTER_GOBLIN_SCIMITAR:
        case MONSTER_GOBLIN_ARCHER:
        case MONSTER_GOBLIN_CHIEFTAIN:
        case MONSTER_GOBLIN_SHAMAN:
        case MONSTER_GOBLIN_SORCERER:
        case MONSTER_GOBLIN_ARCHMAGE: return true;
        default: return false;
    }
}

// Medium is zero. Large creatures use the game's footprint where a
// definition has no separate creature-size field.
int sizeCategory(const Entity& entity)
{
    if (entity.monsterID == MONSTER_TARRASQUE) return 4;
    if (isSmallGoblin(entity.monsterID)) return -1;
    if (entity.type == ENTITY_PLAYER) return 0;
    if (entity.monsterID == MONSTER_MEDIUM_SPIDER) return 0;
    const int width = getEntityTileWidth(entity);
    const int height = getEntityTileHeight(entity);
    return (width > height ? width : height) - 1;
}

int sizeModifier(const Entity& entity)
{
    const int category = sizeCategory(entity);
    return category < 0 ? -1 : category > 0 ? (1 << (category - 1)) : 0;
}

int baseAttack(const Entity& entity)
{
    return entity.monster
        ? getMonsterVariantBAB(*entity.monster, entity.monsterVariant)
        : getBaseAttackBonus(entity.character.characterClass,
                             entity.character.level);
}

const RoomMap* activeRoomMap()
{
    return gameState == GAME_DUNGEON && dungeon.currentRoom < dungeon.roomCount
        ? &dungeon.rooms[dungeon.currentRoom].map : nullptr;
}

ForceStop placement(const Entity& target, int x, int y)
{
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    for (int dy = 0; dy < getEntityTileHeight(target); ++dy) {
        for (int dx = 0; dx < getEntityTileWidth(target); ++dx) {
            const int px = x + dx, py = y + dy;
            if (!isInsideActiveMap(px, py)) return ForceStop::Blocked;
            const TileType tile = getActiveMapTile(px, py);
            if (gameState == GAME_DUNGEON ? !isDungeonFloorTerrain(tile)
                                        : tile == TILE_TREE)
                return ForceStop::Blocked;
            for (uint8_t i = 0; entities && i < count; ++i)
                if (entities[i].active && &entities[i] != &target &&
                    entityOccupiesTile(entities[i], px, py))
                    return ForceStop::Occupied;
        }
    }
    return ForceStop::Complete;
}

void awayFrom(const Entity& source, const Entity& target, int& dx, int& dy)
{
    dx = sign(2 * (int(target.x) - source.x) +
              getEntityTileWidth(target) - getEntityTileWidth(source));
    dy = sign(2 * (int(target.y) - source.y) +
              getEntityTileHeight(target) - getEntityTileHeight(source));
    if (target.x < source.x + getEntityTileWidth(source) &&
        source.x < target.x + getEntityTileWidth(target)) dx = 0;
    if (target.y < source.y + getEntityTileHeight(source) &&
        source.y < target.y + getEntityTileHeight(target)) dy = 0;
}

bool hasRoomSupport(const Entity& target, int x, int y)
{
    const RoomMap* map = activeRoomMap();
    return !map || hasElevationFootprintSupport(*map, x, y,
        getEntityTileWidth(target), getEntityTileHeight(target));
}

int highestFootprintFeet(const Entity& target, int x, int y)
{
    int feet = getEffectiveElevationFeet(target, x, y);
    for (int dy = 0; dy < getEntityTileHeight(target); ++dy)
        for (int dx = 0; dx < getEntityTileWidth(target); ++dx) {
            const int height = getEffectiveElevationFeet(target, x + dx, y + dy);
            if (height > feet) feet = height;
        }
    return feet;
}

bool tumbleLanding(void* context, int x, int y)
{
    const Entity& target = *static_cast<const Entity*>(context);
    if (activeRoomMap()) {
        const auto& room = dungeon.rooms[dungeon.currentRoom];
        for (int dy = 0; dy < getEntityTileHeight(target); ++dy)
            for (int dx = 0; dx < getEntityTileWidth(target); ++dx)
                if (isTerrainGap(room, x + dx, y + dy)) {
                    const auto* pit = getTriggeredCollapsingPitAt(room, x + dx, y + dy);
                    if (!pit || !isEnvironmentalPit(*pit) ||
                        getEntityTileWidth(target) != 1 ||
                        getEntityTileHeight(target) != 1) return false;
                }
    }
    return placement(target, x, y) == ForceStop::Complete &&
           hasRoomSupport(target, x, y);
}

bool hasBullRushTrait(MonsterID id)
{
    switch (id) {
        case MONSTER_BUGBEAR:
        case MONSTER_BUGBEAR_BRUTE:
        case MONSTER_BUGBEAR_CHAMPION:
        case MONSTER_BULETTE:
        case MONSTER_GORGON: return true;
        default: return false;
    }
}
}

int combatManeuverBonus(const Character& character, int bab, int size)
{
    return bab + getAbilityModifier(character, ABILITY_STRENGTH) + size +
        getConditionAttackModifier(character);
}

int combatManeuverDefense(const Character& character, int bab, int size)
{
    return 10 + bab + getAbilityModifier(character, ABILITY_STRENGTH) +
        getAbilityModifier(character, ABILITY_DEXTERITY) + size +
        getConditionDeflectionBonus(character) +
        getConditionDodgeArmorClassModifier(character);
}

int combatManeuverBonus(const Entity& entity)
{
    return combatManeuverBonus(entity.character, baseAttack(entity),
                               sizeModifier(entity));
}

int combatManeuverDefense(const Entity& entity)
{
    return combatManeuverDefense(entity.character, baseAttack(entity),
                                 sizeModifier(entity));
}

ForcedMovementResult forceMove(Entity& target, const ForcedMovement& movement)
{
    ForcedMovementResult result;
    if ((gameState != GAME_DUNGEON && gameState != GAME_FOREST) ||
        !target.active || target.character.state != STATE_ALIVE ||
        !movement.tiles || hasCondition(target.character, CONDITION_PIT_BOTTOM))
        return result;
    int dx = sign(movement.dx), dy = sign(movement.dy);
    if (movement.direction != ForceDirection::Directional) {
        if (!movement.source || movement.source == &target) return result;
        awayFrom(*movement.source, target, dx, dy);
        if (movement.direction == ForceDirection::Toward) { dx = -dx; dy = -dy; }
    }
    if (!dx && !dy) return result;
    const RoomMap* map = activeRoomMap();
    const int startHeight = getEffectiveElevationFeet(target, target.x, target.y);
    int fallStart = startHeight;
    int fallEnd = startHeight;
    bool falling = false;
    result.stop = ForceStop::Complete;
    for (unsigned step = 0; step < movement.tiles; ++step) {
        const int x = target.x + dx, y = target.y + dy;
        result.stop = placement(target, x, y);
        if (result.stop != ForceStop::Complete) break;
        if (map && !isAirborne(target)) {
            const auto& room = dungeon.rooms[dungeon.currentRoom];
            bool largeOverPit = false;
            for (int oy = 0; oy < getEntityTileHeight(target); ++oy)
                for (int ox = 0; ox < getEntityTileWidth(target); ++ox) {
                    const auto* pit = getTriggeredCollapsingPitAt(room, x + ox, y + oy);
                    if (pit && isEnvironmentalPit(*pit) &&
                        (getEntityTileWidth(target) != 1 || getEntityTileHeight(target) != 1))
                        largeOverPit = true;
                }
            if (largeOverPit) {
                result.stop = ForceStop::Terrain;
                break;
            }
            const bool openPit = isOpenCollapsingPitTile(room, x, y);
            if (((isTerrainGap(room, x, y) && (!openPit || hasTerrainPlank(room, x, y))) ||
                 hasTerrainPlank(room, target.x, target.y)) &&
                (getEntityTileWidth(target) != 1 || getEntityTileHeight(target) != 1 ||
                 !canTraverseTerrainPlank(room, target.x, target.y, x, y))) {
                result.stop = ForceStop::Terrain;
                break;
            }
        }
        if (dx && dy &&
            (placement(target, target.x + dx, target.y) != ForceStop::Complete ||
             placement(target, target.x, target.y + dy) != ForceStop::Complete)) {
            result.stop = ForceStop::Blocked;
            break;
        }
        const int from = getEffectiveElevationFeet(target, target.x, target.y);
        uint8_t altitude = 0;
        bool tumble = false;
        int tumbleSteps = 0;
        int recovery = 0;
        if (map && isAirborne(target)) {
            if (!planFlightStep(target, *map, target.x, target.y, x, y, altitude) ||
                highestFootprintFeet(target, x, y) +
                    5 * (int(altitude) - getFlightAltitudeLevels(target)) >
                    highestFootprintFeet(target, target.x, target.y)) {
                result.stop = ForceStop::Terrain;
                break;
            }
        } else if (map) {
            const auto plan = planElevationStep(*map, target.x, target.y, x, y);
            const int to = getEffectiveElevationFeet(target, x, y);
            if (!plan.valid || (to > from &&
                (plan.transition == ELEVATION_VERTICAL_FACE || falling))) {
                result.stop = ForceStop::Terrain;
                break;
            }
            // A large ground creature needs even support under its full
            // landing footprint. A falling creature may cross a cliff edge.
            if (!hasRoomSupport(target, x, y)) {
                result.stop = ForceStop::Terrain;
                break;
            }
            if (plan.transition == ELEVATION_STEEP_SLOPE && to > from) {
                result.stop = ForceStop::Terrain;
                break;
            }
            if (plan.transition == ELEVATION_GENTLE_SLOPE &&
                plan.movement == ELEVATION_UPHILL && ++step >= movement.tiles) {
                result.stop = ForceStop::Terrain;
                break;
            }
            if (plan.transition == ELEVATION_STEEP_SLOPE &&
                plan.movement == ELEVATION_DOWNHILL) {
                const int bonus = getSkillBonus(target.character, SKILL_ACROBATICS);
                const int dc = elevationSkillDC(map->slopeSurface, SKILL_ACROBATICS);
                const int failure = dc - bonus -
                    (movement.acrobaticsRoll ? movement.acrobaticsRoll : rollDie(20));
                if (failure > 0) {
                    tumble = true;
                    tumbleSteps = failure >= 10 ? ROOM_WIDTH + ROOM_HEIGHT :
                                  failure >= 5 ? 2 : 0;
                    if (tumbleSteps > 1)
                        recovery = bonus + (movement.recoveryRoll ?
                            movement.recoveryRoll : rollDie(20));
                }
            }
            if ((plan.transition == ELEVATION_VERTICAL_FACE && to < from) || tumble) {
                if (!falling) fallStart = from;
                falling = true;
            }
            if (falling) fallEnd = to;
        }
        markEntityFootprintDirty(target);
        target.x = static_cast<uint8_t>(x);
        target.y = static_cast<uint8_t>(y);
        if (altitude)
            getCondition(target.character, CONDITION_FLYING)->value = altitude;
        ++result.tiles;
        if (map && !isAirborne(target)) {
            const auto& room = dungeon.rooms[dungeon.currentRoom];
            const auto* trap = getTrapAt(room, x, y);
            if (!hasTerrainPlank(room, x, y) &&
                (isOpenCollapsingPitTile(room, x, y) ||
                 (trap && isEnvironmentalPit(*trap) && isTrapActive(*trap)))) break;
        }
        if (tumble) {
            result.tumbled = true;
            setSharedGameMessage("The target tumbles downhill!");
            if (tumbleSteps > 0) {
                const auto descent = resolveElevationTumble(*map, x, y,
                    static_cast<uint8_t>(tumbleSteps), recovery,
                    elevationSkillDC(map->slopeSurface, SKILL_ACROBATICS),
                    tumbleLanding, &target);
                target.x = descent.x;
                target.y = descent.y;
                result.tiles += descent.steps;
                fallEnd = getEffectiveElevationFeet(target, target.x, target.y);
            }
            break;
        }
    }
    if (!result.tiles) return result;
    clearElevationTraversal(target);
    uint8_t entityCount = 0;
    Entity* entities = getActiveMapEntities(entityCount);
    for (uint8_t i = 0; entities && i < entityCount; ++i)
        if (entities[i].active && canEscapeAberrationGrab(entities[i]))
            getValidGrabber(entities[i]);
    triggerEntityWalkPose(target);
    markEntityFootprintDirty(target);
    result.elevationChangeFeet =
        getEffectiveElevationFeet(target, target.x, target.y) - startHeight;
    const int hpBefore = target.character.health.currentHP;
    const int approachDrop = falling && fallStart > fallEnd ? fallStart - fallEnd : 0;
    if (map && resolveEnvironmentalPitLanding(target, approachDrop)) {
        const auto* pit = getCondition(target.character, CONDITION_PIT_BOTTOM);
        result.fallFeet = approachDrop + (pit ? pit->value : 0);
        result.elevationChangeFeet =
            getEffectiveElevationFeet(target, target.x, target.y) - startHeight;
        result.damage = hpBefore - target.character.health.currentHP;
        result.prone = hasCondition(target.character, CONDITION_PRONE);
        return result;
    }
    if (map && !isAirborne(target)) {
        const DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
        const TrapInstance* pit = getTriggeredCollapsingPitAt(
            room, target.x, target.y);
        if (pit && isOpenCollapsingPitTile(room, target.x, target.y) &&
            !hasTerrainPlank(room, target.x, target.y)) {
            const int depth = getCollapsingPitDepthFeet(*pit);
            const int rim = getEffectiveElevationFeet(target, target.x, target.y);
            addCondition(target.character, CONDITION_PIT_BOTTOM, depth, 0);
            if (!falling) fallStart = rim;
            fallEnd = rim - depth;
            falling = true;
            result.elevationChangeFeet = fallEnd - startHeight;
        }
    }
    if (falling && fallStart > fallEnd) {
        result.fallFeet = fallStart - fallEnd;
        resolveElevationFall(target, fallStart, fallEnd);
    }
    if (target.character.state == STATE_ALIVE)
        handleEnteredTile(target, target.x, target.y);
    if (hpBefore > target.character.health.currentHP)
        result.damage = hpBefore - target.character.health.currentHP;
    result.prone = hasCondition(target.character, CONDITION_PRONE);
    return result;
}

bool canBullRush(const Entity& attacker, const Entity& target)
{
    return attacker.active && target.active && &attacker != &target &&
        canCharacterAct(attacker.character) && !attacker.turn.standardActionUsed &&
        !hasCondition(attacker.character, CONDITION_PRONE) &&
        !hasCondition(attacker.character, CONDITION_ABERRATION_GRABBED) &&
        !hasCondition(attacker.character, CONDITION_PIT_BOTTOM) &&
        !hasCondition(target.character, CONDITION_PIT_BOTTOM) &&
        (target.type == ENTITY_PLAYER || target.type == ENTITY_MONSTER) &&
        target.character.state == STATE_ALIVE && !isBertramRiddleman(target) &&
        attacker.character.team != target.character.team &&
        target.character.team != TEAM_NEUTRAL &&
        sizeCategory(target) <= sizeCategory(attacker) + 1 &&
        canCombatMeleeReach(attacker, target, 1);
}

bool prefersBullRush(const Entity& attacker, const Entity& target)
{
    const RoomMap* map = activeRoomMap();
    if (!map || !hasBullRushTrait(attacker.monsterID) ||
        !canBullRush(attacker, target) || isAirborne(target)) return false;
    int dx = 0, dy = 0;
    awayFrom(attacker, target, dx, dy);
    if (placement(target, target.x + dx, target.y + dy) != ForceStop::Complete)
        return false;
    const auto& room = dungeon.rooms[dungeon.currentRoom];
    if (getEntityTileWidth(target) == 1 && getEntityTileHeight(target) == 1 &&
        isOpenCollapsingPitTile(room, target.x + dx, target.y + dy) &&
        !hasTerrainPlank(room, target.x + dx, target.y + dy)) return true;
    const auto plan = planElevationStep(*map, target.x, target.y,
                                       target.x + dx, target.y + dy);
    return plan.valid && plan.movement == ELEVATION_DOWNHILL &&
        (plan.transition == ELEVATION_VERTICAL_FACE ||
         plan.transition == ELEVATION_STEEP_SLOPE);
}

BullRushResult resolveBullRush(Entity& attacker, Entity& target, int roll)
{
    BullRushResult result;
    if (!canBullRush(attacker, target) || roll < 0 || roll > 20) return result;
    result.attempted = true;
    attacker.turn.standardActionUsed = true;
    removeCondition(attacker.character, CONDITION_POTION_INVISIBLE);
    triggerEntityActionPose(attacker);
    result.total = (roll ? roll : rollDie(20)) + combatManeuverBonus(attacker);
    result.defense = combatManeuverDefense(target);
    result.succeeded = result.total >= result.defense;
    char message[96];
    snprintf(message, sizeof(message), "%s attempts Bull Rush!",
             getEntityName(&attacker));
    setSharedGameMessage(message);
    snprintf(message, sizeof(message), "Bull Rush %d vs CMD %d: %s",
             result.total, result.defense, result.succeeded ? "success!" : "failed.");
    setSharedGameMessage(message);
    if (result.succeeded) {
        ForcedMovement movement;
        movement.direction = ForceDirection::Away;
        movement.source = &attacker;
        const int distance = 1 + (result.total - result.defense) / 5;
        movement.tiles = static_cast<uint8_t>(distance > 255 ? 255 : distance);
        result.movement = forceMove(target, movement);
        if (result.movement.tiles) {
            snprintf(message, sizeof(message), "%s pushed %u ft.",
                getEntityName(&target), unsigned(result.movement.tiles) * 5);
        } else {
            snprintf(message, sizeof(message), "The target cannot be pushed farther.");
        }
        setSharedGameMessage(message);
    }
    return result;
}
