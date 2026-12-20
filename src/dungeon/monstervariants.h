#pragma once

#include "monsters.h"

// Stored per monster instance. Zero is the historical, unmodified definition.
enum MonsterVariant : uint8_t {
    MONSTER_STANDARD = 0,
    MONSTER_VETERAN = 1,
    MONSTER_ELITE = 2,
    MONSTER_LEGENDARY = 3
};

struct MonsterVariantProgression {
    uint8_t minimumLevel;
    uint8_t extraHitDice;
    uint8_t extraBAB;
    uint8_t primaryAbility;
    uint8_t constitution;
    uint8_t savingThrow;
    uint8_t armorClass;
    uint8_t weaponEnhancement;
    uint8_t armorEnhancement;
    uint8_t casterLevels;
    uint8_t magicPoints;
    uint8_t challengeSteps;
};

inline const MonsterVariantProgression& monsterVariantProgression(
    MonsterVariant variant, bool caster)
{
    static constexpr MonsterVariantProgression martial[] = {
        {1,0,0,0,0,0,0,0,0,0,0,0},
        {10,8,7,4,2,3,3,1,1,0,0,6},
        {13,12,11,6,4,5,5,2,2,0,0,10},
        {17,16,15,8,6,7,7,3,3,0,0,14}
    };
    static constexpr MonsterVariantProgression spellcaster[] = {
        {1,0,0,0,0,0,0,0,0,0,0,0},
        {10,6,3,4,2,3,2,1,1,6,18,6},
        {13,10,5,6,4,5,4,2,2,10,30,10},
        {17,14,7,8,6,7,6,3,3,14,42,14}
    };
    const uint8_t index = variant <= MONSTER_LEGENDARY ? variant : 0;
    return caster ? spellcaster[index] : martial[index];
}

inline bool isUndeadVariantMonster(MonsterID id)
{
    switch (id) {
        case MONSTER_SKELETON:
        case MONSTER_SKELETON_ARCHER:
        case MONSTER_ZOMBIE:
        case MONSTER_SKELETAL_WARRIOR:
        case MONSTER_GHOUL:
        case MONSTER_GHAST:
        case MONSTER_WIGHT:
        case MONSTER_MUMMY:
        case MONSTER_WRAITH: return true;
        default: return false;
    }
}

inline bool isAberrationVariantMonster(MonsterID id)
{
    switch (id) {
        case MONSTER_GRAY_OOZE:
        case MONSTER_CHOKER:
        case MONSTER_VIOLET_FUNGUS:
        case MONSTER_DARKMANTLE:
        case MONSTER_GIBBERING_MOUTHER:
        case MONSTER_CARRION_CRAWLER:
        case MONSTER_RUST_MONSTER:
        case MONSTER_OTYUGH:
        case MONSTER_CLOAKER:
        case MONSTER_CHUUL:
        case MONSTER_INTELLECT_DEVOURER: return true;
        default: return false;
    }
}

inline uint8_t classicVariantMinimumLevel(MonsterID id)
{
    switch (id) {
        case MONSTER_MEDIUM_SPIDER:
        case MONSTER_GIANT_SPIDER: return 1;
        case MONSTER_ETTERCAP: return 3;
        case MONSTER_OWLBEAR: return 5;
        case MONSTER_ANKHEG:
        case MONSTER_MIMIC: return 6;
        case MONSTER_BASILISK: return 7;
        case MONSTER_PHASE_SPIDER: return 9;
        case MONSTER_BULETTE: return 10;
        case MONSTER_DRIDER: return 11;
        case MONSTER_MANTICORE: return 12;
        case MONSTER_CHIMERA: return 13;
        case MONSTER_GORGON: return 14;
        default: return 0;
    }
}

inline bool isClassicVariantMonster(MonsterID id)
{
    return classicVariantMinimumLevel(id) != 0;
}

inline MonsterID classicVariantMonsterID(const Monster& monster)
{
    for (uint8_t id = MONSTER_GIANT_SPIDER; id < MONSTER_COUNT; ++id)
        if (isClassicVariantMonster(static_cast<MonsterID>(id)) &&
            &monster == getMonster(static_cast<MonsterID>(id)))
            return static_cast<MonsterID>(id);
    return MONSTER_NONE;
}

inline uint8_t monsterVariantSpecialDCBonus(MonsterVariant variant)
{
    return variant <= MONSTER_LEGENDARY ? variant : 0;
}

