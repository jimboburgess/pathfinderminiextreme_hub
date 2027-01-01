#ifndef PFME_DUNGEON_FLIGHT_H
#define PFME_DUNGEON_FLIGHT_H

#include <stdint.h>

struct Entity;
struct RoomMap;

enum MovementCapability : uint8_t {
    MOVEMENT_GROUND = 1,
    MOVEMENT_NATURAL_CLIMB = 2,
    MOVEMENT_NATURAL_FLY = 4,
    MOVEMENT_MAGICAL_FLY = 8
};

uint8_t getMovementCapabilities(const Entity& entity);
bool canNaturallyClimb(const Entity& entity);
bool canNaturallyFly(const Entity& entity);
bool canFly(const Entity& entity);
bool canBeginFlight(const Entity& entity);
void fitFlightToRoom(Entity& entity, const RoomMap& map);
void dropIncapacitatedFlight(Entity& entity);
void initializeNaturalFlight(Entity& entity);
bool isAirborne(const Entity& entity);
uint8_t getFlightAltitudeLevels(const Entity& entity);
int getEffectiveElevationLevel(const Entity& entity, int x, int y);
int getEffectiveElevationFeet(const Entity& entity, int x, int y);

// Returns zero for an invalid step. Target altitude is relative to its floor.
uint8_t planFlightStep(const Entity& entity, const RoomMap& map,
                       int fromX, int fromY, int toX, int toY,
                       uint8_t& targetAltitude);
void finishFlightStep(Entity& entity, const RoomMap& map,
                      int fromX, int fromY, int toX, int toY);
bool changeFlightAltitude(Entity& entity, int deltaLevels, bool inCombat);
bool landFlyingEntity(Entity& entity, bool inCombat);
void settleExpiredFlight(Entity& entity, uint8_t priorAltitude);
void tickMultiplayerFlight(Entity& entity);

#endif
