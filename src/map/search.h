#ifndef PFME_MAP_SEARCH_H
#define PFME_MAP_SEARCH_H

#include <stdint.h>
#include <stddef.h>
#include "characters/items.h"
#include "dungeon/traps.h"
#include "dungeon/secrets.h"
#include "map/searchdescriptions.h"

struct DungeonRoom;
struct DungeonFurnitureInstance;
struct Entity;

constexpr int SEARCH_ITEM_DC = 2;

enum class SearchLootTarget : uint8_t {
    CRATE, BARREL, DRAWERS, RUBBLE, FLOOR, DECORATION
};

enum class SearchContext : uint8_t {
    NEARBY, CRATE, BARREL, DRAWERS, RUBBLE, REMAINS
};

enum class SearchResult : uint8_t {
    INVALID, UNAVAILABLE, MISSED, EMPTY, ALREADY_EMPTIED,
    INVENTORY_FULL, FOUND, DISCOVERY
};

struct SearchRolls {
    int item;
    int trap;
    int mimic;

    constexpr SearchRolls() : item(0), trap(0), mimic(0) {}
    constexpr SearchRolls(int itemRoll, int trapRoll, int mimicRoll)
        : item(itemRoll), trap(trapRoll), mimic(mimicRoll) {}
};

struct SearchOutcome {
    SearchResult result = SearchResult::INVALID;
    ItemID item = ITEM_NONE;
    uint16_t gold = 0;
    TrapID discoveredTrap = TRAP_NONE;
    bool mimicDetected = false;
    SecretObservation secret = SECRET_NOTHING;
    SearchScene scene = SearchScene::UNKNOWN;
    SearchContext context = SearchContext::NEARBY;
    uint32_t cosmeticSeed = 0;
    // Read-only H2 terrain inspection, populated from authoritative room data.
    uint8_t elevationFeet = 0;
    uint8_t elevationTransition = 0;
    uint8_t elevationUphill = 0;
    uint8_t verticalDropFeet = 0;
};

enum class DisableResult : uint8_t {
    INVALID, UNAVAILABLE, RESTRICTED, INACTIVE, FAILED, TRIGGERED, SUCCESS
};

bool searchPerceptionSucceeds(int total, int dc = SEARCH_ITEM_DC);
uint8_t searchLootChance(SearchLootTarget target);
bool searchHasImportantResult(const SearchOutcome& outcome);
void formatSearchOutcomeMessage(const SearchOutcome& outcome,
                                char* buffer, size_t capacity);
void presentLocalSearchObservationAt(int x, int y);
ItemID hiddenSearchItem(const DungeonRoom& room, int x, int y,
                        const DungeonFurnitureInstance* furniture = nullptr);
SearchOutcome resolveSearchTile(Entity& actor, int x, int y,
                                SearchRolls rolls);
// Host-only resolver for validated multiplayer requests. The caller owns
// turn bookkeeping; this function performs the shared discovery transaction.
SearchOutcome resolveAuthoritativeSearchTile(
    Entity& actor, int x, int y, SearchRolls rolls);
inline SearchOutcome resolveSearchTile(Entity& actor, int x, int y, int roll) {
    return resolveSearchTile(actor, x, y, SearchRolls{roll, roll, roll});
}
inline SearchOutcome resolveAuthoritativeSearchTile(
    Entity& actor, int x, int y, int roll) {
    return resolveAuthoritativeSearchTile(
        actor, x, y, SearchRolls{roll, roll, roll});
}

DisableResult resolveDisableDeviceTile(Entity& actor, int x, int y,
                                       int naturalRoll);
DisableResult resolveAuthoritativeDisableDeviceTile(
    Entity& actor, int x, int y, int naturalRoll);

bool beginSearchTargeting();
bool isSearchTargeting();
void cancelSearchTargeting();
SearchOutcome confirmSearchTargeting();
bool beginDisableDeviceTargeting();
bool beginOfferedDisarm();
bool isTileActionTargeting();
void cancelTileActionTargeting();
void confirmTileActionTargeting();
// A successful search offers a separate disarm action. The tile remains
// authoritative; choosing the offer never bypasses validation or action cost.
void offerDisarmForTile(int x, int y);

// Called by the existing furniture destruction path before removing a
// searchable container. False leaves it intact if its hidden drop cannot fit.
bool releaseSearchLootOnFurnitureDestruction(
    DungeonRoom& room, DungeonFurnitureInstance& furniture, int x, int y);

#endif
