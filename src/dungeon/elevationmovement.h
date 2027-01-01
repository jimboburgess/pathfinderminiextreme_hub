#ifndef PFME_DUNGEON_ELEVATION_MOVEMENT_H
#define PFME_DUNGEON_ELEVATION_MOVEMENT_H

#include <stdint.h>
#include "characters/characters.h"
#include "dungeon/elevation.h"

struct RoomMap;
struct Entity;

// Future rope, anchors, and surface effects can pass a contextual modifier.
int elevationSkillDC(ElevationSurface surface, Skill skill);

struct ElevationStepPlan {
    bool valid = false;
    bool needsCheck = false;
    bool explicitDescent = false;
    bool continuousSlope = false;
    ElevationTransition transition = ELEVATION_FLAT;
    ElevationMovement movement = ELEVATION_LEVEL;
    Skill skill = SKILL_CLIMB;
    uint8_t cost = 1;
    uint8_t dc = 0;
    uint8_t dropFeet = 0;
};

ElevationStepPlan planElevationStep(const RoomMap& map, int fromX, int fromY,
                                    int toX, int toY,
                                    int8_t contextualDCModifier = 0);
ElevationStepPlan planEntityElevationStep(const Entity& actor,
    const RoomMap& map, int fromX, int fromY, int toX, int toY);

enum ElevationCheckResult : uint8_t {
    ELEVATION_CHECK_SUCCESS,
    ELEVATION_CHECK_STOP,
    ELEVATION_CHECK_SLIDE,
    ELEVATION_CHECK_TUMBLE
};
ElevationCheckResult resolveElevationCheck(const ElevationStepPlan& plan,
                                            int total);

uint8_t elevationFallDice(int startFeet, int endFeet);
// Shared damage seam for future forced movement, flight, and collapses.
int resolveElevationFall(Entity& actor, int startFeet, int endFeet);

typedef bool (*ElevationLandingCheck)(void* context, int x, int y);
struct ElevationTumbleResult {
    int8_t x = 0;
    int8_t y = 0;
    uint8_t dropFeet = 0;
    uint8_t steps = 0;
    bool recovered = false;
};
ElevationTumbleResult resolveElevationTumble(
    const RoomMap& map, int startX, int startY, uint8_t maxSteps,
    int recoveryTotal, int recoveryDC,
    ElevationLandingCheck canLand, void* context);

// Shared authoritative movement seam. A blocked check may still slide or
// tumble the actor; callers should publish the resulting position normally.
enum ElevationAttemptResult : uint8_t {
    ELEVATION_ATTEMPT_ALLOWED,
    ELEVATION_ATTEMPT_BLOCKED,
    ELEVATION_ATTEMPT_FORCED_MOVE
};
ElevationAttemptResult attemptElevationMove(Entity& actor,
    const RoomMap& map, int targetX, int targetY, bool inCombat,
    int checkTotal = -32768, int recoveryTotal = -32768);
bool canEntityTraverseElevation(const Entity& actor, const RoomMap& map,
    int fromX, int fromY, int toX, int toY);
bool attemptExplicitElevationDescent(Entity& actor, const RoomMap& map,
    int targetX, int targetY, bool jump, bool inCombat,
    int checkTotal = -32768);
void clearElevationTraversal(const Entity& actor);
void clearAllElevationTraversal();

#endif
