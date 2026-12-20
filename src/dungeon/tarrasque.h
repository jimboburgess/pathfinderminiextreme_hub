#pragma once

#include <stdint.h>
#include "characters/abilities.h"
#include "characters/items.h"

struct Entity;

// This monster is intentionally absent from every normal encounter pool.
// These helpers operate on an explicitly spawned test encounter only.
int beginTarrasqueTurn(Entity& source);
int mitigateTarrasquePhysicalDamage(const Entity& target,
    DamageType type, int damage);
bool resolveTarrasquePresence(Entity& source, Entity& target,
    uint8_t sourceSlot, int saveRoll);
bool beginTarrasqueRush(Entity& source, int targetDistance);

struct TarrasqueAttackProfile {
    const char* name;
    ItemID weapon;
    uint8_t dice;
    uint8_t sides;
    uint8_t threat;
    uint8_t multiplier;
    uint8_t reach;
};
TarrasqueAttackProfile tarrasqueAttackProfile(uint8_t strike);
