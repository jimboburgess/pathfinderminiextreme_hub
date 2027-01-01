#include "dungeon/secrets.h"
#include <Arduino.h>
#include "data/dice.h"
#include "data/entities.h"
#include "data/entityspawn.h"
#include "dungeon/dungeontopology.h"
#include "dungeon/elevationgen.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeongraph.h"
#include "dungeon/loot.h"
#include "dungeon/roomgen.h"
#include "graphics/display.h"
#include "graphics/messagelog.h"
#include "map/dungeontools.h"
#include "map/activemap.h"
#include "multiplayer/multiplayer_activity.h"

namespace {
constexpr Direction directions[] = {DIR_NORTH, DIR_EAST, DIR_SOUTH, DIR_WEST};
constexpr int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
constexpr int cells = ROOM_HEIGHT * ROOM_WIDTH;
enum CacheType { Treasure, Armory, Library, Shrine, Lair, Smugglers,
                 Crypt, Alchemy, Well, Empty };
struct Contents { uint8_t weight; ItemID item; };
constexpr Contents contents[] = {
    {17, ITEM_NONE}, {11, ITEM_LONGSWORD}, {10, ITEM_SCROLL_MAGIC_MISSILE},
    {9, ITEM_INCENSE}, {10, ITEM_RATIONS}, {12, ITEM_ROPE}, {10, ITEM_CANDLE},
    {9, ITEM_POTION_CURE_LIGHT_WOUNDS}, {8, ITEM_EMPTY_GLASS_FLASK}, {4, ITEM_NONE}
};

uint32_t next(uint32_t& seed)
{
    seed = seed * 1664525u + 1013904223u;
    return seed ^ (seed >> 13);
}

uint8_t& neighbor(DungeonRoom& room, int d)
{
    switch (d) {
        case 0: return room.north;
        case 1: return room.east;
        case 2: return room.south;
        default: return room.west;
    }
}

int directionFor(int x, int y)
{
    return y == 0 ? 0 : x == ROOM_WIDTH - 1 ? 1 :
           y == ROOM_HEIGHT - 1 ? 2 : x == 0 ? 3 : -1;
}

bool nearEntrance(const DungeonRoom& room, int x, int y)
{
    for (int i = 0; i < room.connectionCount; ++i) {
        const auto& door = room.connections[i];
        if (abs(x - door.x) + abs(y - door.y) <= 2) return true;
    }
    return false;
}

bool eligible(const DungeonRoom& room)
{
    return room.puzzleType == PUZZLE_NONE &&
        (room.type == ROOM_COMBAT || room.type == ROOM_AMBUSH || room.type == ROOM_EMPTY);
}

uint8_t chooseContents(EncounterTheme theme, uint32_t value)
{
    if ((value & 3) == 0) {
        if (theme == ENCOUNTER_GOBLIN) return Smugglers;
        if (theme == ENCOUNTER_UNDEAD) return Crypt;
        if (theme == ENCOUNTER_ABERRATION) return Alchemy;
        if (theme == ENCOUNTER_SPIDER) return Well;
    }
    uint8_t roll = value % 100;
    for (uint8_t i = 0; i < sizeof(contents) / sizeof(contents[0]); ++i) {
        if (roll < contents[i].weight) return i;
        roll -= contents[i].weight;
    }
    return Empty;
}

bool planBranch(Dungeon& world, uint32_t& seed)
{
    const unsigned start = next(seed) % world.roomCount;
    for (unsigned i = 0; i < world.roomCount; ++i) {
        DungeonRoom& room = world.rooms[(start + i) % world.roomCount];
        if (!eligible(room) || room.secret.kind != SECRET_NONE) continue;
        int best = -1, bestScore = -1000;
        const unsigned offset = next(seed) % cells;
        for (unsigned j = 0; j < cells; ++j) {
            const int tile = (offset + j) % cells, x = tile % ROOM_WIDTH, y = tile / ROOM_WIDTH;
            const int d = directionFor(x, y);
            if (d < 0 || !isValidRoomConnection(directions[d], x, y) ||
                neighbor(room, d) != NO_ROOM || room.map.tiles[y][x] != TILE_WALL ||
                findRoomAtGraphCoordinate(world, room.dungeonX + dx[d],
                                          room.dungeonY + dy[d]) >= 0) continue;
            const int tx = x - dx[d], ty = y - dy[d];
            if (!isDungeonFloorTerrain(room.map.tiles[ty][tx]) ||
                isTerrainGap(room, tx, ty) || nearEntrance(room, tx, ty)) continue;
            bool conflict = false;
            for (uint8_t k = 0; k < world.roomCount; ++k) {
                const auto& other = world.rooms[k];
                if (other.secret.kind != SECRET_BRANCH) continue;
                const int od = directionFor(other.secret.tile % ROOM_WIDTH,
                                            other.secret.tile / ROOM_WIDTH);
                if (od >= 0 && other.dungeonX + dx[od] == room.dungeonX + dx[d] &&
                    other.dungeonY + dy[od] == room.dungeonY + dy[d]) conflict = true;
            }
            if (conflict) continue;
            ElevationTile grade;
            getTileElevation(room.map, tx, ty, grade);
            const int score = grade.level;
            if (score > bestScore) { bestScore = score; best = tile; }
        }
        if (best < 0) continue;
        room.secret.kind = SECRET_BRANCH;
        room.secret.tile = static_cast<uint8_t>(best);
        room.secret.profile = chooseContents(world.encounterTheme, next(seed)) |
                              ((next(seed) % 4) << 4) | ((next(seed) % 3) << 6);
        return true;
    }
    return false;
}

bool openBranch(Dungeon& world, DungeonRoom& room)
{
    auto& secret = room.secret;
    if (world.roomCount >= MAX_ROOMS || room.connectionCount >= MAX_ROOM_CONNECTIONS)
        return false;
    const int x = secret.tile % ROOM_WIDTH, y = secret.tile / ROOM_WIDTH;
    const int d = directionFor(x, y);
    if (d < 0 || neighbor(room, d) != NO_ROOM) return false;
    const uint8_t id = world.roomCount;
    auto& branch = world.rooms[id];
    branch = DungeonRoom{};
    const int reverse = (d + 2) % 4;
    const uint8_t type = secret.profile & 15;
    branch.dungeonX = room.dungeonX + dx[d];
    branch.dungeonY = room.dungeonY + dy[d];
    branch.type = type == Lair ? ROOM_COMBAT :
                  type == Empty || type == Well ? ROOM_EMPTY : ROOM_TREASURE;
    branch.encounterTheme = world.encounterTheme;
    branch.shape = SHAPE_SMALL_RECTANGLE;
    const int ex = reverse == 1 ? ROOM_WIDTH - 1 : reverse == 3 ? 0 : x;
    const int ey = reverse == 2 ? ROOM_HEIGHT - 1 : reverse == 0 ? 0 : y;
    if (!addRoomConnection(branch, directions[reverse], ex, ey)) return false;
    neighbor(branch, reverse) = world.currentRoom;
    generateRoom(branch, world.encounterLevel);
    generateRoomElevation(branch, 0xab3321u + secret.tile * 131u + secret.profile);
    if (type != Empty && type != Lair && type != Treasure) {
        for (int yy = 2; yy < ROOM_HEIGHT - 2 && branch.secret.kind == SECRET_NONE; ++yy)
            for (int xx = 2; xx < ROOM_WIDTH - 2; ++xx) {
                if (branch.map.tiles[yy][xx] != TILE_FLOOR ||
                    nearEntrance(branch, xx, yy) || isTerrainGap(branch, xx, yy)) continue;
                branch.secret.tile = uint8_t(yy * ROOM_WIDTH + xx);
                branch.secret.kind = type == Well ? SECRET_POOL : SECRET_CACHE;
                branch.secret.state = type == Well ? SECRET_REVEALED : SECRET_HIDDEN;
                branch.secret.profile = type;
                break;
            }
    }
    if (!validateRoomConnectivity(branch, false) ||
        !addRoomConnection(room, directions[d], x, y)) return false;
    ++world.roomCount;
    neighbor(room, d) = id;
    secret.destination = id;
    secret.state = SECRET_OPEN;
    room.map.tiles[y][x] = TILE_DOOR;
    markTileDirty(x, y);
    playAbilityImpactFlash(IMPACT_BUFF, DAMAGE_NONE, x, y);
    ElevationTile landing;
    if (getTileElevation(room.map, x - dx[d], y - dy[d], landing))
        setTileElevation(room.map, x, y, landing.level, landing.transition, landing.uphill);
    return true;
}
}

