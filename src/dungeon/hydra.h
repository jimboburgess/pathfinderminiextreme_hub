#pragma once
#include <stdint.h>
#include "characters/abilities.h"
struct Entity;

struct HydraHeadHit {
    bool valid = false;
    bool severed = false;
    uint8_t livingHeads = 0;
    bool defeated = false;
};
struct HydraTurnResult {
    uint8_t newHeads = 0;
    int healing = 0;
    bool healingSuppressed = false;
};
void initializeHydraHeads(Entity& hydra);
uint8_t hydraLivingHeads(const Entity& hydra);
uint16_t hydraHeadMaxHP(const Entity& hydra);
int firstLivingHydraHead(const Entity& hydra);
int firstHydraStump(const Entity& hydra);
bool hydraDefeatedByHeads(const Entity& hydra);
HydraHeadHit damageHydraHead(Entity& hydra, uint8_t headIndex, int damage);
bool cauterizeHydraStump(Entity& hydra, uint8_t headIndex,
                         DamageType type, int damage);
void suppressHydraHealing(Entity& hydra, DamageType type, int damage);
HydraTurnResult beginHydraTurn(Entity& hydra);
void packHydraHeads(const Entity& hydra, uint8_t packed[9]);
void unpackHydraHeads(Entity& hydra, const uint8_t packed[9]);
