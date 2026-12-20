#include "dungeonstone.h"
#include "dungeon/dungeon.h"

namespace {
uint32_t mix(uint32_t hash, uint8_t value)
{
    return (hash ^ value) * 16777619u;
}

uint32_t tileHash(uint32_t seed, uint32_t roomKey, uint8_t x, uint8_t y)
{
    uint32_t value = seed ^ roomKey ^ (uint32_t(x) * 0x9e3779b9u) ^
                     (uint32_t(y) * 0x85ebca6bu);
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}
}

uint32_t dungeonStoneSeed(const Dungeon& world)
{
    uint32_t hash = 2166136261u;
    hash = mix(hash, world.roomCount);
    hash = mix(hash, world.bossRoom);
    hash = mix(hash, world.treasureRoom);
    hash = mix(hash, world.riddleRoom);
    for (uint8_t i = 0; i < world.roomCount && i < MAX_ROOMS; ++i) {
        const DungeonRoom& room = world.rooms[i];
        hash = mix(hash, i);
        hash = mix(hash, static_cast<uint8_t>(room.type));
        hash = mix(hash, static_cast<uint8_t>(room.shape));
        hash = mix(hash, static_cast<uint8_t>(room.encounterTheme));
        hash = mix(hash, static_cast<uint8_t>(room.dungeonX));
        hash = mix(hash, static_cast<uint8_t>(room.dungeonY));
        hash = mix(hash, room.north);
        hash = mix(hash, room.east);
        hash = mix(hash, room.south);
        hash = mix(hash, room.west);
        hash = mix(hash, room.connectionCount);
        for (uint8_t c = 0; c < room.connectionCount &&
             c < MAX_ROOM_CONNECTIONS; ++c) {
            hash = mix(hash, static_cast<uint8_t>(room.connections[c].direction));
            hash = mix(hash, room.connections[c].x);
            hash = mix(hash, room.connections[c].y);
        }
    }
    return hash;
}

uint32_t dungeonStoneRoomKey(const DungeonRoom& room)
{
    uint32_t hash = 2166136261u;
    hash = mix(hash, static_cast<uint8_t>(room.dungeonX));
    hash = mix(hash, static_cast<uint8_t>(room.dungeonY));
    hash = mix(hash, static_cast<uint8_t>(room.type));
    hash = mix(hash, static_cast<uint8_t>(room.shape));
    return hash;
}

uint8_t dungeonFloorStoneVariant(uint32_t seed, uint32_t roomKey,
                                uint8_t x, uint8_t y)
{
    const uint8_t roll = static_cast<uint8_t>(
        tileHash(seed, roomKey, x, y) % 100u);
    if (roll < 55) return 0; // plain
    if (roll < 70) return 1; // cracked
    if (roll < 80) return 2; // worn
    if (roll < 90) return 3; // dirt-stained
    if (roll < 95) return 4; // mossy
    return 5;               // uneven
}

uint8_t dungeonWallStoneVariant(uint32_t seed, uint32_t roomKey,
                               uint8_t x, uint8_t y)
{
    return static_cast<uint8_t>(
        tileHash(seed ^ 0x4b1d2a39u, roomKey, x, y) % 3u);
}

uint8_t dungeonStoneThemeIndex(EncounterTheme dungeonTheme,
                               EncounterTheme roomTheme)
{
    const EncounterTheme theme = dungeonTheme == ENCOUNTER_NONE
        ? roomTheme : dungeonTheme;
    return theme >= ENCOUNTER_GOBLIN && theme <= ENCOUNTER_SPIDER
        ? static_cast<uint8_t>(theme - ENCOUNTER_GOBLIN) : 0;
}
