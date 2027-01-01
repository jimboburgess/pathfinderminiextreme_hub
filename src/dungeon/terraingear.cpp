#include "dungeon/terraingear.h"

#include <stdlib.h>

#include "characters/conditions.h"
#include "data/dice.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/elevation.h"
#include "dungeon/elevationmovement.h"
#include "dungeon/flight.h"
#include "graphics/actionpose.h"
#include "graphics/display.h"
#include "graphics/messagelog.h"
#include "map/activemap.h"
#include "map/movement.h"
#include "multiplayer/multiplayer_activity.h"

namespace {
constexpr int TileCount = ROOM_WIDTH * ROOM_HEIGHT;
constexpr int HookRange = 30;
constexpr int LadderLength = 10;
constexpr int FishingRange = 15;

bool inside(int x, int y) { return x >= 0 && x < ROOM_WIDTH && y >= 0 && y < ROOM_HEIGHT; }
uint8_t tileIndex(int x, int y) { return static_cast<uint8_t>(y * ROOM_WIDTH + x); }
int tileX(uint8_t tile) { return tile % ROOM_WIDTH; }
int tileY(uint8_t tile) { return tile / ROOM_WIDTH; }
int tileDistance(uint8_t a, uint8_t b)
{
    return abs(tileX(a) - tileX(b)) + abs(tileY(a) - tileY(b));
}

DungeonRoom* currentRoom()
{
    return gameState == GAME_DUNGEON && dungeon.currentRoom < dungeon.roomCount
        ? &dungeon.rooms[dungeon.currentRoom] : nullptr;
}

bool floor(const DungeonRoom& room, int x, int y)
{
    if (!inside(x, y)) return false;
    const TileType tile = room.map.tiles[y][x];
    return tile == TILE_FLOOR || tile == TILE_RUBBLE || tile == TILE_BARREL_DEBRIS;
}

bool supported(const DungeonRoom& room, uint8_t tile)
{
    return floor(room, tileX(tile), tileY(tile)) &&
        !isTerrainGap(room, tileX(tile), tileY(tile));
}

TerrainGear* firstFree(DungeonRoom& room)
{
    for (auto& gear : room.terrainGear)
        if (gear.kind == TerrainGearKind::Empty) return &gear;
    return nullptr;
}

bool isAnchorKind(TerrainGearKind kind)
{
    return kind == TerrainGearKind::Piton || kind == TerrainGearKind::Anchor ||
           kind == TerrainGearKind::DifficultAnchor;
}

int anchorDC(const DungeonRoom& room, uint8_t tile)
{
    if (!supported(room, tile)) return 0;
    for (const auto& gear : room.terrainGear)
        if (isAnchorKind(gear.kind) && gear.first == tile)
            return gear.kind == TerrainGearKind::DifficultAnchor ? 15 : 10;
    const int x = tileX(tile), y = tileY(tile);
    if (room.map.tiles[y][x] == TILE_RUBBLE) return 15;
    for (int i = 0; i < 8; i += 2) {
        const auto& offset = directionOffsets[i];
        const int ax = x + offset.dx, ay = y + offset.dy;
        if (inside(ax, ay) && room.map.tiles[ay][ax] == TILE_PILLAR) return 10;
    }
    return 0;
}

int level(const DungeonRoom& room, uint8_t tile)
{
    ElevationTile height;
    getTileElevation(room.map, tileX(tile), tileY(tile), height);
    return height.level;
}

bool routeBetween(const TerrainGear& gear, uint8_t a, uint8_t b)
{
    return (gear.first == a && gear.second == b) ||
        (gear.first == b && gear.second == a);
}

bool deployable(TerrainGearKind kind)
{
    return isTerrainRope(kind) || kind == TerrainGearKind::Ladder ||
           kind == TerrainGearKind::Plank;
}

ItemID primaryItem(TerrainGearKind kind)
{
    switch (kind) {
        case TerrainGearKind::Hemp:
        case TerrainGearKind::HempHook: return ITEM_ROPE;
        case TerrainGearKind::Silk:
        case TerrainGearKind::SilkHook: return ITEM_SILK_ROPE;
        case TerrainGearKind::Ladder: return ITEM_LADDER;
        case TerrainGearKind::Plank: return ITEM_WOODEN_PLANK;
        case TerrainGearKind::Wedge: return ITEM_IRON_SPIKES;
        default: return ITEM_NONE;
    }
}

bool hasHook(TerrainGearKind kind)
{
    return kind == TerrainGearKind::HempHook || kind == TerrainGearKind::SilkHook;
}

bool transferEquipment(Character& character, TerrainGearKind kind, bool recover)
{
    const ItemID first = primaryItem(kind);
    if (first == ITEM_NONE) return false;
    if (!hasHook(kind))
        return recover ? addItem(character, first) : removeItem(character, first);
    // Keep both items in the same inventory transaction.
    const InventoryData before = character.inventory;
    const bool changed = recover
        ? addItem(character, first) && addItem(character, ITEM_GRAPPLING_HOOK)
        : removeItem(character, first) && removeItem(character, ITEM_GRAPPLING_HOOK);
    if (!changed) character.inventory = before;
    return changed;
}

void dirty(const TerrainGear& gear)
{
    markTileDirty(tileX(gear.first), tileY(gear.first));
    if (deployable(gear.kind)) {
        markTileDirty(tileX(gear.second), tileY(gear.second));
        if (gear.kind == TerrainGearKind::Plank)
            markTileDirty(tileX((gear.first + gear.second) / 2),
                          tileY((gear.first + gear.second) / 2));
    }
}

bool fullAction(TerrainGearAction action)
{
    return action == TerrainGearAction::Piton || action == TerrainGearAction::Plank ||
           action == TerrainGearAction::Ladder;
}

bool movementAction(TerrainGearAction action) { return action == TerrainGearAction::Rescue; }

void spend(Entity& actor, TerrainGearAction action, bool inCombat)
{
    if (!inCombat) return;
    if (!movementAction(action)) actor.turn.standardActionUsed = true;
    if (fullAction(action) || movementAction(action)) {
        actor.turn.moveActionUsed = true;
        if (fullAction(action)) actor.turn.movementRemaining = 0;
        else spendMovementCost(actor, uint8_t(1));
    }
}

bool canAct(const Entity& actor, TerrainGearAction action, bool inCombat)
{
    if (!actor.active || actor.type != ENTITY_PLAYER || !canCharacterAct(actor.character) ||
        hasCondition(actor.character, CONDITION_ABERRATION_GRABBED) ||
        hasCondition(actor.character, CONDITION_PRONE) || isAirborne(actor))
        return false;
    if (hasCondition(actor.character, CONDITION_PIT_BOTTOM) &&
        action != TerrainGearAction::Rescue && action != TerrainGearAction::Hook)
        return false;
    if (!inCombat) return true;
    if (!actor.turn.turnActive) return false;
    if (movementAction(action)) return actor.turn.movementRemaining != 0;
    return !actor.turn.standardActionUsed && (!fullAction(action) ||
        (!actor.turn.moveActionUsed && actor.turn.movementRemaining != 0));
}
}

