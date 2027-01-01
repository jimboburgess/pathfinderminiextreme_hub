#include "map/search.h"

#include <cstdio>
#include <cstring>

#include "characters/characters.h"
#include "data/dice.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/elevation.h"
#include "dungeon/furniture.h"
#include "dungeon/loot.h"
#include "dungeon/mimic.h"
#include "dungeon/traps.h"
#include "graphics/display.h"
#include "graphics/dungeonstone.h"
#include "graphics/messagelog.h"
#include "input/menu.h"
#include "map/activemap.h"
#include "map/dungeontools.h"
#include "multiplayer/multiplayer_activity.h"

namespace {
bool targeting = false;
bool disableTargeting = false;
uint8_t targetRoom = NO_ROOM;
GameState targetMap = GAME_DUNGEON;
int8_t offeredX = -1;
int8_t offeredY = -1;
uint8_t offeredRoom = NO_ROOM;
uint8_t narrationSequence = 0;
constexpr uint8_t RUBBLE_COIN_CHANCE = 2;
constexpr uint8_t CRYPT_RUBBLE_COIN_CHANCE = 4;

int trapfindingBonus(const Character& character)
{
    return character.characterClass == CLASS_ROGUE && character.level > 0
        ? (character.level / 2 > 0 ? character.level / 2 : 1) : 0;
}

uint32_t mixSearch(uint32_t value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

uint32_t searchRoll(const DungeonRoom& room, int x, int y, uint8_t source)
{
    return mixSearch(dungeonStoneSeed(dungeon) ^
        dungeonStoneRoomKey(room) ^ (uint32_t(x) * 0x9e3779b9u) ^
        (uint32_t(y) * 0x85ebca6bu) ^ (uint32_t(source) * 0xc2b2ae35u));
}

bool collected(const DungeonRoom& room, int x, int y)
{
    const unsigned index = unsigned(y) * ROOM_WIDTH + unsigned(x);
    return (room.searchedLoot[index / 8] & (1u << (index % 8))) != 0;
}

void markCollected(DungeonRoom& room, int x, int y)
{
    const unsigned index = unsigned(y) * ROOM_WIDTH + unsigned(x);
    room.searchedLoot[index / 8] |= uint8_t(1u << (index % 8));
}

Entity* remainsAt(int x, int y)
{
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    for (uint8_t i = 0; entities && i < count; ++i)
        if (entities[i].active && entities[i].type == ENTITY_MONSTER &&
            isLootable(entities[i].character) &&
            entityOccupiesTile(entities[i], x, y))
            return &entities[i];
    return nullptr;
}

Entity* chestAt(int x, int y)
{
    uint8_t count = 0;
    Entity* entities = getActiveMapEntities(count);
    for (uint8_t i = 0; entities && i < count; ++i)
        if (entities[i].active && entities[i].type == ENTITY_CHEST &&
            entityOccupiesTile(entities[i], x, y))
            return &entities[i];
    return nullptr;
}

bool canSelectSearch(const Entity& actor)
{
    if (!actor.active || actor.type != ENTITY_PLAYER ||
        &actor != getActiveMapPlayer() || !canCharacterAct(actor.character))
        return false;
    return !combat.active || (getCurrentCombatant() == &actor &&
        isPlayerTurn() && combat.waitingForPlayer &&
        !actor.turn.standardActionUsed);
}

bool canSearch(const Entity& actor)
{
    return canSelectSearch(actor) &&
        canAuthoritativelyChangeMultiplayerRoom();
}

void spendSearchAction(Entity& actor)
{
    if (!combat.active) return;
    actor.turn.standardActionUsed = true;
    checkEndPlayerTurn();
}

const char* searchContextName(SearchContext context)
{
    switch (context) {
        case SearchContext::CRATE: return "in the crate";
        case SearchContext::BARREL: return "in the barrel";
        case SearchContext::DRAWERS: return "in the drawers";
        case SearchContext::RUBBLE: return "beneath the rubble";
        case SearchContext::REMAINS: return "among the remains";
        default: return "nearby";
    }
}

const char* trapSearchName(TrapID id)
{
    switch (id) {
        case TRAP_SPIKE_PLATE: case TRAP_COLLAPSING_PIT: return "pressure plate";
        case TRAP_CONCEALED_PIT: return "concealed pit";
        case TRAP_SPIKE_PIT: return "spike pit";
        case TRAP_WEAK_LEDGE: return "crumbling floor";
        case TRAP_ARROW: case TRAP_POISON_DART: return "dart holes";
        case TRAP_GREASE: case TRAP_WEB: case TRAP_SLEEP:
        case TRAP_COLOR_SPRAY: return "magical runes";
        default: return "concealed trap";
    }
}

uint32_t cosmeticSearchSeed(int x, int y)
{
    uint32_t seed = 0x5e8c1d2bu ^ (uint32_t(x) * 0x9e3779b9u) ^
        (uint32_t(y) * 0x85ebca6bu);
    if (gameState == GAME_DUNGEON && dungeon.currentRoom < dungeon.roomCount)
        seed ^= dungeonStoneSeed(dungeon) ^
            dungeonStoneRoomKey(dungeon.rooms[dungeon.currentRoom]);
    return mixSearch(seed);
}

void searchMessage(const SearchOutcome& outcome, const Entity& actor)
{
    if (isMultiplayerCombatActive()) return; // The combat event carries the result.
    if (isMultiplayerExplorationActive() && &actor != getActiveMapPlayer() &&
        !searchHasImportantResult(outcome)) return;
    char message[128] = {};
    formatSearchOutcomeMessage(outcome, message, sizeof(message));
    if (searchHasImportantResult(outcome))
        setSharedGameMessage(message);
    else
        setLocalGameMessage(message);
}

void inspectElevation(SearchOutcome& outcome, const DungeonRoom& room,
                      int x, int y)
{
    ElevationTile tile;
    if (!getTileElevation(room.map, x, y, tile)) return;
    outcome.elevationFeet = static_cast<uint8_t>(tile.level * 5);
    outcome.elevationTransition = static_cast<uint8_t>(tile.transition);
    outcome.elevationUphill = static_cast<uint8_t>(tile.uphill);
    if (tile.transition == ELEVATION_VERTICAL_FACE) {
        const int dx[] = {0, 1, 0, -1};
        const int dy[] = {-1, 0, 1, 0};
        for (int i = 0; i < 4; ++i) {
            ElevationTile neighbor;
            if (getTileElevation(room.map, x + dx[i], y + dy[i], neighbor) &&
                tile.level > neighbor.level) {
                const uint8_t drop = static_cast<uint8_t>(
                    (tile.level - neighbor.level) * 5);
                if (drop > outcome.verticalDropFeet)
                    outcome.verticalDropFeet = drop;
            }
        }
    }
}
}

bool searchPerceptionSucceeds(int total, int dc) { return total >= dc; }

uint8_t searchLootChance(SearchLootTarget target)
{
    switch (target) {
        case SearchLootTarget::CRATE: return 60;
        case SearchLootTarget::BARREL: return 50;
        case SearchLootTarget::DRAWERS: return 45;
        case SearchLootTarget::RUBBLE: return 20;
        case SearchLootTarget::FLOOR: return 2;
        default: return 0;
    }
}

bool searchHasImportantResult(const SearchOutcome& outcome)
{
    return outcome.secret != SECRET_NOTHING ||
        outcome.mimicDetected || outcome.discoveredTrap != TRAP_NONE ||
        outcome.item != ITEM_NONE || outcome.gold != 0 ||
        outcome.result == SearchResult::INVENTORY_FULL ||
        outcome.result == SearchResult::ALREADY_EMPTIED;
}

void formatSearchOutcomeMessage(const SearchOutcome& outcome,
                                char* buffer, size_t capacity)
{
    if (!buffer || capacity == 0) return;
    buffer[0] = '\0';
    // Keep simultaneous discoveries in priority order and within the
    // multiplayer message size where ordinary item names permit.
    if (outcome.mimicDetected)
        snprintf(buffer, capacity, "Mimic revealed!");
    if (outcome.discoveredTrap != TRAP_NONE) {
        const size_t used = std::strlen(buffer);
        snprintf(buffer + used, capacity - used, "%sTrap found: %s.",
                 used ? " " : "", trapSearchName(outcome.discoveredTrap));
    }
    if (outcome.secret != SECRET_NOTHING) {
        const size_t used = std::strlen(buffer);
        snprintf(buffer + used, capacity - used, "%s%s", used ? " " : "",
                 secretObservationText(outcome.secret));
    }
    if (outcome.item != ITEM_NONE || outcome.gold != 0) {
        const size_t used = std::strlen(buffer);
        if (outcome.item != ITEM_NONE) {
            const Item* item = getItem(outcome.item);
            snprintf(buffer + used, capacity - used, "%sFound %s %s.",
                     used ? " " : "", item ? item->name : "an item",
                     searchContextName(outcome.context));
        } else snprintf(buffer + used, capacity - used, "%sFound %u gp %s.",
                        used ? " " : "", unsigned(outcome.gold),
                        searchContextName(outcome.context));
    }
    if (buffer[0]) return;
    if (outcome.result == SearchResult::INVENTORY_FULL)
        snprintf(buffer, capacity, "Your inventory is full.");
    else if (outcome.result == SearchResult::ALREADY_EMPTIED)
        snprintf(buffer, capacity, "You already emptied this %s.",
            outcome.context == SearchContext::CRATE ? "crate" :
            outcome.context == SearchContext::BARREL ? "barrel" :
            outcome.context == SearchContext::DRAWERS ? "chest of drawers" :
            "spot");
    else if (outcome.elevationFeet != 0 || outcome.elevationTransition != 0) {
        const char* direction = "north";
        switch (static_cast<Direction>(outcome.elevationUphill)) {
            case DIR_EAST: direction = "east"; break;
            case DIR_SOUTH: direction = "south"; break;
            case DIR_WEST: direction = "west"; break;
            default: break;
        }
        const char* kind = outcome.elevationTransition == ELEVATION_STAIRS ? "Stairs" :
            outcome.elevationTransition == ELEVATION_GENTLE_SLOPE ? "Gentle slope" :
            outcome.elevationTransition == ELEVATION_STEEP_SLOPE ? "Steep slope" :
            outcome.elevationTransition == ELEVATION_VERTICAL_FACE ? "Vertical face" : "Level ground";
        if (outcome.verticalDropFeet)
            snprintf(buffer, capacity, "Elevation: %u ft. Vertical drop: %u ft.",
                     unsigned(outcome.elevationFeet), unsigned(outcome.verticalDropFeet));
        else if (outcome.elevationTransition == ELEVATION_FLAT)
            snprintf(buffer, capacity, "Elevation: %u ft.",
                     unsigned(outcome.elevationFeet));
        else snprintf(buffer, capacity, "Elevation: %u ft. %s - uphill %s.",
                      unsigned(outcome.elevationFeet), kind, direction);
    }
    else if (outcome.result == SearchResult::MISSED ||
             outcome.result == SearchResult::EMPTY)
        snprintf(buffer, capacity, "%s", searchSceneDescription(
            outcome.scene, outcome.cosmeticSeed, narrationSequence++));
}

void presentLocalSearchObservationAt(int x, int y)
{
    SearchOutcome observation;
    observation.result = SearchResult::EMPTY;
    observation.cosmeticSeed = cosmeticSearchSeed(x, y);
    observation.scene = gameState == GAME_DUNGEON &&
        dungeon.currentRoom < dungeon.roomCount
        ? dungeonSearchSceneAt(dungeon, dungeon.rooms[dungeon.currentRoom], x, y)
        : forestSearchScene(getActiveMapTile(x, y));
    if (gameState == GAME_DUNGEON && dungeon.currentRoom < dungeon.roomCount)
        inspectElevation(observation, dungeon.rooms[dungeon.currentRoom], x, y);
    const Entity* chest = gameState == GAME_DUNGEON ? chestAt(x, y) : nullptr;
    if (chest)
        observation.scene = chest->mimicDetected
            ? SearchScene::KNOWN_MIMIC : SearchScene::CHEST;
    else if (remainsAt(x, y))
        observation.scene = SearchScene::REMAINS;
    char message[128] = {};
    formatSearchOutcomeMessage(observation, message, sizeof(message));
    setLocalGameMessage(message);
}

ItemID hiddenSearchItem(const DungeonRoom& room, int x, int y,
                        const DungeonFurnitureInstance* furniture)
{
    if (x < 0 || y < 0 || x >= ROOM_WIDTH || y >= ROOM_HEIGHT)
        return ITEM_NONE;
    MundaneLootPool pool = MUNDANE_LOOT_NONE;
    SearchLootTarget target = SearchLootTarget::DECORATION;
    uint8_t source = 0;
    if (furniture != nullptr) {
        if (furniture->mimicDisguised) return ITEM_NONE;
        if (furniture->type == FURNITURE_CRATE) {
            pool = MUNDANE_LOOT_CRATE; source = 1;
            target = SearchLootTarget::CRATE;
        } else if (furniture->type == FURNITURE_WOODEN_DRAWERS) {
            pool = MUNDANE_LOOT_CRATE; source = 5;
            target = SearchLootTarget::DRAWERS;
        } else if (furniture->type == FURNITURE_BARREL) {
            pool = MUNDANE_LOOT_BARREL; source = 2;
            target = SearchLootTarget::BARREL;
        }
        x = furniture->searchOrigin % ROOM_WIDTH;
        y = furniture->searchOrigin / ROOM_WIDTH;
    } else if (room.map.tiles[y][x] == TILE_RUBBLE) {
        pool = MUNDANE_LOOT_RUBBLE; source = 3;
        target = SearchLootTarget::RUBBLE;
    } else if (room.map.tiles[y][x] == TILE_FLOOR) {
        pool = MUNDANE_LOOT_LOST_SUPPLIES; source = 4;
        target = SearchLootTarget::FLOOR;
    }
    if (pool == MUNDANE_LOOT_NONE) return ITEM_NONE;
    const uint32_t roll = searchRoll(room, x, y, source);
    if (roll % 100u >= searchLootChance(target))
        return ITEM_NONE;
    if (((roll >> 9) & 3u) == 0) {
        MundaneLootPool themed = MUNDANE_LOOT_CAVERN_REMAINS;
        if (dungeon.encounterTheme == ENCOUNTER_GOBLIN)
            themed = MUNDANE_LOOT_GOBLINOID;
        else if (dungeon.encounterTheme == ENCOUNTER_UNDEAD)
            themed = MUNDANE_LOOT_CRYPT;
        else if (dungeon.encounterTheme == ENCOUNTER_ABERRATION)
            themed = MUNDANE_LOOT_ABERRATION_VICTIMS;
        return selectMundaneLootAvailable(themed, roll >> 11);
    }
    return selectMundaneLootAvailable(pool, roll >> 11);
}

SearchOutcome resolveAuthoritativeSearchTile(
    Entity& actor, int x, int y, SearchRolls rolls)
{
    SearchOutcome outcome;
    if ((gameState != GAME_DUNGEON && gameState != GAME_FOREST) ||
        !actor.active || actor.type != ENTITY_PLAYER ||
        !canCharacterAct(actor.character) ||
        !isInsideActiveMap(x, y) ||
        getEntityGridDistanceToTile(actor, x, y) != 1)
        return outcome;
    if (gameState == GAME_DUNGEON &&
        dungeon.currentRoom >= dungeon.roomCount)
        return outcome;

    DungeonRoom* room = gameState == GAME_DUNGEON
        ? &dungeon.rooms[dungeon.currentRoom] : nullptr;
    DungeonFurnitureInstance* furniture = room
        ? getDungeonFurnitureAt(*room, x, y) : nullptr;
    Entity* remains = remainsAt(x, y);
    const bool disguisedMimic = room &&
        isDungeonMimicDisguisedAt(dungeon, x, y);
    outcome.scene = room ? dungeonSearchSceneAt(dungeon, *room, x, y)
        : forestSearchScene(getActiveMapTile(x, y));
    if (room) inspectElevation(outcome, *room, x, y);
    if (room) {
        if (const Entity* chest = chestAt(x, y))
            outcome.scene = chest->mimicDetected
                ? SearchScene::KNOWN_MIMIC : SearchScene::CHEST;
    }
    outcome.cosmeticSeed = cosmeticSearchSeed(x, y);
    if (furniture && furniture->type == FURNITURE_CRATE)
        outcome.context = SearchContext::CRATE;
    else if (furniture && furniture->type == FURNITURE_BARREL)
        outcome.context = SearchContext::BARREL;
    else if (furniture && furniture->type == FURNITURE_WOODEN_DRAWERS)
        outcome.context = SearchContext::DRAWERS;
    else if (room && room->map.tiles[y][x] == TILE_RUBBLE)
        outcome.context = SearchContext::RUBBLE;
    else if (remains) {
        outcome.context = SearchContext::REMAINS;
        outcome.scene = SearchScene::REMAINS;
    }

    const bool passed = searchPerceptionSucceeds(
        rolls.item + getSkillBonus(actor.character, SKILL_PERCEPTION));
    if (!passed) outcome.result = SearchResult::MISSED;
    else if (remains) {
        generateCorpseLoot(*remains, actor.character.level);
        if (remains->loot.itemCount > 0) {
            const ItemID found = remains->loot.slots[0].item.itemID;
            if (takeCorpseLootItem(*remains, 0, actor.character)) {
                outcome.item = found;
                outcome.result = SearchResult::FOUND;
            } else outcome.result = SearchResult::INVENTORY_FULL;
        } else {
            outcome.gold = takeCorpseGold(*remains, actor.character);
            outcome.result = outcome.gold ? SearchResult::FOUND : SearchResult::EMPTY;
            if (outcome.gold) finishLootingCorpse(*remains);
        }
    } else if (room && disguisedMimic) {
        // The creature supplies no independent crate, chest, or floor loot.
        outcome.result = SearchResult::EMPTY;
    } else if (room) {
        const bool already = furniture ? furniture->searchEmptied
                                       : collected(*room, x, y);
        if (already) outcome.result = SearchResult::ALREADY_EMPTIED;
        else {
            const ItemID item = hiddenSearchItem(*room, x, y, furniture);
            if (item == ITEM_NONE) {
                // A little loose coin can be buried in an otherwise empty
                // rubble patch. Its amount is also fixed for this room/tile.
                const uint32_t roll = searchRoll(*room, x, y, 7);
                const uint8_t coinChance = dungeon.encounterTheme ==
                    ENCOUNTER_UNDEAD ? CRYPT_RUBBLE_COIN_CHANCE :
                    RUBBLE_COIN_CHANCE;
                if (!furniture && room->map.tiles[y][x] == TILE_RUBBLE &&
                    roll % 100u < coinChance) {
                    const uint16_t amount = uint16_t(1u + (roll >> 8) % 5u);
                    const uint32_t roomForGold = UINT32_MAX -
                        actor.character.inventory.gold;
                    if (roomForGold < amount)
                        outcome.result = SearchResult::INVENTORY_FULL;
                    else {
                        outcome.gold = amount;
                        actor.character.inventory.gold += amount;
                        markCollected(*room, x, y);
                        outcome.result = SearchResult::FOUND;
                    }
                } else outcome.result = SearchResult::EMPTY;
            }
            else if (!addItem(actor.character, item))
                outcome.result = SearchResult::INVENTORY_FULL;
            else {
                outcome.item = item;
                outcome.result = SearchResult::FOUND;
                if (furniture) {
                    furniture->searchEmptied = true;
                    markCollected(*room, x, y);
                }
                else markCollected(*room, x, y);
            }
        }
    } else outcome.result = SearchResult::EMPTY;

    if (room) {
        TrapInstance* trap = getTrapAt(*room, x, y);
        if (trap && isTrapActive(*trap) && !trap->discovered &&
            attemptTargetedTrapDiscovery(*trap,
                rolls.trap + getSkillBonus(actor.character, SKILL_PERCEPTION) +
                trapfindingBonus(actor.character)) == TRAP_DISCOVERY_SUCCESS) {
            outcome.discoveredTrap = trap->id;
            markTileDirty(x, y);
        }
        outcome.mimicDetected = detectDungeonMimicAt(dungeon, x, y,
            rolls.mimic + getSkillBonus(actor.character, SKILL_PERCEPTION));
        outcome.secret = searchRoomSecret(dungeon, actor, x, y, rolls.trap);
        if (outcome.discoveredTrap != TRAP_NONE || outcome.mimicDetected ||
            outcome.secret != SECRET_NOTHING)
            outcome.result = SearchResult::DISCOVERY;
    }

    searchMessage(outcome, actor);
    return outcome;
}

SearchOutcome resolveSearchTile(Entity& actor, int x, int y,
                                SearchRolls rolls)
{
    if (!canSearch(actor)) return SearchOutcome{};
    SearchOutcome outcome = resolveAuthoritativeSearchTile(
        actor, x, y, rolls);
    if (outcome.result != SearchResult::INVALID)
        spendSearchAction(actor);
    if (outcome.discoveredTrap != TRAP_NONE)
        offerDisarmForTile(x, y);
    return outcome;
}

DisableResult resolveAuthoritativeDisableDeviceTile(
    Entity& actor, int x, int y, int naturalRoll)
{
    if (gameState != GAME_DUNGEON || !actor.active ||
        actor.type != ENTITY_PLAYER || !canCharacterAct(actor.character) ||
        !isInsideActiveMap(x, y) ||
        getEntityGridDistanceToTile(actor, x, y) != 1 ||
        dungeon.currentRoom >= dungeon.roomCount ||
        naturalRoll < 1 || naturalRoll > 20)
        return DisableResult::INVALID;
    TrapInstance* trap = getTrapAt(dungeon.rooms[dungeon.currentRoom], x, y);
    if (!trap || !trap->discovered) return DisableResult::INVALID;
    if (!isTrapActive(*trap)) return DisableResult::INACTIVE;
    // PF1e trapfinding: only Rogues in this game's class roster can disable
    // magical traps. This check happens before the roll or action is spent.
    if (isMagicalTrap(*trap) &&
        actor.character.characterClass != CLASS_ROGUE) {
        setSharedGameMessage("Only a Rogue can disable this magical trap.");
        return DisableResult::RESTRICTED;
    }
    const int total = naturalRoll +
        getSkillBonus(actor.character, SKILL_DISABLE_DEVICE) +
        getDisableDeviceToolModifier(actor.character) +
        trapfindingBonus(actor.character);
    if (attemptDisableTrap(*trap, total) == TRAP_DISABLE_SUCCESS) {
        markTileDirty(x, y);
        setSharedGameMessage("You successfully disable the trap.");
        return DisableResult::SUCCESS;
    }
    if (total >= int(getTrapDisableDC(*trap)) - 4) {
        setSharedGameMessage("The mechanism refuses to cooperate.");
        return DisableResult::FAILED;
    }
    setSharedGameMessage("An unfortunate clicking sound suggests that went poorly.");
    const bool triggered = triggerTrapForEntityAt(actor, x, y);
    if (triggered) markTileDirty(x, y);
    return triggered ? DisableResult::TRIGGERED : DisableResult::FAILED;
}

DisableResult resolveDisableDeviceTile(Entity& actor, int x, int y,
                                       int naturalRoll)
{
    if (!canSearch(actor)) return DisableResult::INVALID;
    const DisableResult result = resolveAuthoritativeDisableDeviceTile(
        actor, x, y, naturalRoll);
    if (result == DisableResult::SUCCESS || result == DisableResult::FAILED ||
        result == DisableResult::TRIGGERED)
        spendSearchAction(actor);
    return result;
}

bool beginSearchTargeting()
{
    Entity* actor = getActiveMapPlayer();
    if (!actor || !canSelectSearch(*actor) ||
        (gameState != GAME_DUNGEON && gameState != GAME_FOREST))
        return false;
    targeting = true;
    disableTargeting = false;
    targetMap = gameState;
    targetRoom = gameState == GAME_DUNGEON ? dungeon.currentRoom : NO_ROOM;
    setGameMessage("Select an adjacent tile to search.");
    return true;
}

bool isSearchTargeting()
{
    if (targeting && (gameState != targetMap ||
        (gameState == GAME_DUNGEON && dungeon.currentRoom != targetRoom)))
        targeting = false;
    return targeting;
}

bool beginDisableDeviceTargeting()
{
    Entity* actor = getActiveMapPlayer();
    if (!actor || !canSelectSearch(*actor) || gameState != GAME_DUNGEON)
        return false;
    disableTargeting = true;
    targeting = false;
    targetMap = gameState;
    targetRoom = dungeon.currentRoom;
    setGameMessage("Select a discovered adjacent trap.");
    return true;
}

bool isTileActionTargeting()
{
    if (disableTargeting && (gameState != GAME_DUNGEON ||
        dungeon.currentRoom != targetRoom))
        disableTargeting = false;
    return isSearchTargeting() || disableTargeting;
}

void cancelSearchTargeting()
{
    if (!targeting) return;
    Entity* actor = getActiveMapPlayer();
    if (actor)
        markTileDirty(actor->x + directionOffsets[moveDirection].dx,
                      actor->y + directionOffsets[moveDirection].dy);
    targeting = false;
}

void cancelTileActionTargeting()
{
    Entity* actor = getActiveMapPlayer();
    if (actor && (targeting || disableTargeting))
        markTileDirty(actor->x + directionOffsets[moveDirection].dx,
                      actor->y + directionOffsets[moveDirection].dy);
    targeting = false;
    disableTargeting = false;
}

SearchOutcome confirmSearchTargeting()
{
    SearchOutcome outcome;
    if (!isSearchTargeting()) return outcome;
    Entity* actor = getActiveMapPlayer();
    if (actor) {
        const int x = actor->x + directionOffsets[moveDirection].dx;
        const int y = actor->y + directionOffsets[moveDirection].dy;
        if (isMultiplayerExplorationActive()) {
            const bool requested = isMultiplayerCombatActive()
                ? requestMultiplayerCombatSearch(int8_t(x), int8_t(y))
                : requestMultiplayerExplorationSearch(int8_t(x), int8_t(y));
            if (!requested) {
                setGameMessage("Search request could not be sent.");
                outcome.result = SearchResult::UNAVAILABLE;
                return outcome;
            }
            outcome.result = SearchResult::UNAVAILABLE;
        } else outcome = resolveSearchTile(*actor, x, y,
            SearchRolls{rollDie(20), rollDie(20), rollDie(20)});
    }
    cancelSearchTargeting();
    return outcome;
}

void confirmTileActionTargeting()
{
    if (isSearchTargeting()) {
        confirmSearchTargeting();
        return;
    }
    if (!isTileActionTargeting()) return;
    Entity* actor = getActiveMapPlayer();
    if (actor) {
        const int x = actor->x + directionOffsets[moveDirection].dx;
        const int y = actor->y + directionOffsets[moveDirection].dy;
        if (isMultiplayerExplorationActive()) {
            const bool sent = isMultiplayerCombatActive()
                ? requestMultiplayerCombatDisable(int8_t(x), int8_t(y))
                : requestMultiplayerExplorationDisable(int8_t(x), int8_t(y));
            if (!sent) setGameMessage("Disarm request could not be sent.");
        } else {
            const DisableResult result = resolveDisableDeviceTile(
                *actor, x, y, rollDie(20));
            if (result == DisableResult::INVALID)
                setGameMessage("No discovered active trap is there.");
            else if (result == DisableResult::INACTIVE)
                setGameMessage("That trap is already inactive.");
        }
    }
    cancelTileActionTargeting();
}

void offerDisarmForTile(int x, int y)
{
    if (gameState != GAME_DUNGEON || dungeon.currentRoom >= dungeon.roomCount ||
        x < 0 || y < 0 || x >= ROOM_WIDTH || y >= ROOM_HEIGHT) return;
    offeredX = int8_t(x);
    offeredY = int8_t(y);
    offeredRoom = dungeon.currentRoom;
    openDiscoveredTrapMenu();
}

bool beginOfferedDisarm()
{
    Entity* actor = getActiveMapPlayer();
    if (!actor || offeredRoom != dungeon.currentRoom ||
        getEntityGridDistanceToTile(*actor, offeredX, offeredY) != 1) {
        setGameMessage("The discovered trap is no longer within reach.");
        return false;
    }
    if (!beginDisableDeviceTargeting()) {
        setGameMessage("Disarming requires a separate standard action.");
        return false;
    }
    markTileDirty(actor->x + directionOffsets[moveDirection].dx,
                  actor->y + directionOffsets[moveDirection].dy);
    for (uint8_t direction = 0; direction < 8; ++direction)
        if (actor->x + directionOffsets[direction].dx == offeredX &&
            actor->y + directionOffsets[direction].dy == offeredY) {
            moveDirection = static_cast<Direction>(direction);
            break;
        }
    markTileDirty(offeredX, offeredY);
    return true;
}

bool releaseSearchLootOnFurnitureDestruction(
    DungeonRoom& room, DungeonFurnitureInstance& furniture, int x, int y)
{
    if (furniture.searchEmptied ||
        (furniture.type != FURNITURE_CRATE &&
         furniture.type != FURNITURE_BARREL &&
         furniture.type != FURNITURE_WOODEN_DRAWERS))
        return true;
    // Non-active synthetic rooms (including generation tests) never own map
    // entities. Live destruction always passes through the active room.
    if (gameState != GAME_DUNGEON || dungeon.currentRoom >= MAX_ROOMS ||
        &room != &dungeon.rooms[dungeon.currentRoom]) return true;
    const ItemID item = hiddenSearchItem(room, x, y, &furniture);
    if (item == ITEM_NONE) return true;
    Entity* drop = spawnActiveMapEntity(ENTITY_LOOT, uint8_t(x), uint8_t(y));
    if (!drop) return false;
    drop->loot.generated = true;
    drop->loot.itemCount = 1;
    drop->loot.slots[0].item = makeItemInstance(item);
    drop->loot.slots[0].quantity = 1;
    furniture.searchEmptied = true;
    markCollected(room, x, y);
    return true;
}

#ifdef PFME_NATIVE_CONTROLLER_CONTEXT
#include "context_fields.h"
PFME_CONTEXT_FIELD(targeting);
PFME_CONTEXT_FIELD(disableTargeting);
PFME_CONTEXT_FIELD(targetRoom);
PFME_CONTEXT_FIELD(targetMap);
PFME_CONTEXT_FIELD(offeredX);
PFME_CONTEXT_FIELD(offeredY);
PFME_CONTEXT_FIELD(offeredRoom);
PFME_CONTEXT_FIELD(narrationSequence);
#endif
