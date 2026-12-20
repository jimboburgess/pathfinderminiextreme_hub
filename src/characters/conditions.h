//
// Created by james on 7/25/2026.
//

#ifndef PATHFINDERMINIEXTREME_025_CONDITIONS_H
#define PATHFINDERMINIEXTREME_025_CONDITIONS_H

#include <stdint.h>

struct Character;

enum ConditionType
{
    CONDITION_NONE,

    // Combat
    CONDITION_FLAT_FOOTED,
    CONDITION_POISONED,
    CONDITION_SLOWING_VENOM,
    CONDITION_BURNING,
    CONDITION_SLEEPING,
    CONDITION_STUNNED,
    CONDITION_PARALYZED,
    CONDITION_BLINDED,
    CONDITION_CONFUSED,
    CONDITION_FRIGHTENED,
    CONDITION_WEBBED,

    // Buffs
    CONDITION_BLESSED,
    CONDITION_HASTED,
    CONDITION_BLUR,
    CONDITION_MAGE_ARMOR,
    CONDITION_BARKSKIN,
    CONDITION_BUFF_AC,
    CONDITION_BUFF_ATTACK,
    CONDITION_BUFF_SAVE,
    CONDITION_BULLS_STRENGTH,
    CONDITION_CATS_GRACE,
    CONDITION_EAGLES_SPLENDOR,
    CONDITION_OWLS_WISDOM,
    CONDITION_DIVINE_FAVOR,
    CONDITION_SHIELD_OF_FAITH,
    CONDITION_HEROISM,
    CONDITION_BANE,
    CONDITION_ENFEEBLED,
    CONDITION_SLOWED,

    // Long-term
    CONDITION_CURSED,
    CONDITION_DISEASED,

    // Movement
    CONDITION_PRONE,

    // Appended so existing persisted ConditionType values remain stable.
    CONDITION_BATTLE_CRY,

    // Appended for numeric stability. Web now uses the generic grappled state;
    // CONDITION_WEBBED remains reserved for older persisted values.
    CONDITION_GRAPPLED,

    // Appended traversal states keep every existing persisted value stable.
    // A zero-duration pit-bottom condition remains until a successful climb
    // or flight removes it.
    CONDITION_FLYING,
    CONDITION_PIT_BOTTOM,

    // Appended to preserve serialized values for every older condition.
    CONDITION_SHIELD,

    // C2 supernatural undead effects; append to preserve save/network IDs.
    CONDITION_SICKENED,
    CONDITION_LIFE_DRAIN,
    CONDITION_STENCH_RESOLVED,
    CONDITION_DESPAIR_RESOLVED,
    // C3 encounter state lives in existing persisted condition slots.
    CONDITION_VAMPIRE_HEAL_SUPPRESSED,
    CONDITION_VAMPIRE_BLOOD_USED,

    // D1 encounter-limited Darkmantle pulse; stored in existing conditions.
    CONDITION_DARKMANTLE_SHROUD_USED,

    // D2 encounter state. Grab source is the active entity slot + 1.
    CONDITION_ABERRATION_GRABBED,
    CONDITION_GIBBERING_RESOLVED,
    CONDITION_MOUTHER_GROUND_USED,
    CONDITION_CORRODED_MELEE,
    CONDITION_CORRODED_RANGED,
    CONDITION_CORRODED_ARMOR,
    CONDITION_CORRODED_SHIELD,
    CONDITION_CLOAKER_MOAN_USED,
    CONDITION_MENTAL_IMPAIRMENT,
    CONDITION_DEVOURER_ASSAULT_COOLDOWN,
    CONDITION_DEVOURER_CONTROL_USED,
    CONDITION_BEHOLDER_RAY_INDEX,
    // Untimed, server-authored cardinal facing (0=N, 1=E, 2=S, 3=W).
    CONDITION_BEHOLDER_ANTIMAGIC_FACING,
    CONDITION_ABOLETH_DOMINATED,
    CONDITION_ABOLETH_DOMINATION_IMMUNE,
    CONDITION_ABOLETH_DOMINATION_COOLDOWN,
    CONDITION_ABOLETH_ILLUSIONS_USED,
    CONDITION_ABOLETH_IMAGE,
    CONDITION_ELDRITCH_TERROR_RESOLVED,

