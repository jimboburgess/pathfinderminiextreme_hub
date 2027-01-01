#pragma once
#include <stdint.h>

struct Dungeon;
struct DungeonRoom;
struct Entity;

constexpr uint8_t SECRET_DUNGEON_CHANCE = 35;
constexpr uint8_t SECOND_SECRET_CHANCE = 20;
constexpr uint8_t SECRET_CACHE_CHANCE = 15;
constexpr uint8_t SECRET_PIT_CHANCE = 15;
constexpr uint8_t SECRET_SURPRISE_CHANCE = 10;

enum SecretKind : uint8_t {
    SECRET_NONE, SECRET_BRANCH, SECRET_CACHE, SECRET_SURPRISE, SECRET_POOL
};
enum SecretState : uint8_t { SECRET_HIDDEN, SECRET_REVEALED, SECRET_OPEN };
struct RoomSecret {
    uint8_t tile = 255;
    uint8_t kind = SECRET_NONE;
    uint8_t state = SECRET_HIDDEN;
    uint8_t profile = 0;
    uint8_t destination = 255;
    bool approached = false;
    uint16_t lastSearch = 0;
};
static_assert(sizeof(RoomSecret) == 8, "Keep secret metadata compact");
enum SecretObservation : uint8_t {
    SECRET_NOTHING, SECRET_FOUND, SECRET_PASSAGE_OPENED, SECRET_CACHE_COLLECTED,
    SECRET_NEEDS_CHECK, SECRET_PACK_FULL, SECRET_POOL_FOUND,
    SECRET_POOL_NEEDS_POLE, SECRET_REMAINS_FOUND, SECRET_NEST_FOUND,
    SECRET_RUBBLE_FOUND
};
void populateDungeonSecrets(Dungeon& dungeon, uint32_t seed);
uint8_t secretDiscoveryDC(const RoomSecret& secret);
SecretObservation searchRoomSecret(Dungeon& dungeon, Entity& actor,
                                  int x, int y, int roll, bool automatic = false);
void noticeNearbySecret(Dungeon& dungeon, Entity& actor);
bool collectSecretPool(Dungeon& dungeon, Entity& actor, int x, int y);
const char* secretObservationText(SecretObservation observation);