void populateDungeonSecrets(Dungeon& world, uint32_t seed)
{
    const auto roll = next(seed);
    // In the 10,000-dungeon H10 sample, the room cap and usable wall
    // geometry permit branches in about three quarters of proposals.
    constexpr unsigned chanceWithSpace = (SECRET_DUNGEON_CHANCE * 4 + 2) / 3;
    if (world.roomCount < MAX_ROOMS && roll % 100 < chanceWithSpace) {
        if (planBranch(world, seed) && world.roomCount + 1 < MAX_ROOMS &&
            (roll >> 16) % 100 < SECOND_SECRET_CHANCE) planBranch(world, seed);
    }
    for (uint8_t i = 1; i < world.roomCount; ++i) {
        auto& room = world.rooms[i];
        if (!eligible(room)) continue;
        const auto value = next(seed);
        if (room.secret.kind == SECRET_NONE &&
            value % 100 < SECRET_CACHE_CHANCE + SECRET_SURPRISE_CHANCE) {
            for (int j = 0; j < cells; ++j) {
                const int tile = ((value >> 8) + j) % cells;
                const int x = tile % ROOM_WIDTH, y = tile / ROOM_WIDTH;
                if (!isDungeonFloorTerrain(room.map.tiles[y][x]) ||
                    isTerrainGap(room, x, y) || nearEntrance(room, x, y)) continue;
                room.secret.tile = tile;
                room.secret.kind = value % 100 < SECRET_CACHE_CHANCE ? SECRET_CACHE : SECRET_SURPRISE;
                room.secret.profile = chooseContents(world.encounterTheme, next(seed)) |
                                      ((next(seed) % 3) << 4);
                if (room.secret.kind == SECRET_SURPRISE &&
                    (room.secret.profile & 15) == Well)
                    room.secret.kind = SECRET_POOL;
                break;
            }
        }
        if ((value >> 16) % 100 < SECRET_PIT_CHANCE)
            placeEnvironmentalPit(room, world.encounterLevel, next(seed));
    }
}