    // Potion buffs append after existing wire/save identifiers.
    CONDITION_BEARS_ENDURANCE,
    CONDITION_FOXS_CUNNING,
    CONDITION_PROTECTION_FROM_EVIL,
    CONDITION_POTION_INVISIBLE,
    CONDITION_WATER_BREATHING,

    CONDITION_PARTIAL_PETRIFICATION,
    CONDITION_FULL_PETRIFICATION,
    CONDITION_PETRIFICATION_IMMUNE,
    CONDITION_BASILISK_GAZE_COOLDOWN,
    CONDITION_PHASE_SHIFT_COOLDOWN,
    CONDITION_BULETTE_LEAP_COOLDOWN,
    CONDITION_BULETTE_CHARGING,
    CONDITION_MANTICORE_SPIKES,
    CONDITION_MANTICORE_VOLLEY_COOLDOWN,
    CONDITION_DRIDER_WEB_COOLDOWN,
    CONDITION_CHIMERA_BREATH_COOLDOWN,
    CONDITION_GORGON_BREATH_COOLDOWN,
    CONDITION_TARRASQUE_FEAR_RESOLVED,
    CONDITION_TARRASQUE_RUSH_COOLDOWN,
    CONDITION_TARRASQUE_ROARED,

    CONDITION_MAX
};

// Compact aggregate view of all timed condition bonuses.
struct ConditionModifiers
{
    int8_t attackBonus = 0;
    int8_t damageBonus = 0;
    int8_t acBonus = 0;
    int8_t saveBonus = 0;
    int8_t strBonus = 0;
    int8_t dexBonus = 0;
    int8_t conBonus = 0;
    int8_t intBonus = 0;
    int8_t wisBonus = 0;
    int8_t chaBonus = 0;
    int8_t speedBonus = 0;
    uint8_t bonusAttacks = 0;
};

struct Condition
{
    ConditionType type = CONDITION_NONE;
    int value = 0;
    int roundsRemaining = 0;
    ConditionModifiers modifiers{};
};

constexpr uint8_t MAX_CONDITIONS_PER_CHARACTER = 12;
constexpr uint8_t MAX_TIMED_DAMAGE_EFFECTS = 4;
constexpr uint8_t MAX_ENERGY_RESISTANCES = 5;
constexpr uint8_t MAX_ENERGY_PROTECTIONS = 4;

enum PoisonID : uint8_t
{
    POISON_NONE,
    POISON_SLOWING_VENOM
};

struct PoisonAffliction
{
    PoisonID type = POISON_NONE;
    uint8_t stage = 0;
    uint8_t roundsUntilSave = 0;
    uint8_t saveDC = 0;
};

// DamageType deliberately remains owned by abilities.h. Store its compact
// numeric value here to keep the condition layer independent of spell data.
struct TimedDamageEffect
{
    uint8_t damageType = 0;
    uint8_t diceCount = 0;
    uint8_t diceSides = 0;
    uint8_t roundsRemaining = 0;
    uint16_t sourceAbility = 0;
};

struct EnergyResistance
{
    uint8_t damageType = 0;
    int16_t amount = 0;
    uint16_t roundsRemaining = 0;
};

struct EnergyProtection
{
    uint8_t damageType = 0;
    int16_t remainingAbsorption = 0;
    uint16_t roundsRemaining = 0;
};

struct ConditionData
{
    Condition conditions[MAX_CONDITIONS_PER_CHARACTER];
    uint8_t count = 0;
    TimedDamageEffect timedDamage[MAX_TIMED_DAMAGE_EFFECTS];
    uint8_t timedDamageCount = 0;
    EnergyResistance energyResistances[MAX_ENERGY_RESISTANCES];
    uint8_t energyResistanceCount = 0;
    EnergyProtection energyProtections[MAX_ENERGY_PROTECTIONS];
    uint8_t energyProtectionCount = 0;
    PoisonAffliction poison{};
};

