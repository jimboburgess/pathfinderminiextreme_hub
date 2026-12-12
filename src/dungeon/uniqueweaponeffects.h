#ifndef PFME_UNIQUE_WEAPON_EFFECTS_H
#define PFME_UNIQUE_WEAPON_EFFECTS_H

#include <stddef.h>
#include "characters/items.h"

struct Character;

struct UniqueWeaponHitResult {
    ItemID weaponID = ITEM_NONE;
    int bonusDamage = 0;
    bool poisonApplied = false;
    bool poisonResisted = false;
};

// Called once after a successful weapon hit. Bonus dice are added after
// physical critical multiplication; venom uses the existing Fortitude save.
UniqueWeaponHitResult resolveUniqueWeaponHit(const ItemInstance& weapon,
    Character& target, bool confirmedCritical);
void formatUniqueWeaponHit(const UniqueWeaponHitResult& result,
    char* buffer, size_t size);
bool hasActiveMagicalBuff(const Character& character);

#endif
