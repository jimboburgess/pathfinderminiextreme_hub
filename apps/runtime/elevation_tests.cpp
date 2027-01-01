#include "dungeon/dungeon.h"
#include "dungeon/elevation.h"
#include "dungeon/roomgen.h"
#include <cstddef>
#include <cstdio>
#include <cstdlib>

static void check(bool value, const char* message) {
    if (!value) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

int main() {
    static_assert(sizeof(RoomMap::elevation) == ROOM_WIDTH * ROOM_HEIGHT,
                  "Elevation must use one byte per tile");
    RoomMap map{};
    ElevationTile tile;
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x) {
            check(getTileElevation(map, x, y, tile) && tile.level == 0 &&
                  tile.transition == ELEVATION_FLAT, "flat default");
        }
    for (uint8_t level = 0; level <= 4; ++level) {
        check(setTileElevation(map, level, 2, level), "set valid height");
        uint8_t feet = 255;
        check(getTileElevationFeet(map, level, 2, feet) && feet == level * 5,
              "all five heights");
    }
    const ElevationTransition kinds[] = {ELEVATION_STAIRS, ELEVATION_GENTLE_SLOPE,
        ELEVATION_STEEP_SLOPE, ELEVATION_VERTICAL_FACE};
    const Direction directions[] = {DIR_NORTH, DIR_EAST, DIR_SOUTH, DIR_WEST};
    for (int i = 0; i < 4; ++i) {
        check(setTileElevation(map, 5+i, 2, 4, kinds[i], directions[i]), "set transition");
        check(getTileElevation(map, 5+i, 2, tile) && tile.level == 4 &&
              tile.transition == kinds[i] && tile.uphill == directions[i],
              "transition and direction round trip");
    }
    clearRoomElevation(map);
    check(setTileElevation(map, 4, 4, 0, ELEVATION_STAIRS, DIR_EAST), "low stair");
    check(setTileElevation(map, 5, 4, 4), "high platform");
    ElevationTransition transition;
    ElevationMovement movement;
    int8_t difference;
    uint8_t drop;
    bool boundary;
    check(getElevationTransition(map, 4, 4, 5, 4, transition) &&
          transition == ELEVATION_STAIRS, "single stair spans 20 feet");
    check(getElevationDifferenceFeet(map, 4, 4, 5, 4, difference) && difference == 20,
          "uphill height difference");
    check(getElevationDifferenceFeet(map, 5, 4, 9, 9, difference) && difference == -20,
          "height comparison across room");
    check(getElevationMovement(map, 4, 4, 5, 4, movement) &&
          movement == ELEVATION_UPHILL, "uphill movement");
    check(getElevationMovement(map, 5, 4, 4, 4, movement) &&
          movement == ELEVATION_DOWNHILL, "downhill movement");
    check(getPotentialDropFeet(map, 5, 4, 4, 4, drop) && drop == 20,
          "20-foot potential drop");
    check(crossesElevationBoundary(map, 4, 4, 5, 4, boundary) && boundary,
          "elevation boundary");
    check(getElevationTransition(map, 5, 4, 6, 4, transition) &&
          transition == ELEVATION_VERTICAL_FACE, "unmarked ledge is vertical");
    check(setTileElevation(map, 8, 8, 1, ELEVATION_STEEP_SLOPE, DIR_NORTH) &&
          setTileElevation(map, 8, 7, 2, ELEVATION_STEEP_SLOPE, DIR_NORTH) &&
          setTileElevation(map, 8, 6, 3, ELEVATION_STEEP_SLOPE, DIR_NORTH) &&
          setTileElevation(map, 9, 7, 2, ELEVATION_STEEP_SLOPE, DIR_NORTH),
          "continuous slope setup");
    bool continuous;
    check(isContinuousSlope(map, 8, 8, 8, 7, continuous) && continuous &&
          isContinuousSlope(map, 8, 7, 8, 6, continuous) && continuous,
          "continuous multi-tile slope");
    check(getElevationMovement(map, 8, 7, 9, 7, movement) &&
          movement == ELEVATION_LATERAL, "lateral slope movement");
    check(getElevationTransition(map, 8, 7, 9, 7, transition) &&
          transition == ELEVATION_STEEP_SLOPE, "lateral slope type");
    check(getElevationTransition(map, 8, 7, 8, 6, transition) &&
          transition == ELEVATION_STEEP_SLOPE, "steep slope edge");
    check(setTileElevation(map, 1, 1, 0, ELEVATION_GENTLE_SLOPE, DIR_EAST) &&
          setTileElevation(map, 2, 1, 1, ELEVATION_GENTLE_SLOPE, DIR_EAST) &&
          getElevationTransition(map, 1, 1, 2, 1, transition) &&
          transition == ELEVATION_GENTLE_SLOPE, "gentle slope edge");
    check(!setTileElevation(map, -1, 1, 1) && !setTileElevation(map, 1, 1, 5) &&
          !setTileElevation(map, 1, 1, 1, ELEVATION_FLAT, DIR_EAST) &&
          !setTileElevation(map, 1, 1, 1, ELEVATION_STAIRS, DIR_NORTHEAST),
          "invalid writes rejected");
    check(!getTileElevation(map, ROOM_WIDTH, 0, tile) &&
          !getElevationMovement(map, 1, 1, 3, 1, movement), "invalid edge rejected");
    map.elevation[0][0] = 7;
    check(!getTileElevation(map, 0, 0, tile), "malformed metadata rejected");
    clearRoomElevation(map);
    check(getTileElevation(map, 0, 0, tile) && tile.level == 0,
          "clear resets invalid metadata");

    DungeonRoom room{};
    room.type = ROOM_EMPTY;
    room.shape = SHAPE_SQUARE;
    check(setTileElevation(room.map, 2, 2, 4), "room setup");
    generateRoom(room, 1);
    check(getTileElevation(room.map, 2, 2, tile) && tile.level == 0,
          "room generation resets height");
    static Dungeon run;
    check(setTileElevation(run.rooms[0].map, 2, 2, 4), "run setup");
    resetDungeonRun(run);
    check(getTileElevation(run.rooms[0].map, 2, 2, tile) && tile.level == 0,
          "dungeon reset clears height");
    const size_t oldMapBytes = sizeof(TileType) * ROOM_WIDTH * ROOM_HEIGHT;
    const size_t mapOffset = offsetof(DungeonRoom, map);
    const size_t trapAlignment = alignof(TrapInstance);
    const size_t oldTrapOffset = (mapOffset + oldMapBytes + trapAlignment - 1) &
                                 ~(trapAlignment - 1);
    const size_t roomGrowth = offsetof(DungeonRoom, traps) - oldTrapOffset;
    std::printf("Elevation foundations passed; raw=%zu bytes/room, aligned=%zu bytes/room, max dungeon=%zu bytes\n",
                sizeof(RoomMap::elevation), roomGrowth, roomGrowth * MAX_ROOMS);
}