bool isTerrainGearCommand(uint16_t command)
{
    return command >= TERRAIN_GEAR_COMMAND_BASE &&
           command < TERRAIN_GEAR_COMMAND_BASE + static_cast<uint8_t>(TerrainGearAction::Count);
}

bool getItemTerrainAction(ItemID item, TerrainGearAction& action)
{
    switch (item) {
        case ITEM_ROPE: action = TerrainGearAction::Hemp; break;
        case ITEM_SILK_ROPE: action = TerrainGearAction::Silk; break;
        case ITEM_GRAPPLING_HOOK: action = TerrainGearAction::Hook; break;
        case ITEM_HAMMER:
        case ITEM_PITON: action = TerrainGearAction::Piton; break;
        case ITEM_LADDER: action = TerrainGearAction::Ladder; break;
        case ITEM_WOODEN_PLANK: action = TerrainGearAction::Plank; break;
        case ITEM_CHALK: action = TerrainGearAction::Chalk; break;
        case ITEM_FISHING_POLE: action = TerrainGearAction::Fish; break;
        case ITEM_IRON_SPIKES: action = TerrainGearAction::Wedge; break;
        default: return false;
    }
    return true;
}

int terrainRopeLengthFeet(ItemID item)
{
    return item == ITEM_ROPE || item == ITEM_SILK_ROPE ? 50 : 0;
}

