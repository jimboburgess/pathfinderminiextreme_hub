#include "hydra.h"
#include "data/entities.h"
#include "characters/characters.h"
#include "characters/conditions.h"

uint16_t hydraHeadMaxHP(const Entity& hydra)
{
    const int hp = hydra.character.health.maxHP / 10;
    return static_cast<uint16_t>(hp > 0 ? hp : 1);
}

void initializeHydraHeads(Entity& hydra)
{
    if (hydra.monsterID != MONSTER_HYDRA) return;
    hydra.hydra = HydraState{};
    for (uint8_t i = 0; i < 5; ++i) {
        hydra.hydra.heads[i].hp = hydraHeadMaxHP(hydra);
        hydra.hydra.heads[i].state = 0;
    }
}

uint8_t hydraLivingHeads(const Entity& hydra)
{
    if (hydra.monsterID != MONSTER_HYDRA) return 0;
    uint8_t count = 0;
    for (const HydraHead& head : hydra.hydra.heads)
        if (head.state == 0 && head.hp > 0) ++count;
    return count;
}

int firstLivingHydraHead(const Entity& hydra)
{
    if (hydra.monsterID != MONSTER_HYDRA) return -1;
    for (int i = 0; i < 10; ++i)
        if (hydra.hydra.heads[i].state == 0 && hydra.hydra.heads[i].hp)
            return i;
    return -1;
}

int firstHydraStump(const Entity& hydra)
{
    if (hydra.monsterID != MONSTER_HYDRA) return -1;
    for (int i = 0; i < 10; ++i)
        if (hydra.hydra.heads[i].state == 1 || hydra.hydra.heads[i].state == 2)
            return i;
    return -1;
}

bool hydraDefeatedByHeads(const Entity& hydra)
{
    if (hydra.monsterID != MONSTER_HYDRA || hydraLivingHeads(hydra)) return false;
    return firstHydraStump(hydra) < 0;
}

HydraHeadHit damageHydraHead(Entity& hydra, uint8_t headIndex, int damage)
{
    HydraHeadHit result{};
    if (hydra.monsterID != MONSTER_HYDRA || !hydra.active ||
        hydra.character.state != STATE_ALIVE ||
        hydra.character.health.currentHP <= 0 || headIndex >= 10 ||
        damage <= 0) return result;
    HydraHead& head = hydra.hydra.heads[headIndex];
    if (head.state != 0 || head.hp == 0) return result;
    result.valid = true;
    if (damage >= head.hp) {
        head.hp = 0;
        head.state = 2;
        result.severed = true;
    } else head.hp -= static_cast<uint16_t>(damage);
    result.livingHeads = hydraLivingHeads(hydra);
    result.defeated = hydraDefeatedByHeads(hydra);
    return result;
}

bool cauterizeHydraStump(Entity& hydra, uint8_t headIndex,
                         DamageType type, int damage)
{
    if (hydra.monsterID != MONSTER_HYDRA || !hydra.active ||
        hydra.character.state != STATE_ALIVE || headIndex >= 10 ||
        damage <= 0 || (type != DAMAGE_FIRE && type != DAMAGE_ACID))
        return false;
    HydraHead& head = hydra.hydra.heads[headIndex];
    if (head.state != 1 && head.state != 2) return false;
    head.state = 255;
    return true;
}

void suppressHydraHealing(Entity& hydra, DamageType type, int damage)
{
    if (hydra.monsterID == MONSTER_HYDRA && hydra.active &&
        hydra.character.state == STATE_ALIVE && damage > 0 &&
        (type == DAMAGE_FIRE || type == DAMAGE_ACID))
        addCondition(hydra.character, CONDITION_VAMPIRE_HEAL_SUPPRESSED,0,0);
}

HydraTurnResult beginHydraTurn(Entity& hydra)
{
    HydraTurnResult result{};
    if (hydra.monsterID != MONSTER_HYDRA || !hydra.active ||
        hydra.character.state != STATE_ALIVE ||
        hydra.character.health.currentHP <= 0) return result;
    result.healingSuppressed = removeCondition(hydra.character,
        CONDITION_VAMPIRE_HEAL_SUPPRESSED);
    if (!result.healingSuppressed)
        result.healing = healCharacter(hydra.character,5);
    for (HydraHead& head : hydra.hydra.heads) {
        if (head.state == 2) head.state = 1;
        else if (head.state == 1) {
            head.state = 0;
            head.hp = hydraHeadMaxHP(hydra);
            ++result.newHeads;
            for (HydraHead& spare : hydra.hydra.heads)
                if (spare.state == 254) {
                    spare.state = 0;
                    spare.hp = hydraHeadMaxHP(hydra);
                    ++result.newHeads;
                    break;
                }
        }
    }
    return result;
}

void packHydraHeads(const Entity& hydra, uint8_t packed[9])
{
    for (uint8_t i = 0; i < 9; ++i) packed[i] = 0;
    if (hydra.monsterID != MONSTER_HYDRA) return;
    for (uint8_t i = 0; i < 10; ++i) {
        const HydraHead& head = hydra.hydra.heads[i];
        const uint8_t status = head.state == 0 ? 0 :
            head.state == 2 ? 1 : head.state == 1 ? 2 :
            head.state == 255 ? 3 : 0;
        const uint8_t value = head.state == 254 ? 0 :
            static_cast<uint8_t>((head.hp > 31 ? 31 : head.hp) |
                (status << 5));
        for (uint8_t bit = 0; bit < 7; ++bit)
            if (value & (1u << bit))
                packed[(i * 7 + bit) / 8] |=
                    1u << ((i * 7 + bit) % 8);
    }
}

void unpackHydraHeads(Entity& hydra, const uint8_t packed[9])
{
    if (hydra.monsterID != MONSTER_HYDRA) return;
    for (uint8_t i = 0; i < 10; ++i) {
        uint8_t value = 0;
        for (uint8_t bit = 0; bit < 7; ++bit)
            if (packed[(i * 7 + bit) / 8] &
                (1u << ((i * 7 + bit) % 8)))
                value |= 1u << bit;
        HydraHead& head = hydra.hydra.heads[i];
        head.hp = value & 31;
        const uint8_t status = value >> 5;
        head.state = value == 0 ? 254 : status == 0 ? 0 :
            status == 1 ? 2 : status == 2 ? 1 : 255;
    }
}
