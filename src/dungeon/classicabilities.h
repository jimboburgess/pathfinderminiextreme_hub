#pragma once
#include <stdint.h>

struct Entity;

struct AnkhegSprayResult {
    bool attempted = false;
    bool hit = false;
    bool puddleCreated = false;
    int damage = 0;
};

bool canAnkhegAcidSpray(const Entity& source, const Entity& target);
int rollClassicVariantDamage(const Entity& source, uint8_t baseDice,
                             uint8_t sides);
AnkhegSprayResult tryAnkhegAcidSpray(Entity& source, Entity& target,
                                    int attackRoll, int damageRoll);

struct BasiliskGazeResult {
    bool attempted = false;
    bool resisted = false;
    bool partial = false;
    bool full = false;
};

bool canBasiliskGaze(const Entity& source, const Entity& target);
BasiliskGazeResult tryBasiliskGaze(Entity& source, Entity& target,
                                int saveRoll);

struct PhaseShiftResult {
    bool shifted = false;
    uint8_t fromX = 0, fromY = 0;
    uint8_t toX = 0, toY = 0;
};

// One movement action, at most five tiles, with the destination chosen by
// the authoritative combat host. The spider stays in ordinary initiative.
PhaseShiftResult tryPhaseSpiderShift(Entity& spider, const Entity& target,
                                    uint32_t choiceRoll);

enum BuletteLeapOutcome : uint8_t {
    BULETTE_LEAP_UNAVAILABLE,
    BULETTE_LEAP_LANDED,
    BULETTE_LEAP_CHARGED,
    BULETTE_LEAP_FAILED
};
struct BuletteLeapResult {
    BuletteLeapOutcome outcome = BULETTE_LEAP_UNAVAILABLE;
    uint8_t fromX = 0, fromY = 0;
    uint8_t toX = 0, toY = 0;
};
BuletteLeapResult tryBuletteLeap(Entity& bulette, const Entity& target,
                                int acrobaticsRoll);
int buletteSavageBiteDamage(int rolledTwoD8, int strengthModifier);

struct ManticoreSpikeResult {
    bool attempted = false;
    bool hit = false;
    bool critical = false;
    int damage = 0;
};
uint8_t manticoreSpikesRemaining(const Entity& manticore);
bool canManticoreSpikeTarget(const Entity& manticore, const Entity& target);
// Spend one standard action and reserve up to six spikes before resolving.
uint8_t beginManticoreVolley(Entity& manticore, const Entity& firstTarget);
ManticoreSpikeResult resolveManticoreSpike(Entity& manticore, Entity& target,
    int attackRoll, int confirmationRoll, int damageRoll);

struct BreathTargetResult {
    bool affected = false;
    bool saved = false;
    bool partial = false;
    bool full = false;
    int damage = 0;
};
int selectMonsterBreathDirection(const Entity& source, const Entity* actors,
    uint8_t count);
bool beginMonsterBreath(Entity& source, uint8_t direction);
BreathTargetResult resolveMonsterBreathTarget(const Entity& source,
    Entity& target, uint8_t direction, int saveRoll, int damageRoll);

struct ClassicNaturalAttackProfile {
    const char* name;
    uint8_t dice;
    uint8_t sides;
    bool claws;
};
ClassicNaturalAttackProfile classicNaturalAttackProfile(uint8_t monsterID,
    uint8_t strikeIndex);
int gorgonGoreStrengthBonus(int strengthModifier);