inline int monsterVariantPoisonDC(const Monster& monster,
                                 MonsterVariant variant)
{
    return monster.poison.saveDC + monsterVariantSpecialDCBonus(variant);
}

inline MonsterVariantProgression monsterVariantProgressionFor(
    const Monster& monster, MonsterVariant variant)
{
    const MonsterID classicID = classicVariantMonsterID(monster);
    if (classicID != MONSTER_NONE) {
        static constexpr MonsterVariantProgression mobile[] = {
            {1,0,0,0,0,0,0,0,0,0,0,0},
            {10,6,5,4,2,2,2,1,0,0,0,5},
            {13,10,8,6,4,4,4,2,0,0,0,8},
            {17,14,11,8,6,6,6,3,0,0,0,11}
        };
        static constexpr MonsterVariantProgression bruiser[] = {
            {1,0,0,0,0,0,0,0,0,0,0,0},
            {10,8,6,4,2,3,3,1,0,0,0,6},
            {13,12,10,6,4,5,5,2,0,0,0,9},
            {17,16,14,8,6,7,7,3,0,0,0,12}
        };
        const uint8_t index = variant <= MONSTER_LEGENDARY ? variant : 0;
        if (classicID == MONSTER_DRIDER)
            return monsterVariantProgression(variant, true);
        return classicID == MONSTER_OWLBEAR ||
               classicID == MONSTER_ANKHEG ||
               classicID == MONSTER_BULETTE ||
               classicID == MONSTER_CHIMERA ||
               classicID == MONSTER_GORGON ? bruiser[index] : mobile[index];
    }
    if (&monster == getMonster(MONSTER_GRAY_OOZE) ||
        &monster == getMonster(MONSTER_VIOLET_FUNGUS) ||
        &monster == getMonster(MONSTER_CHOKER) ||
        &monster == getMonster(MONSTER_DARKMANTLE) ||
        &monster == getMonster(MONSTER_GIBBERING_MOUTHER) ||
        &monster == getMonster(MONSTER_CARRION_CRAWLER) ||
        &monster == getMonster(MONSTER_RUST_MONSTER) ||
        &monster == getMonster(MONSTER_OTYUGH) ||
        &monster == getMonster(MONSTER_CLOAKER) ||
        &monster == getMonster(MONSTER_CHUUL) ||
        &monster == getMonster(MONSTER_INTELLECT_DEVOURER)) {
        static constexpr MonsterVariantProgression durable[] = {
            {1,0,0,0,0,0,0,0,0,0,0,0},
            {10,8,4,2,0,2,2,0,0,0,0,4},
            {13,12,7,4,0,4,4,0,0,0,0,7},
            {17,16,10,6,0,6,6,0,0,0,0,10}
        };
        static constexpr MonsterVariantProgression mobile[] = {
            {1,0,0,0,0,0,0,0,0,0,0,0},
            {10,6,5,4,2,2,2,1,0,0,0,5},
            {13,10,8,6,4,4,4,2,0,0,0,8},
            {17,14,11,8,6,6,6,3,0,0,0,11}
        };
        static constexpr MonsterVariantProgression bruiser[] = {
            {1,0,0,0,0,0,0,0,0,0,0,0},
            {10,8,6,4,2,3,3,1,0,0,0,6},
            {13,12,10,6,4,5,5,2,0,0,0,9},
            {17,16,14,8,6,7,7,3,0,0,0,12}
        };
        const uint8_t index = variant <= MONSTER_LEGENDARY ? variant : 0;
        return &monster == getMonster(MONSTER_GRAY_OOZE) ||
            &monster == getMonster(MONSTER_VIOLET_FUNGUS)
            ? durable[index]
            : &monster == getMonster(MONSTER_OTYUGH) ||
              &monster == getMonster(MONSTER_CHUUL)
                ? bruiser[index] : mobile[index];
    }
    if (monster.undeadVariantProfile == 0)
        return monsterVariantProgression(variant, monster.casterLevel != 0);
    static constexpr MonsterVariantProgression skeletal[] = {
        {1,0,0,0,0,0,0,0,0,0,0,0},
        {10,6,5,4,0,2,3,1,1,0,0,4},
        {13,10,9,6,0,4,5,2,2,0,0,7},
        {17,14,13,8,0,6,7,3,3,0,0,10}
    };
    static constexpr MonsterVariantProgression archer[] = {
        {1,0,0,0,0,0,0,0,0,0,0,0},
        {10,6,5,4,0,2,2,1,0,0,0,4},
        {13,10,9,6,0,4,4,2,0,0,0,7},
        {17,14,13,8,0,6,6,3,0,0,0,10}
    };
    static constexpr MonsterVariantProgression zombie[] = {
        {1,0,0,0,0,0,0,0,0,0,0,0},
        {10,8,4,4,0,2,2,0,0,0,0,3},
        {13,12,7,6,0,4,3,0,0,0,0,6},
        {17,16,10,8,0,6,4,0,0,0,0,9}
    };
    static constexpr MonsterVariantProgression supernatural[] = {
        {1,0,0,0,0,0,0,0,0,0,0,0},
        {10,6,5,4,0,2,3,0,0,0,0,5},
        {13,10,9,6,0,4,5,0,0,0,0,8},
        {17,14,13,8,0,6,7,0,0,0,0,11}
    };
    static constexpr MonsterVariantProgression durable[] = {
        {1,0,0,0,0,0,0,0,0,0,0,0},
        {10,6,5,4,0,2,3,0,0,0,0,4},
        {13,10,9,6,0,4,5,0,0,0,0,7},
        {17,14,13,8,0,6,7,0,0,0,0,10}
    };
    static constexpr MonsterVariantProgression wraith[] = {
        {1,0,0,0,0,0,0,0,0,0,0,0},
        {10,5,3,4,0,2,2,0,0,0,0,4},
        {13,8,6,6,0,4,4,0,0,0,0,7},
        {17,12,9,8,0,6,6,0,0,0,0,10}
    };
    const uint8_t index = variant <= MONSTER_LEGENDARY ? variant : 0;
    switch (monster.undeadVariantProfile) {
        case 2: return archer[index];
        case 3: return zombie[index];
        case 4: return supernatural[index];
        case 5: return durable[index];
        case 6: return wraith[index];
        default: return skeletal[index];
    }
}