bool terrainRopeReaches(ItemID item, unsigned horizontalFeet, unsigned verticalFeet)
{
    const unsigned length = terrainRopeLengthFeet(item);
    return length && horizontalFeet <= length && verticalFeet <= length - horizontalFeet;
}

int carriedClimbingBonus(const Character& character)
{ return hasItem(character, ITEM_CLIMBERS_KIT) ? 2 : 0; }

int terrainClimbingBonus(const Character& character, bool securedRope)
{
    // Two circumstance bonuses from distinct sources (rope and kit).
    return carriedClimbingBonus(character) + (securedRope ? 5 : 0);
}

bool isTerrainRope(TerrainGearKind kind)
{
    return kind >= TerrainGearKind::Hemp && kind <= TerrainGearKind::SilkHook;
}

bool terrainGearCoversTile(const TerrainGear& gear, int x, int y)
{
    if (!inside(x, y) || gear.kind == TerrainGearKind::Empty) return false;
    const uint8_t at = tileIndex(x, y);
    if (gear.kind == TerrainGearKind::Plank)
        return at == (gear.first + gear.second) / 2;
    return gear.first == at || (deployable(gear.kind) && gear.second == at);
}

TerrainGearKind terrainRoute(const RoomMap& map, int fromX, int fromY, int toX, int toY)
{
    const DungeonRoom* room = currentRoom();
    if (!room || &room->map != &map || !floor(*room, fromX, fromY) ||
        !floor(*room, toX, toY)) return TerrainGearKind::Empty;
    const uint8_t a = tileIndex(fromX, fromY), b = tileIndex(toX, toY);
    for (const auto& gear : room->terrainGear) {
        if ((isTerrainRope(gear.kind) || gear.kind == TerrainGearKind::Ladder) &&
            routeBetween(gear, a, b) && supported(*room, gear.first) &&
            supported(*room, gear.second)) {
            const int rise = (level(*room, gear.first) - level(*room, gear.second)) * 5;
            if (gear.kind == TerrainGearKind::Ladder) {
                if (25 + rise * rise <= LadderLength * LadderLength) return gear.kind;
            } else if (rise > 0 && anchorDC(*room, gear.first) &&
                       terrainRopeReaches(primaryItem(gear.kind), 5, rise)) {
                return gear.kind;
            }
        }
    }
    return TerrainGearKind::Empty;
}

bool hasTerrainPlank(const DungeonRoom& room, int x, int y)
{
    for (const auto& gear : room.terrainGear)
        if (gear.kind == TerrainGearKind::Plank && terrainGearCoversTile(gear, x, y) &&
            supported(room, gear.first) && supported(room, gear.second) &&
            level(room, gear.first) == level(room, gear.second)) return true;
    return false;
}

bool isTerrainGap(const DungeonRoom& room, int x, int y)
{
    if (!inside(x, y)) return false;
    if (isOpenCollapsingPitTile(room, x, y)) return true;
    for (const auto& gear : room.terrainGear)
        if (gear.kind == TerrainGearKind::Gap && gear.first == tileIndex(x, y))
            return true;
    return false;
}

bool canCloseTerrainDoor(const DungeonRoom& room, int x, int y)
{
    for (const auto& gear : room.terrainGear)
        if (gear.kind == TerrainGearKind::Wedge && terrainGearCoversTile(gear, x, y))
            return false;
    return true;
}

bool hasPitRescueRoute(const DungeonRoom& room, int x, int y)
{
    if (!inside(x, y) || !isOpenCollapsingPitTile(room, x, y)) return false;
    for (const auto& gear : room.terrainGear)
        if (gear.second == tileIndex(x, y) &&
            ((isTerrainRope(gear.kind) && anchorDC(room, gear.first)) ||
             (gear.kind == TerrainGearKind::Ladder && supported(room, gear.first))))
            return true;
    return false;
}

bool canTraverseTerrainPlank(const DungeonRoom& room, int fromX, int fromY, int toX, int toY)
{
    if (!inside(fromX, fromY) || !inside(toX, toY)) return false;
    const uint8_t a = tileIndex(fromX, fromY), b = tileIndex(toX, toY);
    for (const auto& gear : room.terrainGear) {
        if (gear.kind != TerrainGearKind::Plank || !supported(room, gear.first) ||
            !supported(room, gear.second) ||
            level(room, gear.first) != level(room, gear.second)) continue;
        const uint8_t middle = (gear.first + gear.second) / 2;
        if ((a == middle && (b == gear.first || b == gear.second)) ||
            (b == middle && (a == gear.first || a == gear.second))) return true;
    }
    return false;
}

