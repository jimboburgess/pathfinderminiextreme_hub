#include "dungeon/mimic.h"

#include <cstdio>

#include "characters/combat_rules.h"
#include "characters/conditions.h"
#include "data/dice.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "data/game.h"
#include "dungeon/aberrationabilities.h"
#include "dungeon/brazierpuzzle.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/elevationcombat.h"
#include "dungeon/furniture.h"
#include "dungeon/loot.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/monstervariants.h"
#include "graphics/actionpose.h"
#include "graphics/display.h"
#include "graphics/messagelog.h"
#include "graphics/tiles.h"
#include "map/activemap.h"
#include "multiplayer/multiplayer_activity.h"
#include "multiplayer/multiplayer_session.h"

namespace {
bool eligibleFurniture(DungeonFurnitureType type)
{
    return type == FURNITURE_CRATE || type == FURNITURE_WOODEN_CHAIR ||
           type == FURNITURE_WOODEN_DRAWERS;
}

bool isNear(const Entity& actor, int x, int y)
{
    const int dx = actor.x > x ? actor.x - x : x - actor.x;
    const int dy = actor.y > y ? actor.y - y : y - actor.y;
    return dx <= 1 && dy <= 1;
}

void announceReveal(const char* object)
{
    char message[72];
    snprintf(message, sizeof(message), "The %s suddenly comes alive!", object);
    if (isMultiplayerExplorationActive())
        publishSharedGameplayMessage(message, SharedMessageCategory::COMBAT);
    else
        setGameMessage(message);
}
}

bool selectDungeonMimicDisguise(Dungeon& dungeon, uint8_t chancePercent)
{
    if (dungeon.encounterTheme != ENCOUNTER_SPIDER ||
        dungeon.encounterLevel < 6 || chancePercent == 0 ||
        dungeon.mimicGenerated) return false;
    if (chancePercent > 100) chancePercent = 100;
    for (uint8_t roomIndex = 0; roomIndex < dungeon.roomCount; ++roomIndex) {
        const DungeonRoom& room = dungeon.rooms[roomIndex];
        for (uint8_t y = 0; y < ROOM_HEIGHT; ++y)
            for (uint8_t x = 0; x < ROOM_WIDTH; ++x)
                if (room.map.tiles[y][x] == TILE_MIMIC_CHEST_SPAWN) {
                    dungeon.mimicGenerated = true;
                    return false;
                }
        for (const DungeonFurnitureInstance& furniture : room.furniture)
            if (furniture.mimicDisguised) {
                dungeon.mimicGenerated = true;
                return false;
            }
    }
    for (uint8_t roomIndex = 0; roomIndex < dungeon.roomCount; ++roomIndex) {
        DungeonRoom& room = dungeon.rooms[roomIndex];
        if (room.type == ROOM_ENTRANCE) continue;
        for (uint8_t y = 1; y + 1 < ROOM_HEIGHT; ++y)
            for (uint8_t x = 1; x + 1 < ROOM_WIDTH; ++x)
                if (room.map.tiles[y][x] == TILE_CHEST_SPAWN &&
                    random(100) < chancePercent) {
                    room.map.tiles[y][x] = TILE_MIMIC_CHEST_SPAWN;
                    dungeon.mimicGenerated = true;
                    return true;
                }
        for (DungeonFurnitureInstance& furniture : room.furniture)
            if (eligibleFurniture(furniture.type) &&
                random(100) < chancePercent) {
                furniture.mimicDisguised = true;
                dungeon.mimicGenerated = true;
                return true;
            }
    }
    return false;
}

bool isDungeonMimicDisguisedAt(const Dungeon& world, int x, int y)
{
    if (world.currentRoom >= world.roomCount || x < 0 || y < 0 ||
        x >= ROOM_WIDTH || y >= ROOM_HEIGHT) return false;
    const DungeonFurnitureInstance* furniture =
        getDungeonFurnitureAt(world.rooms[world.currentRoom], x, y);
    if (furniture && furniture->mimicDisguised) return true;
    for (uint8_t i = 0; world.entities && i < world.entityCount; ++i) {
        const Entity& chest = world.entities[i];
        if (chest.active && chest.type == ENTITY_CHEST &&
            chest.mimicDisguised && chest.x == x && chest.y == y)
            return true;
    }
    return false;
}

bool detectDungeonMimicAt(Dungeon& world, int x, int y,
                          int perceptionTotal)
{
    if (perceptionTotal < MIMIC_SEARCH_DC ||
        !isDungeonMimicDisguisedAt(world, x, y)) return false;
    DungeonFurnitureInstance* furniture =
        getDungeonFurnitureAt(world.rooms[world.currentRoom], x, y);
    if (furniture && furniture->mimicDisguised) {
        if (furniture->mimicDetected) return false;
        furniture->mimicDetected = true;
    } else {
        Entity* chest = nullptr;
        for (uint8_t i = 0; i < world.entityCount; ++i)
            if (world.entities[i].active &&
                world.entities[i].type == ENTITY_CHEST &&
                world.entities[i].mimicDisguised &&
                world.entities[i].x == x && world.entities[i].y == y) {
                chest = &world.entities[i]; break;
            }
        if (!chest || chest->mimicDetected) return false;
        chest->mimicDetected = true;
    }
    markTileDirty(x, y);
    return true;
}

