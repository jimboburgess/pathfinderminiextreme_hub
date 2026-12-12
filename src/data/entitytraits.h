#ifndef PATHFINDERMINIEXTREME_025_ENTITY_TRAITS_H
#define PATHFINDERMINIEXTREME_025_ENTITY_TRAITS_H

#include <stdint.h>
#include "characters/characters.h"

struct Entity;

// Player/NPC level is their effective HD. Monsters use the definition's HD
// plus their stored progression tier, independently of rolled hit points.
uint8_t getEffectiveHitDice(const Entity& entity);

// Monster definitions own their tuned normal AC; player and NPC AC continues
// through the shared character/equipment calculation.
int getEntityArmorClass(const Entity& entity, int dodgeBonus = 0);
int getEntitySavingThrowBonus(const Entity& entity, SaveType saveType);

// One shared visual-perception query for naturally sightless monsters and
// temporary blindness. Map line of sight remains a separate geometry rule.
bool canSee(const Entity& entity);
bool isImmuneToWeb(const Entity& entity);
bool isUndeadCreature(const Entity& entity);
bool isUndead(const Character& character);
bool isUndeadCreatureType(CreatureType creatureType);

#endif // PATHFINDERMINIEXTREME_025_ENTITY_TRAITS_H
