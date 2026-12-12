#ifndef PFME_ABERRATION_ABILITIES_H
#define PFME_ABERRATION_ABILITIES_H

#include "data/entities.h"
#include <cstddef>

enum AberrationEffect : uint8_t {
    ABERRATION_NONE, ABERRATION_RESISTED, ABERRATION_APPLIED,
    ABERRATION_GRABBED_PARALYZED
};

// All rolls are supplied by the authoritative combat caller.
AberrationEffect resolveAberrationContact(Entity& attacker, Entity& target,
    int damagingHit, bool biteAttack, int saveRoll, int grabRoll);
AberrationEffect resolveGibbering(Entity& source, Entity& target,
    uint8_t sourceSlot, int saveRoll);
AberrationEffect resolveEldritchTerror(Entity& source, Entity& target,
    uint8_t sourceSlot, int saveRoll);
int beginEldritchHorrorTurn(Entity& source);
void suppressEldritchHealing(Entity& target, DamageType type, int damage);
Entity* getValidGrabber(Entity& victim);
bool canEscapeAberrationGrab(const Entity& victim);
bool attemptEscapeAberrationGrab(Entity& victim, int total);
void releaseAberrationGrabsFrom(Entity& grabber);
int applyAberrationConstriction(Entity& grabber);
// -1 means unavailable; otherwise the action was spent.
int tryCloakerMoan(Entity& source, Entity* entities, uint8_t count);
// -1 means unavailable. Nonnegative assault results are actual damage.
int tryIntellectMentalAssault(Entity& source, Entity& target,
    int saveRoll, int damageRoll);
// -1 means unavailable, zero resisted, one applied.
int tryIntellectMindControl(Entity& source, Entity& target, int saveRoll);

enum BeholderRay : uint8_t {
    BEHOLDER_FEAR, BEHOLDER_PARALYSIS, BEHOLDER_SLOW,
    BEHOLDER_ENERVATION, BEHOLDER_DISINTEGRATION,
    BEHOLDER_FORCE, BEHOLDER_RAY_COUNT
};
struct BeholderRayResult {
    bool cast = false;
    BeholderRay ray = BEHOLDER_FORCE;
    bool saved = false;
    int damage = 0;
};
BeholderRayResult tryBeholderRay(Entity& source, Entity& target,
    int saveRoll, int damageRoll);
const char* beholderRayName(BeholderRay ray);
void formatBeholderRayMessage(const BeholderRayResult& result,
    char* buffer, size_t size, const char* actorName = "Beholder");
// Central eye state is held in the Beholder's persisted conditions.
void faceBeholderAntimagic(Entity& beholder);
bool isTileInBeholderAntimagic(const Entity& beholder, int x, int y);
bool isEntityInBeholderAntimagic(const Entity& target);
bool isCharacterInBeholderAntimagic(const Character& character);
int getEffectiveWeaponDamageBonus(const Character& attacker,
    const ItemInstance& weapon);
int getEffectiveWeaponAttackBonus(const Character& attacker,
    const ItemInstance& weapon);
bool isAbolethImage(const Entity& entity);
// Negative means unavailable, zero a successful save, one domination applied.
int tryAbolethDomination(Entity& source, Entity& target, int saveRoll);
// Returns the number of images created (zero if unavailable).
int tryAbolethIllusions(Entity& source);
void ageAbolethIllusions(Entity& source);
void clearAbolethIllusions(Entity& source);
void pruneAbolethIllusions();
// Resolves exactly one controlled turn and grants encounter immunity.
bool resolveAbolethDominatedTurn(Entity& victim);
// Negative means unavailable; zero failed check; positive images dismissed.
int attemptDismissAbolethIllusions(Entity& actor, int willRoll);
int tryMoutherAcidSpit(Entity& source, Entity& target, int attackRoll,
    int damageRoll);
bool tryMoutherGround(Entity& source);

#endif