MimicSurpriseResult resolveMimicSurprise(Entity& mimic, Entity& victim,
    int attackRoll, int damageRoll, int grabRoll)
{
    MimicSurpriseResult result{};
    if (!mimic.active || mimic.monsterID != MONSTER_MIMIC ||
        !victim.active || victim.type != ENTITY_PLAYER ||
        victim.character.state != STATE_ALIVE ||
        !canCombatMeleeReach(mimic, victim, 1))
        return result;
    result.attempted = true;
    const int bonus = mimic.monster->baseAttack +
        getAbilityModifier(mimic.character, ABILITY_STRENGTH) +
        getConditionAttackModifier(mimic.character) +
        getElevationAttackModifier(mimic, victim);
    const bool wasFlatFooted = hasCondition(victim.character,
        CONDITION_FLAT_FOOTED);
    if (!wasFlatFooted)
        addCondition(victim.character, CONDITION_FLAT_FOOTED, 0, 0);
    const int armorClass = getEntityArmorClass(victim);
    if (!wasFlatFooted)
        removeCondition(victim.character, CONDITION_FLAT_FOOTED);
    result.hit = resolveAttackRoll(attackRoll, bonus, armorClass, 20,
        false).hit;
    if (!result.hit) return result;
    const int rawDamage = damageRoll +
        getAbilityModifier(mimic.character, ABILITY_STRENGTH);
    const CombatDamageResult dealt = applyCombatDamage(victim,
        rawDamage > 0 ? rawDamage : 1, DAMAGE_BLUDGEONING);
    result.damage = dealt.damageApplied;
    if (result.damage > 0 && victim.character.state == STATE_ALIVE)
        result.grabbed = resolveAberrationContact(mimic, victim,
            result.damage, false, 0, grabRoll) == ABERRATION_APPLIED;
    return result;
}

bool revealDungeonMimicAt(Dungeon& dungeon, Entity& actor, int x, int y)
{
    if (gameState != GAME_DUNGEON || dungeon.currentRoom >= dungeon.roomCount ||
        dungeon.encounterTheme != ENCOUNTER_SPIDER ||
        actor.type != ENTITY_PLAYER || actor.character.state != STATE_ALIVE ||
        !isNear(actor, x, y) ||
        (isMultiplayerExplorationActive() && !multiplayerSession.isHost()))
        return false;
    DungeonRoom& room = dungeon.rooms[dungeon.currentRoom];
    if (room.type == ROOM_PUZZLE &&
        isCurrentBrazierPuzzleRewardAt(x, y) &&
        isCurrentBrazierPuzzleRewardSealed()) return false;
    Entity* chest = getEntityAt(dungeon.entities, dungeon.entityCount, x, y);
    if (chest != nullptr &&
        (chest->type != ENTITY_CHEST || !chest->mimicDisguised))
        chest = nullptr;
    DungeonFurnitureInstance* furniture = getDungeonFurnitureAt(room, x, y);
    if (chest == nullptr && (furniture == nullptr ||
        !furniture->mimicDisguised)) return false;
    if (chest != nullptr && dungeon.entityCount >= MAX_ENTITIES &&
        findFreeEntity(dungeon.entities, dungeon.entityCount) == nullptr)
        return false;
    const DungeonFurnitureType disguise = furniture != nullptr
        ? furniture->type : FURNITURE_NONE;
    const bool wasDetected = chest != nullptr
        ? chest->mimicDetected : furniture->mimicDetected;
    const char* object = chest != nullptr ? "treasure chest" :
        getDungeonFurnitureDefinition(disguise)->name;
    const bool combatWasActive = combat.active || isMultiplayerCombatActive();
    // The disguise is only furniture until this authoritative reveal. The
    // variant is chosen once and subsequently persists with the monster.
    const uint32_t variantRoll = static_cast<uint32_t>(dungeon.currentRoom) *
        37u + static_cast<uint32_t>(x) * 17u +
        static_cast<uint32_t>(y) * 13u + dungeon.encounterLevel * 7u;
    const MonsterVariant variant = selectMonsterVariant(MONSTER_MIMIC,
        dungeon.encounterLevel, dungeonEncounterCRLimit(
            dungeon.encounterLevel, DUNGEON_ENCOUNTER_NORMAL, false),
        variantRoll);
    Entity* mimic = spawnMonster(dungeon.entities, dungeon.entityCount,
        MONSTER_MIMIC, static_cast<uint8_t>(x), static_cast<uint8_t>(y),
        variant);
    if (mimic == nullptr) return false;
    if (chest != nullptr) {
        chest->mimicDisguised = false;
        chest->mimicGuarded = true;
        chest->active = false;
    } else {
        *furniture = DungeonFurnitureInstance{};
        room.map.tiles[y][x] = TILE_FLOOR;
    }
    mimic->awareOfPlayer = true;
    mimic->revealedToPlayer = true;
    mimic->visibleToPlayer = true;
    room.completed = false;
    triggerEntityActionPose(*mimic);
    playAbilityProjectile(ANIM_MIMIC_REVEAL, DAMAGE_NONE, x, y, x, y);
    markTileDirty(x, y);
    if (combatWasActive) {
        if (isMultiplayerCombatActive())
            startMultiplayerCombatFromCurrentRoom();
        else
            addCombatReinforcement(*mimic);
        announceReveal(object);
        if (isMultiplayerExplorationActive())
            synchronizeCurrentMultiplayerDungeonRoom();
        return true;
    }
    startCombat();
    const MimicSurpriseResult surprise = wasDetected ? MimicSurpriseResult{} :
        resolveMimicSurprise(*mimic, actor,
            rollDie(20), rollDie(8), rollDie(20));
    announceReveal(object);
    if (wasDetected)
        setSharedGameMessage("You spot the Mimic before it can surprise you!");
    if (surprise.attempted) {
        char message[80];
        snprintf(message, sizeof(message),
            surprise.hit ? "Mimic surprise slam hits for %d%s" :
                           "Mimic surprise slam misses!",
            surprise.damage, surprise.grabbed ? " and grabs!" : "!");
        if (isMultiplayerExplorationActive())
            publishSharedGameplayMessage(message, SharedMessageCategory::COMBAT);
        else
            setGameMessage(message);
    }
    if (isMultiplayerExplorationActive())
        synchronizeCurrentMultiplayerDungeonRoom();
    return true;
}