inline bool monsterVariantEligible(MonsterID id, MonsterVariant variant,
                                   uint8_t dungeonLevel)
{
    const Monster* monster = getMonster(id);
    return monster != nullptr &&
        (variant == MONSTER_STANDARD ||
         (variant <= MONSTER_LEGENDARY &&
          (((isGoblinoidMonster(id) || isUndeadVariantMonster(id) ||
             isClassicVariantMonster(id)) && !monster->isBoss) ||
            isAberrationVariantMonster(id)) &&
          (!isClassicVariantMonster(id) ||
           dungeonLevel >= classicVariantMinimumLevel(id)) &&
          dungeonLevel >= monsterVariantProgressionFor(*monster,
              variant).minimumLevel));
}

inline ChallengeRating getMonsterVariantCR(const Monster& monster,
                                           MonsterVariant variant)
{
    const unsigned index = static_cast<unsigned>(monster.challengeRating) +
        monsterVariantProgressionFor(monster, variant).challengeSteps;
    return static_cast<ChallengeRating>(index < CR_COUNT ? index : CR_TWENTY);
}

inline uint8_t getMonsterVariantHitDice(const Monster& monster,
                                        MonsterVariant variant)
{
    const unsigned count = monster.hitDice +
        monsterVariantProgressionFor(monster, variant).extraHitDice;
    return static_cast<uint8_t>(count < 32 ? count : 32);
}

inline uint8_t getMonsterVariantBAB(const Monster& monster,
                                    MonsterVariant variant)
{
    const unsigned value = monster.baseAttack +
        monsterVariantProgressionFor(monster, variant).extraBAB;
    return static_cast<uint8_t>(value < 30 ? value : 30);
}

inline MonsterVariant selectMonsterVariant(MonsterID id,
    uint8_t dungeonLevel, ChallengeRating limit, uint32_t roll)
{
    const Monster* monster = getMonster(id);
    if (monster == nullptr) return MONSTER_STANDARD;
    const MonsterVariant preference[] = {
        MONSTER_LEGENDARY, MONSTER_ELITE, MONSTER_VETERAN
    };
    for (MonsterVariant variant : preference)
        if (monsterVariantEligible(id, variant, dungeonLevel) &&
            getMonsterVariantCR(*monster, variant) <= limit &&
            (roll % 5 != 0 || variant == MONSTER_VETERAN))
            return variant;
    return MONSTER_STANDARD;
}
