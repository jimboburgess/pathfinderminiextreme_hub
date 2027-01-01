#ifndef PFME_DUNGEON_ELEVATION_COMBAT_H
#define PFME_DUNGEON_ELEVATION_COMBAT_H

struct Entity;
struct RoomMap;

// Chebyshev distance in 5-foot horizontal and vertical cells, minimized over
// the occupied squares of each footprint. Flat rooms retain their old values.
int getCombatDistanceTiles(const Entity& attacker, const Entity& target);
int getCombatDistanceToTile(const Entity& attacker, int x, int y);
int getElevationAttackModifier(const Entity& attacker, const Entity& target);
bool canCombatMeleeReach(const Entity& attacker, const Entity& target,
                         int reachTiles);

// Called from the existing Bresenham sight trace. The interpolated ray uses
// integer feet and never treats terrain as transparent to walls or doors.
int getCombatEyeHeightFeet(const Entity& entity, int x, int y);
int getTileEyeHeightFeet(int x, int y);
bool elevationBlocksSightAt(const RoomMap& map, int startX, int startY,
                            int endX, int endY, int currentX, int currentY,
                            int step, int totalSteps,
                            int sourceEyeFeet, int targetEyeFeet);

// 0 = no ledge cover, 1 = partial (+4 AC), 2 = total obstruction.
int getElevationLedgeCover(const Entity& attacker, const Entity& target);

#endif