bool revealNearbyDungeonMimic(Dungeon& dungeon, Entity& actor)
{
    if (dungeon.currentRoom >= dungeon.roomCount) return false;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            const int x = actor.x + dx, y = actor.y + dy;
            if (x >= 0 && y >= 0 && x < ROOM_WIDTH && y < ROOM_HEIGHT &&
                revealDungeonMimicAt(dungeon, actor, x, y)) return true;
        }
    return false;
}

void releaseMimicRewardChest(Entity& defeated)
{
    if (defeated.monsterID != MONSTER_MIMIC ||
        defeated.character.state != STATE_DEAD) return;
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    for (uint8_t index = 0; entities != nullptr && index < count; ++index) {
        Entity& chest = entities[index];
        if (chest.type != ENTITY_CHEST || !chest.mimicGuarded ||
            chest.x != defeated.x || chest.y != defeated.y) continue;
        if (chest.active && chest.loot.generated) return;
        const bool finalRoom = dungeon.currentRoom == dungeon.treasureRoom;
        generateChestLoot(chest,
            finalRoom ? LOOT_CHEST_LARGE : LOOT_CHEST_MEDIUM,
            dungeon.encounterLevel,
            finalRoom ? LOOT_SOURCE_FINAL_TREASURE : LOOT_SOURCE_CHEST);
        for (uint8_t item = 0; item < defeated.loot.itemCount &&
             chest.loot.itemCount < MAX_CORPSE_LOOT_SLOTS; ++item)
            chest.loot.slots[chest.loot.itemCount++] = defeated.loot.slots[item];
        const uint32_t combinedGold = static_cast<uint32_t>(chest.loot.gold) +
            defeated.loot.gold;
        chest.loot.gold = combinedGold > UINT16_MAX ? UINT16_MAX :
            static_cast<uint16_t>(combinedGold);
        defeated.loot.itemCount = 0;
        defeated.loot.gold = 0;
        chest.active = true;
        chest.locked = false;
        chest.opened = true;
        chest.sprite = chestopenwith;
        markEntityFootprintDirty(chest);
        return;
    }
}

bool collectMimicRewardChest(Entity& chest, Entity& actor)
{
    if (chest.type != ENTITY_CHEST || !chest.active ||
        !chest.mimicGuarded || !chest.opened ||
        !chest.loot.generated || actor.type != ENTITY_PLAYER ||
        actor.character.state != STATE_ALIVE ||
        (isMultiplayerExplorationActive() && !multiplayerSession.isHost()))
        return false;
    const uint32_t oldGold = actor.character.inventory.gold;
    const uint16_t items = takeAllCorpseLoot(chest, actor.character);
    const uint16_t gold = actor.character.inventory.gold - oldGold;
    if (chest.loot.itemCount == 0 && chest.loot.gold == 0)
        chest.mimicGuarded = false;
    updateCurrentDungeonRoomCompletion(dungeon);
    char message[72];
    if (items != 0 || gold != 0)
        snprintf(message, sizeof(message),
            "You take %u item%s and %u GP from the Mimic's chest.",
            items, items == 1 ? "" : "s", gold);
    else
        snprintf(message, sizeof(message),
            "No room for the Mimic's remaining treasure.");
    if (isMultiplayerExplorationActive()) {
        publishSharedGameplayMessage(message, SharedMessageCategory::GAMEPLAY);
        synchronizeCurrentMultiplayerDungeonRoom();
    } else {
        setGameMessage(message);
    }
    return true;
}
