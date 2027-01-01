#include "dungeon/traps.h"
#include <Arduino.h>
#include "data/dice.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "dungeon/abilityresolver.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/elevationmovement.h"
#include "dungeon/flight.h"
#include "dungeon/roomgen.h"
#include "graphics/actionpose.h"
#include "graphics/display.h"
#include "graphics/messagelog.h"
#include "map/activemap.h"
#include "multiplayer/multiplayer_activity.h"

namespace {
constexpr int dx[] = {1,0,-1,0}, dy[] = {0,1,0,-1};
bool bank(const DungeonRoom& room, const Entity& actor, int x, int y)
{
    if (x < 1 || y < 1 || x + getEntityTileWidth(actor) >= ROOM_WIDTH ||
        y + getEntityTileHeight(actor) >= ROOM_HEIGHT ||
        !hasElevationFootprintSupport(room.map, x, y, getEntityTileWidth(actor),
                                      getEntityTileHeight(actor))) return false;
    for (int oy = 0; oy < getEntityTileHeight(actor); ++oy)
        for (int ox = 0; ox < getEntityTileWidth(actor); ++ox) {
            const int px = x + ox, py = y + oy;
            if (!isDungeonFloorTerrain(room.map.tiles[py][px]) ||
                isTerrainGap(room, px, py)) return false;
            const auto* occupant = getEntityAt(dungeon.entities, dungeon.entityCount, px, py);
            if (occupant && occupant != &actor) return false;
        }
    return true;
}

void move(Entity& actor, int x, int y)
{
    markEntityFootprintDirty(actor);
    actor.x = x;
    actor.y = y;
    clearElevationTraversal(actor);
    triggerEntityWalkPose(actor);
    markEntityFootprintDirty(actor);
}

void fall(Entity& actor, const TrapInstance& trap, int approachDropFeet = 0)
{
    const int feet = getCollapsingPitDepthFeet(trap);
    if (!addCondition(actor.character, CONDITION_PIT_BOTTOM, feet, 0)) return;
    resolveElevationFall(actor, feet + approachDropFeet, 0);
    applyEnvironmentalPitSpikes(actor, trap);
    markEntityFootprintDirty(actor);
}
}

bool placeEnvironmentalPit(DungeonRoom& room, uint8_t level, uint32_t seed)
{
    TrapInstance* slot = nullptr;
    for (auto& trap : room.traps) if (trap.id == TRAP_NONE) { slot = &trap; break; }
    if (!slot) return false;
    constexpr int cells = ROOM_HEIGHT * ROOM_WIDTH;
    unsigned attempts = 0;
    for (int i = 0; i < cells && attempts < 6; ++i) {
        const int tile = (seed + i) % cells, x = tile % ROOM_WIDTH, y = tile / ROOM_WIDTH;
        if (x < 2 || y < 2 || x >= ROOM_WIDTH-2 || y >= ROOM_HEIGHT-2 ||
            room.map.tiles[y][x] != TILE_FLOOR ||
            (room.secret.kind != SECRET_NONE &&
             abs(room.secret.tile % ROOM_WIDTH - x) <= 1 &&
             abs(room.secret.tile / ROOM_WIDTH - y) <= 1) ||
            isTerrainGap(room, x, y)) continue;
        bool reserved = false;
        for (const auto& terrain : room.terrainGear)
            if (terrainGearCoversTile(terrain, x, y)) reserved = true;
        for (const auto& t : room.traps)
            if (t.id != TRAP_NONE && abs(t.x - x) <= 1 && abs(t.y - y) <= 1)
                reserved = true;
        for (int sy = y-1; sy <= y; ++sy)
            for (int sx = x-1; sx <= x; ++sx) {
                const auto marker = room.map.tiles[sy][sx];
                if (marker == TILE_ENEMY_START || marker == TILE_GIANT_SPIDER_START ||
                    marker == TILE_MEDIUM_SPIDER_START || marker == TILE_SKELETON_START ||
                    marker == TILE_SKELETON_MAGE_START || marker == TILE_CHEST_SPAWN ||
                    marker == TILE_MIMIC_CHEST_SPAWN || marker == TILE_LOOT_SPAWN)
                    reserved = true;
            }
        int banks = 0;
        for (int d = 0; d < 4; ++d)
            if (isDungeonFloorTerrain(room.map.tiles[y+dy[d]][x+dx[d]]) &&
                !isTerrainGap(room, x+dx[d], y+dy[d])) ++banks;
        if (reserved || banks < 2) continue;
        ++attempts;
        slot->id = room.encounterTheme == ENCOUNTER_GOBLIN && (seed & 1)
            ? TRAP_SPIKE_PIT : (seed & 2) ? TRAP_WEAK_LEDGE : TRAP_CONCEALED_PIT;
        slot->x = x; slot->y = y; slot->level = level;
        slot->controlGroup = (seed >> 8) & 15;
        slot->hp = getTrapMaxHP(*slot);
        slot->triggered = true;
        if (!validateRoomConnectivity(room, false)) { *slot = TrapInstance{}; continue; }
        slot->triggered = (seed >> 24) % 5 == 0;
        slot->discovered = slot->triggered;
        return true;
    }
    return false;
}