uint8_t secretDiscoveryDC(const RoomSecret& secret)
{ return 10 + ((secret.profile >> 4) & 3) * 5; }

SecretObservation searchRoomSecret(Dungeon& world, Entity& actor,
                                  int x, int y, int roll, bool automatic)
{
    if (world.currentRoom >= world.roomCount || !actor.active ||
        actor.type != ENTITY_PLAYER || !canCharacterAct(actor.character))
        return SECRET_NOTHING;
    auto& room = world.rooms[world.currentRoom];
    auto& secret = room.secret;
    if (secret.kind == SECRET_NONE || secret.tile >= cells ||
        x != secret.tile % ROOM_WIDTH || y != secret.tile / ROOM_WIDTH ||
        getEntityGridDistanceToTile(actor, x, y) != 1 ||
        secret.state == SECRET_OPEN) return SECRET_NOTHING;
    const uint16_t now = static_cast<uint16_t>(millis() / 1000);
    if (automatic) {
        if (secret.approached || secret.state != SECRET_HIDDEN) return SECRET_NOTHING;
        secret.approached = true;
    } else {
        if (secret.lastSearch && uint16_t(now + 1 - secret.lastSearch) < 3)
            return SECRET_NOTHING;
        secret.lastSearch = now + 1;
    }
    if (secret.state == SECRET_HIDDEN) {
        if (roll + getSkillBonus(actor.character, SKILL_PERCEPTION) <
            secretDiscoveryDC(secret)) return SECRET_NOTHING;
        secret.state = SECRET_REVEALED;
        markTileDirty(x, y);
        playAbilityImpactFlash(IMPACT_BUFF, DAMAGE_NONE, x, y);
        if (secret.kind == SECRET_POOL) return SECRET_POOL_FOUND;
        if (secret.kind == SECRET_SURPRISE) {
            const uint8_t type = secret.profile & 15;
            if (type == Lair) return SECRET_NEST_FOUND;
            if (type == Crypt || type == Armory) return SECRET_REMAINS_FOUND;
            if (type == Treasure) return SECRET_RUBBLE_FOUND;
        }
        return SECRET_FOUND;
    }
    if (secret.kind == SECRET_BRANCH) {
        const unsigned method = secret.profile >> 6;
        if (method && roll + (method == 1
                ? getAbilityModifier(actor.character, ABILITY_STRENGTH) +
                    getForceOpenToolModifier(actor.character)
                : getSkillBonus(actor.character, SKILL_DISABLE_DEVICE) +
                    getDisableDeviceToolModifier(actor.character)) < 12)
            return SECRET_NEEDS_CHECK;
        return openBranch(world, room) ? SECRET_PASSAGE_OPENED : SECRET_NOTHING;
    }
    if (secret.kind == SECRET_POOL) return SECRET_POOL_NEEDS_POLE;
    const uint8_t type = secret.profile & 15;
    if (secret.kind == SECRET_SURPRISE && type == Treasure &&
        roll + getAbilityModifier(actor.character, ABILITY_STRENGTH) +
            getForceOpenToolModifier(actor.character) < 10)
        return SECRET_NEEDS_CHECK;
    const ItemID item = contents[type].item;
    if (item != ITEM_NONE && !addItem(actor.character, item)) return SECRET_PACK_FULL;
    if (type != Empty) {
        const uint32_t gold = 3 + world.encounterLevel * 2u;
        const uint32_t current = actor.character.inventory.gold;
        actor.character.inventory.gold = UINT32_MAX - current < gold
            ? UINT32_MAX : current + gold;
    }
    secret.state = SECRET_OPEN;
    markTileDirty(x, y);
    return SECRET_CACHE_COLLECTED;
}

