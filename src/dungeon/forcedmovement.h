#pragma once

#include <stdint.h>

struct Character;
struct Entity;

enum class ForceDirection : uint8_t { Directional, Away, Toward };
enum class ForceStop : uint8_t { Complete, Invalid, Blocked, Occupied, Terrain };

struct ForcedMovement {
    ForceDirection direction = ForceDirection::Directional;
    const Entity* source = nullptr;
    int8_t dx = 0;
    int8_t dy = 0;
    uint8_t tiles = 0;
    // Zero uses an authoritative roll. A supplied value is the raw d20.
    uint8_t acrobaticsRoll = 0;
    uint8_t recoveryRoll = 0;
};

struct ForcedMovementResult {
    ForceStop stop = ForceStop::Invalid;
    uint8_t tiles = 0;
    int8_t elevationChangeFeet = 0;
    uint8_t fallFeet = 0;
    int damage = 0;
    bool tumbled = false;
    bool prone = false;
};

int combatManeuverBonus(const Character& character, int bab, int size = 0);
int combatManeuverDefense(const Character& character, int bab, int size = 0);
int combatManeuverBonus(const Entity& entity);
int combatManeuverDefense(const Entity& entity);
ForcedMovementResult forceMove(Entity& target, const ForcedMovement& movement);
bool canBullRush(const Entity& attacker, const Entity& target);
bool prefersBullRush(const Entity& attacker, const Entity& target);

struct BullRushResult {
    int total = 0;
    int defense = 0;
    bool attempted = false;
    bool succeeded = false;
    ForcedMovementResult movement;
};

BullRushResult resolveBullRush(Entity& attacker, Entity& target, int roll = 0);