void applyEnvironmentalPitSpikes(Entity& actor, const TrapInstance& trap)
{
    if (trap.id == TRAP_SPIKE_PIT && actor.character.state == STATE_ALIVE)
        applyCombatDamage(actor, rollDice(1 + (trap.level - 1) / 7, 6), DAMAGE_PIERCING);
}

bool triggerEnvironmentalPit(Entity& actor, TrapInstance& trap, int reflexRoll,
                             int approachDropFeet)
{
    if (!isEnvironmentalPit(trap) || !isTrapActive(trap) || isAirborne(actor) ||
        dungeon.currentRoom >= dungeon.roomCount) return false;
    trap.triggered = trap.discovered = true;
    markTileDirty(trap.x, trap.y);
    playAbilityImpactFlash(IMPACT_DAMAGE, DAMAGE_BLUDGEONING, trap.x, trap.y);
    if (getEntityTileWidth(actor) != 1 || getEntityTileHeight(actor) != 1) {
        setSharedGameMessage("The floor collapses, but the creature straddles the pit.");
        return true;
    }
    if (trap.x < actor.x || trap.y < actor.y ||
        trap.x >= actor.x + getEntityTileWidth(actor) ||
        trap.y >= actor.y + getEntityTileHeight(actor)) {
        setSharedGameMessage("The floor collapses beside you.");
        return true;
    }
    const auto& room = dungeon.rooms[dungeon.currentRoom];
    const int roll = reflexRoll ? reflexRoll : rollDie(20);
    if (roll == 20 || (roll != 1 && roll + getEntitySavingThrowBonus(actor, SAVE_REFLEX) >= 15)) {
        for (int d = 0; d < 4; ++d) {
            const int x = actor.x + dx[d], y = actor.y + dy[d];
            if (!bank(room, actor, x, y)) continue;
            move(actor, x, y);
            setSharedGameMessage("You dodge the collapsing floor!");
            resolveElevationFall(actor, approachDropFeet, 0);
            return true;
        }
    }
    setSharedGameMessage("The floor gives way!");
    fall(actor, trap, approachDropFeet);
    return true;
}

bool resolveEnvironmentalPitLanding(Entity& actor, int approachDropFeet)
{
    if (dungeon.currentRoom >= dungeon.roomCount || isAirborne(actor))
        return false;
    if (getEntityTileWidth(actor) != 1 || getEntityTileHeight(actor) != 1)
        return false;
    auto& room = dungeon.rooms[dungeon.currentRoom];
    auto* trap = getTrapAt(room, actor.x, actor.y);
    if (!trap || !isEnvironmentalPit(*trap) ||
        hasTerrainPlank(room, actor.x, actor.y)) return false;
    if (trap->triggered) {
        fall(actor, *trap, approachDropFeet);
        return true;
    }
    return triggerEnvironmentalPit(actor, *trap, 0, approachDropFeet);
}

bool enterOpenEnvironmentalPit(Entity& actor, int x, int y, bool spend)
{
    if (dungeon.currentRoom >= dungeon.roomCount || isAirborne(actor) ||
        !canCharacterAct(actor.character) ||
        abs(int(actor.x)-x)+abs(int(actor.y)-y) != 1 ||
        (spend && !actor.turn.movementRemaining) ||
        getEntityTileWidth(actor) != 1 || getEntityTileHeight(actor) != 1) return false;
    const auto& room = dungeon.rooms[dungeon.currentRoom];
    const auto* pit = getTriggeredCollapsingPitAt(room, x, y);
    if (!pit || !isEnvironmentalPit(*pit) || hasTerrainPlank(room, x, y) ||
        getEntityAt(dungeon.entities, dungeon.entityCount, x, y)) return false;
    move(actor, x, y);
    if (spend) { actor.turn.moveActionUsed = true; --actor.turn.movementRemaining; }
    fall(actor, *pit);
    return true;
}

bool attemptEnvironmentalPitEscape(Entity& actor, bool inCombat, int roll)
{
    if (gameState != GAME_DUNGEON || dungeon.currentRoom >= dungeon.roomCount ||
        !hasCondition(actor.character, CONDITION_PIT_BOTTOM) ||
        !canCharacterAct(actor.character) ||
        (inCombat && !actor.turn.movementRemaining)) return false;
    const auto& room = dungeon.rooms[dungeon.currentRoom];
    const auto* pit = getTriggeredCollapsingPitAt(room, actor.x, actor.y);
    if (!pit || !isEnvironmentalPit(*pit)) return false;
    for (int d = 0; d < 4; ++d) {
        const int x = actor.x + dx[d], y = actor.y + dy[d];
        if (!bank(room, actor, x, y)) continue;
        if (inCombat) { actor.turn.moveActionUsed = true; --actor.turn.movementRemaining; }
        const int check = roll ? roll : rollDie(20);
        if (!canNaturallyClimb(actor) && check + getSkillBonus(actor.character, SKILL_CLIMB) +
            carriedClimbingBonus(actor.character) < 15 && check != 20) {
            setSharedGameMessage("You lose your grip on the pit wall.");
            return true;
        }
        removeCondition(actor.character, CONDITION_PIT_BOTTOM);
        move(actor, x, y);
        setSharedGameMessage("The climber reaches the pit rim.");
        return true;
    }
    return false;
}
