#ifndef PFME_SUPERNATURAL_UNDEAD_H
#define PFME_SUPERNATURAL_UNDEAD_H

#include "characters/abilities.h"
#include "data/entities.h"

enum UndeadEffectResult : uint8_t {
    UNDEAD_EFFECT_NONE, UNDEAD_EFFECT_RESISTED,
    UNDEAD_EFFECT_APPLIED, UNDEAD_EFFECT_IMMUNE
};

struct VampireBloodDrainResult {
    UndeadEffectResult save = UNDEAD_EFFECT_NONE;
    int damage = 0;
    int healing = 0;
};

// These functions receive the authoritative d20 roll. Only the host calls
// them in live combat; explicit rolls make saving-throw tests reproducible.
UndeadEffectResult resolveUndeadContact(Entity& attacker, Entity& target,
    int damagingHit, int saveRoll);
UndeadEffectResult resolveGhastStench(Entity& ghast, Entity& target,
    uint8_t sourceSlot, int saveRoll);
UndeadEffectResult resolveMummyDespair(Entity& mummy, Entity& target,
    uint8_t sourceSlot, int saveRoll);
bool hasUndeadFearAura(MonsterID id);
int getUndeadContactSaveDC(const Entity& attacker);
VampireBloodDrainResult resolveVampireBloodDrain(Entity& vampire,
    Entity& target, int damagingHit, int saveRoll);
int beginVampireTurn(Entity& vampire);
void suppressVampireFastHealing(Entity& vampire);
int mitigateVampirePhysicalDamage(const Entity& target, DamageType type,
    int damage, bool magicalSource);
int mitigateUndeadBossPhysicalDamage(const Entity& target, DamageType type,
    int damage, bool magicalSource);
int modifySupernaturalUndeadDamage(const Entity& target, DamageType type,
    int damage, bool magicalSource);
int supernaturalAttackTargetAC(const Entity& attacker, const Entity& target,
    int dodgeBonus = 0);
void resetUndeadEncounterImmunities(Entity& entity);
bool hasUndeadSourceSave(const Character& target, ConditionType type,
    uint8_t sourceSlot);
bool advanceSupernaturalConditionsAtTurnStart(Character& character);

#endif