bool collectSecretPool(Dungeon& world, Entity& actor, int x, int y)
{
    if (world.currentRoom >= world.roomCount || !hasItem(actor.character, ITEM_FISHING_POLE) ||
        abs(actor.x - x) + abs(actor.y - y) > 3 ||
        !hasLineOfSightFromFootprintAt(actor, actor.x, actor.y, x, y)) return false;
    auto& secret = world.rooms[world.currentRoom].secret;
    if (secret.kind != SECRET_POOL || secret.state != SECRET_REVEALED ||
        secret.tile != y * ROOM_WIDTH + x ||
        !addItem(actor.character, contents[Well].item)) return false;
    secret.state = SECRET_OPEN;
    markTileDirty(x, y);
    return true;
}

const char* secretObservationText(SecretObservation event)
{
    switch (event) {
        case SECRET_FOUND: return "You discover a hidden feature. Search again to open it.";
        case SECRET_PASSAGE_OPENED: return "The concealed passage opens!";
        case SECRET_CACHE_COLLECTED: return "You finish examining the hidden cache.";
        case SECRET_NEEDS_CHECK: return "The mechanism resists. Try tools or a crowbar.";
        case SECRET_PACK_FULL: return "Your pack is full. The cache stays here.";
        case SECRET_POOL_FOUND: return "You find a hidden pool. Something glints below.";
        case SECRET_POOL_NEEDS_POLE: return "A fishing pole could reach the object.";
        case SECRET_REMAINS_FOUND: return "You find an adventurer's forgotten belongings.";
        case SECRET_NEST_FOUND: return "You notice a nest hidden in the shadows.";
        case SECRET_RUBBLE_FOUND: return "Something glints beneath the loose stone.";
        default: return "";
    }
}

void noticeNearbySecret(Dungeon& world, Entity& actor)
{
    if (world.currentRoom >= world.roomCount) return;
    const auto& secret = world.rooms[world.currentRoom].secret;
    if (secret.kind == SECRET_NONE || secret.approached || secret.state != SECRET_HIDDEN ||
        secret.tile >= cells) return;
    const int x = secret.tile % ROOM_WIDTH, y = secret.tile / ROOM_WIDTH;
    if (getEntityGridDistanceToTile(actor, x, y) != 1) return;
    const auto found = searchRoomSecret(world, actor, x, y, rollDie(20), true);
    if (found != SECRET_NOTHING) {
        setSharedGameMessage(secretObservationText(found));
        synchronizeCurrentMultiplayerDungeonRoom();
    } else if (secretDiscoveryDC(secret) <= 15) {
        setGameMessage("You notice a faint draft nearby.");
    }
}