bool validTerrainGearRecord(const TerrainGear& gear)
{
    if (gear.kind > TerrainGearKind::FishingTarget || gear.first >= TileCount) return false;
    if (gear.kind == TerrainGearKind::FishingTarget) {
        const Item* item = getItem(static_cast<ItemID>(gear.second));
        return item && item->type == ITEMTYPE_ADVENTURING_GEAR && item->weight <= 2;
    }
    if (!deployable(gear.kind)) return gear.second == 0;
    if (gear.second >= TileCount) return false;
    if (gear.kind == TerrainGearKind::Plank)
        return tileDistance(gear.first, gear.second) == 2 &&
            (tileX(gear.first) == tileX(gear.second) || tileY(gear.first) == tileY(gear.second));
    return tileDistance(gear.first, gear.second) == 1;
}

bool encodeVisibleTerrainGear(const DungeonRoom& room,
                             uint8_t (&bytes)[1 + 3 * MAX_TERRAIN_GEAR])
{
    bytes[0] = 0;
    for (const auto& gear : room.terrainGear) {
        if (gear.kind == TerrainGearKind::Empty ||
            gear.kind == TerrainGearKind::FishingTarget) continue;
        if (!validTerrainGearRecord(gear)) return false;
        const int offset = 1 + bytes[0]++ * 3;
        bytes[offset] = static_cast<uint8_t>(gear.kind);
        bytes[offset + 1] = gear.first;
        bytes[offset + 2] = gear.second;
    }
    return true;
}

bool decodeVisibleTerrainGear(DungeonRoom& room, const uint8_t* bytes, uint8_t size)
{
    if (!bytes || size < 1 || bytes[0] > MAX_TERRAIN_GEAR ||
        size != 1 + 3 * bytes[0]) return false;
    TerrainGear gear[MAX_TERRAIN_GEAR]{};
    for (int i = 0; i < bytes[0]; ++i) {
        const int offset = 1 + 3 * i;
        gear[i].kind = static_cast<TerrainGearKind>(bytes[offset]);
        gear[i].first = bytes[offset + 1];
        gear[i].second = bytes[offset + 2];
        if (gear[i].kind == TerrainGearKind::Empty ||
            gear[i].kind >= TerrainGearKind::FishingTarget ||
            !validTerrainGearRecord(gear[i])) return false;
    }
    for (int i = 0; i < MAX_TERRAIN_GEAR; ++i) room.terrainGear[i] = gear[i];
    return true;
}

static bool hookLanding(const DungeonRoom& room, const Entity& actor,
                        uint8_t upper, uint8_t& lower)
{
    const uint8_t at = tileIndex(actor.x, actor.y);
    const int reach = tileDistance(at, upper) * 5 +
        (level(room, upper) - level(room, at)) * 5;
    if (!anchorDC(room, upper) || level(room, upper) <= level(room, at) ||
        reach > HookRange ||
        !hasLineOfSight(actor.x, actor.y, tileX(upper), tileY(upper), true))
        return false;
    int nearest = 255;
    for (int i = 0; i < 8; i += 2) {
        const auto& delta = directionOffsets[i];
        const int x = tileX(upper) + delta.dx, y = tileY(upper) + delta.dy;
        if (!floor(room, x, y)) continue;
        const uint8_t candidate = tileIndex(x, y);
        const auto plan = planElevationStep(room.map, x, y, tileX(upper), tileY(upper));
        const int distance = tileDistance(candidate, at);
        if (supported(room, candidate) && distance < nearest &&
            distance < tileDistance(upper, at) && plan.valid &&
            level(room, candidate) < level(room, upper) &&
            (plan.transition == ELEVATION_VERTICAL_FACE ||
             plan.transition == ELEVATION_STEEP_SLOPE)) {
            nearest = distance;
            lower = candidate;
        }
    }
    return nearest != 255;
}

