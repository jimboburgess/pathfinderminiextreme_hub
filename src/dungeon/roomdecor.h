#ifndef PFME_DUNGEON_ROOM_DECOR_H
#define PFME_DUNGEON_ROOM_DECOR_H

#include <stdint.h>

struct Dungeon;
struct DungeonRoom;

// Harmless visual dressing. Selection depends on the generated graph and room
// geometry, so no extra per-room or multiplayer state is needed.
const uint16_t* ordinaryRoomDecoration(
    const Dungeon& world, const DungeonRoom& room, uint8_t x, uint8_t y);

#endif