// Generic information about effects resolved at the start of one creature's
// turn.  Entity/UI work remains with combat; condition damage and duration
// advancement remain in the condition system.
struct ConditionTurnResult
{
    int damage = 0;
    int poisonDamage = 0;
    ConditionType damageCondition = CONDITION_NONE;
    uint8_t damageType = 0;
    bool poisonExpired = false;
    uint8_t poisonStageAdvanced = 0;
    bool poisonRecovered = false;
    bool actionPrevented = false;
    bool petrificationRecovered = false;
    TimedDamageEffect timedDamage[MAX_TIMED_DAMAGE_EFFECTS];
    uint8_t timedDamageCount = 0;
};

struct PetrificationTurnResult {
    bool wasFull = false;
    bool recovered = false;
    bool actionPrevented = false;
};

// Shared deterministic start-of-turn save and expiration rule. The caller
// grants post-full-petrification immunity after ticking other conditions.
PetrificationTurnResult resolvePetrificationTurn(Character& character,
                                                int saveRoll);

bool hasCondition(const Character& character, ConditionType type);

bool isValidConditionType(ConditionType type);

// Generic condition eligibility hook used by ability resolution. The first
// immunity rule is intentionally narrow: undead cannot be put to sleep.
bool canReceiveCondition(
    const Character& character,
    ConditionType type);

Condition* getCondition(Character& character, ConditionType type);
const Condition* getCondition(const Character& character,
                              ConditionType type);

bool addCondition(Character& character,
                  ConditionType type,
                  int value,
                  int rounds);
bool addCondition(Character& character,
                  ConditionType type,
                  const ConditionModifiers& modifiers,
                  int rounds);

bool removeCondition(Character& character, ConditionType type);
bool curePoison(Character& character);
bool applySlowingVenom(Character& character, uint8_t saveDC);
const PoisonAffliction* getPoisonAffliction(const Character& character);

bool addTimedDamageEffect(Character& character,
                          const TimedDamageEffect& effect);
bool addEnergyResistance(Character& character,
                         uint8_t damageType,
                         int amount,
                         int rounds);
int getEnergyResistance(const Character& character, uint8_t damageType);
bool addEnergyProtection(Character& character,
                         uint8_t damageType,
                         int amount,
                         int rounds);
int getEnergyProtection(const Character& character, uint8_t damageType);
int absorbEnergyProtection(Character& character,
                           uint8_t damageType,
                           int incomingDamage);
int applyEnergyMitigation(Character& character,
                          uint8_t damageType,
                          int incomingDamage);

void clearConditions(Character& character);

// Central reaction hook for condition changes caused by actual damage.
// Zero or negative damage deliberately has no effect.
void updateConditionsAfterDamage(Character& character, int damage);

// Advance positive condition durations once.  Zero-duration conditions
// remain until explicitly removed.
void tickConditions(Character& character);

// Call once when a living creature's combat turn begins.  Resolves generic
// start-of-turn effects, then advances timed conditions exactly once.
ConditionTurnResult processConditionsAtTurnStart(Character& character);

bool canCharacterAct(const Character& character);

int getConditionAttackModifier(const Character& character);
int getConditionDamageModifier(const Character& character);
int getConditionArmorClassModifier(const Character& character);
int getConditionArmorBonus(const Character& character);
int getConditionShieldBonus(const Character& character);
int getConditionNaturalArmorBonus(const Character& character);
int getConditionDeflectionBonus(const Character& character);
int getConditionDodgeArmorClassModifier(const Character& character);
int getConditionSaveModifier(const Character& character);
ConditionModifiers getActiveConditionModifiers(const Character& character);

// Returns player-facing start-of-turn feedback for persistent conditions that
// materially change available actions. Add future condition summaries here.
const char* getActionAffectingConditionMessage(const Character& character);

#endif //PATHFINDERMINIEXTREME_025_CONDITIONS_H