const char* terrainGearResultMessage(TerrainGearAction action, TerrainGearResult result)
{
    if (result == TerrainGearResult::Invalid)
        return "That equipment cannot be used there.";
    if (result == TerrainGearResult::Failed)
        return action == TerrainGearAction::Hook ? "The hook fails to catch." :
                                                   "You hold the rope but fail to climb.";
    switch (action) {
        case TerrainGearAction::Hemp:
        case TerrainGearAction::Silk: return "Rope secured for the party.";
        case TerrainGearAction::Hook: return "The hook catches. The rope is secured.";
        case TerrainGearAction::Piton: return "Piton installed.";
        case TerrainGearAction::Ladder: return "Ladder placed.";
        case TerrainGearAction::Plank: return "Plank laid across the gap.";
        case TerrainGearAction::Chalk: return "Chalk mark placed.";
        case TerrainGearAction::Fish: return "You retrieve an item with the pole.";
        case TerrainGearAction::Recover: return "The tile has been cleared.";
        case TerrainGearAction::Rescue: return "You climb safely out of the pit.";
        case TerrainGearAction::Wedge: return "The doorway is wedged open.";
        default: return "Terrain equipment updated.";
    }
}

TerrainGearResult useTerrainGear(Entity& actor, TerrainGearAction action,
    int x, int y, bool inCombat, int roll)
{
    DungeonRoom* room = currentRoom();
    if (!room || action >= TerrainGearAction::Count || !inside(x, y) ||
        !inside(actor.x, actor.y) || !canAct(actor, action, inCombat) ||
        roll < 0 || roll > 20) return TerrainGearResult::Invalid;
    const uint8_t at = tileIndex(actor.x, actor.y), selected = tileIndex(x, y);
    const int distance = tileDistance(at, selected);
    const bool adjacent = distance == 1;
    using Result = TerrainGearResult;
    using Action = TerrainGearAction;
    using Kind = TerrainGearKind;
    auto& inventory = actor.character;
    if (action == Action::Fish && collectSecretPool(dungeon, actor, x, y)) {
        spend(actor, action, inCombat);
        return Result::Success;
    }
    if (action == Action::Recover || action == Action::Fish || action == Action::Rescue) {
        for (auto& gear : room->terrainGear) {
            if (action == Action::Recover) {
                if (distance > 1 || abs(level(*room, at) - level(*room, selected)) > 1 ||
                    !terrainGearCoversTile(gear, x, y)) continue;
                if (gear.kind == Kind::Chalk) {
                    dirty(gear);
                    gear = TerrainGear{};
                } else if (deployable(gear.kind) || gear.kind == Kind::Wedge) {
                    if (gear.kind == Kind::Plank && getEntityAt(
                        dungeon.entities, dungeon.entityCount,
                        tileX((gear.first + gear.second) / 2),
                        tileY((gear.first + gear.second) / 2))) return Result::Invalid;
                    if ((isTerrainRope(gear.kind) || gear.kind == Kind::Ladder) &&
                        isOpenCollapsingPitTile(*room, tileX(gear.second), tileY(gear.second)) &&
                        getEntityAt(dungeon.entities, dungeon.entityCount,
                                    tileX(gear.second), tileY(gear.second))) return Result::Invalid;
                    if (!transferEquipment(inventory, gear.kind, true)) return Result::Invalid;
                    dirty(gear);
                    gear = TerrainGear{};
                } else continue;
            } else if (action == Action::Fish) {
                if (gear.kind != Kind::FishingTarget || gear.first != selected) continue;
                if (!validTerrainGearRecord(gear) || distance * 5 > FishingRange ||
                    !hasItem(inventory, ITEM_FISHING_POLE) || !floor(*room, x, y) ||
                    !isTerrainGap(*room, x, y) ||
                    !hasLineOfSightFromFootprintAt(actor, actor.x, actor.y, x, y) ||
                    !addItem(inventory, static_cast<ItemID>(gear.second))) return Result::Invalid;
                gear = TerrainGear{};
            } else {
                const bool ladder = gear.kind == Kind::Ladder;
                if (selected != at || (!ladder && !isTerrainRope(gear.kind)) ||
                    gear.second != at ||
                    !hasCondition(actor.character, CONDITION_PIT_BOTTOM) ||
                    !isOpenCollapsingPitTile(*room, actor.x, actor.y)) continue;
                const int ax = tileX(gear.first), ay = tileY(gear.first);
                if (!(ladder ? supported(*room, gear.first) : anchorDC(*room, gear.first)) ||
                    getEntityAt(
                    dungeon.entities, dungeon.entityCount, ax, ay)) continue;
                spend(actor, action, inCombat);
                if (!ladder && (roll ? roll : rollDie(20)) + getSkillBonus(inventory, SKILL_CLIMB) +
                    carriedClimbingBonus(inventory) < 10) return Result::Failed;
                markEntityFootprintDirty(actor);
                actor.x = ax;
                actor.y = ay;
                removeCondition(inventory, CONDITION_PIT_BOTTOM);
                clearElevationTraversal(actor);
                triggerEntityWalkPose(actor);
                markEntityFootprintDirty(actor);
                return Result::Success;
            }
            spend(actor, action, inCombat);
            return Result::Success;
        }
        return Result::Invalid;
    }

    TerrainGear* slot = firstFree(*room);
    if (!slot || !floor(*room, x, y)) return Result::Invalid;
    TerrainGear gear;
    gear.first = selected;
    if (action == Action::Wedge) {
        bool socket = false;
        for (const auto& existing : room->terrainGear)
            if (existing.kind == Kind::DoorSocket && existing.first == selected)
                socket = true;
        if (!adjacent || !socket || !supported(*room, selected) ||
            abs(level(*room, at) - level(*room, selected)) > 1 ||
            !canCloseTerrainDoor(*room, x, y) || !removeItem(inventory, ITEM_IRON_SPIKES))
            return Result::Invalid;
        gear.kind = Kind::Wedge;
    } else if (action == Action::Piton || action == Action::Chalk) {
        if (distance > 1 || !supported(*room, selected) ||
            abs(level(*room, at) - level(*room, selected)) > 1) return Result::Invalid;
        gear.kind = action == Action::Piton ? Kind::Piton : Kind::Chalk;
        ItemID item = ITEM_CHALK;
        if (action == Action::Piton) {
            bool rock = room->map.tiles[y][x] == TILE_RUBBLE;
            for (int i = 0; i < 8; i += 2) {
                const auto& offset = directionOffsets[i];
                const auto plan = planElevationStep(room->map, x, y, x + offset.dx, y + offset.dy);
                if (isOpenCollapsingPitTile(*room, x + offset.dx, y + offset.dy) ||
                    (plan.valid && plan.movement == ELEVATION_DOWNHILL &&
                    (plan.transition == ELEVATION_VERTICAL_FACE ||
                     plan.transition == ELEVATION_STEEP_SLOPE))) rock = true;
            }
            if (!rock || anchorDC(*room, selected) || !hasItem(inventory, ITEM_HAMMER))
                return Result::Invalid;
            item = ITEM_PITON;
        }
        for (const auto& existing : room->terrainGear)
            if (existing.kind == gear.kind && existing.first == selected) return Result::Invalid;
        if (!removeItem(inventory, item)) return Result::Invalid;
    } else if (action == Action::Plank) {
        const int farX = x + x - actor.x, farY = y + y - actor.y;
        if (!adjacent || !inside(farX, farY) || !supported(*room, at) ||
            !isTerrainGap(*room, x, y) || hasTerrainPlank(*room, x, y))
            return Result::Invalid;
        gear.kind = Kind::Plank;
        gear.first = at;
        gear.second = tileIndex(farX, farY);
        if (!supported(*room, gear.second) || level(*room, at) != level(*room, gear.second) ||
            !removeItem(inventory, ITEM_WOODEN_PLANK)) return Result::Invalid;
    } else {
        const bool throwing = action == Action::Hook;
        const auto* startingPit = getTriggeredCollapsingPitAt(*room, actor.x, actor.y);
        const bool hookFromPit = throwing && startingPit &&
            isEnvironmentalPit(*startingPit) &&
            hasCondition(actor.character, CONDITION_PIT_BOTTOM);
        if (!hookFromPit && !supported(*room, at)) return Result::Invalid;
        if (hookFromPit && (!adjacent || !supported(*room, selected) ||
            !hasLineOfSightFromFootprintAt(actor, actor.x, actor.y, x, y)))
            return Result::Invalid;
        if (!throwing && !adjacent) return Result::Invalid;
        const auto plan = planElevationStep(room->map, actor.x, actor.y, x, y);
        const auto* pit = getTriggeredCollapsingPitAt(*room, x, y);
        const bool pitRoute = pit && isOpenCollapsingPitTile(*room, x, y);
        const int drop = (level(*room, at) - level(*room, selected)) * 5 +
            (pitRoute ? getCollapsingPitDepthFeet(*pit) : 0) -
            (hookFromPit ? getCollapsingPitDepthFeet(*startingPit) : 0);
        const bool ladder = action == Action::Ladder;
        if (!throwing && !pitRoute && (!plan.valid ||
            (plan.transition != ELEVATION_VERTICAL_FACE &&
             plan.transition != ELEVATION_STEEP_SLOPE))) return Result::Invalid;
        if (pitRoute && (throwing || drop <= 0 ||
            (ladder && !isEnvironmentalPit(*pit)))) return Result::Invalid;
        if (!pitRoute && (drop == 0 || !supported(*room, selected))) return Result::Invalid;
        if (hookFromPit && drop >= 0) return Result::Invalid;
        gear.first = drop < 0 ? selected : at;
        gear.second = drop < 0 ? at : selected;
        if (throwing && !hookFromPit && !hookLanding(*room, actor, selected, gear.second))
            return Result::Invalid;
        const int length = 5 + abs(drop);
        if (ladder) {
            gear.kind = Kind::Ladder;
            // Adjacent ladder uses the diagonal span, rounded conservatively.
            if (25 + drop * drop > LadderLength * LadderLength) return Result::Invalid;
        } else {
            const bool silk = action == Action::Silk ||
                (throwing && !hasItem(inventory, ITEM_ROPE));
            gear.kind = throwing ? (silk ? Kind::SilkHook : Kind::HempHook) :
                                   (silk ? Kind::Silk : Kind::Hemp);
            const int dc = anchorDC(*room, gear.first);
            if (!dc || !terrainRopeReaches(primaryItem(gear.kind), 5, length - 5) ||
                (!throwing && gear.first != at)) return Result::Invalid;
            if (throwing && (!hasItem(inventory, primaryItem(gear.kind)) ||
                              !hasItem(inventory, ITEM_GRAPPLING_HOOK))) return Result::Invalid;
            for (const auto& existing : room->terrainGear)
                if (deployable(existing.kind) && routeBetween(existing, gear.first, gear.second))
                    return Result::Invalid;
            if (throwing && (roll ? roll : rollDie(20)) +
                getAbilityModifier(inventory, ABILITY_DEXTERITY) < dc) {
                spend(actor, action, inCombat);
                return Result::Failed;
            }
        }
        for (const auto& existing : room->terrainGear)
            if (deployable(existing.kind) && routeBetween(existing, gear.first, gear.second))
                return Result::Invalid;
        if (!transferEquipment(inventory, gear.kind, false)) return Result::Invalid;
    }
    *slot = gear;
    dirty(gear);
    spend(actor, action, inCombat);
    return Result::Success;
}

bool useFacingTerrainGear(TerrainGearAction action)
{
    Entity* actor = getActiveMapPlayer();
    if (!actor || !currentRoom() || (combat.active &&
        (!isPlayerTurn() || !combat.waitingForPlayer))) return false;
    const DirectionOffset step = directionOffsets[moveDirection];
    int x = actor->x + step.dx, y = actor->y + step.dy;
    if (action == TerrainGearAction::Rescue) {
        x = actor->x;
        y = actor->y;
    }
    if (action == TerrainGearAction::Hook || action == TerrainGearAction::Fish) {
        const DungeonRoom& room = *currentRoom();
        const int range = action == TerrainGearAction::Hook ? HookRange : FishingRange;
        for (int i = 1; i <= range / 5; ++i) {
            const int tx = actor->x + step.dx * i, ty = actor->y + step.dy * i;
            if (!floor(room, tx, ty)) break;
            uint8_t lower = 0;
            const bool match = action == TerrainGearAction::Hook
                ? hookLanding(room, *actor, tileIndex(tx, ty), lower)
                : isTerrainGap(room, tx, ty);
            if (match) { x = tx; y = ty; break; }
        }
    }
    if (isMultiplayerExplorationActive())
        return requestMultiplayerTerrainGear(static_cast<uint8_t>(action), x, y);
    const auto result = useTerrainGear(*actor, action, x, y, combat.active);
    setSharedGameMessage(terrainGearResultMessage(action, result));
    if (combat.active && result != TerrainGearResult::Invalid) checkEndPlayerTurn();
    return result != TerrainGearResult::Invalid;
}
