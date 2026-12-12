#include "characters/characters.h"
#include "characters/combat_rules.h"
#include "characters/items.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "data/dice.h"
#include "dungeon/combatpolicy.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/monstervariants.h"
#include "dungeon/supernaturalundead.h"
#include <Arduino.h>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
struct Profile { const char* name; CharacterClass role; ItemID weapon, armor, shield;
                 uint8_t strength, dexterity, constitution; };
constexpr Profile profiles[] = {
    {"Fighter", CLASS_FIGHTER, ITEM_LONGSWORD, ITEM_FULL_PLATE,
        ITEM_HEAVY_STEEL_SHIELD, 16, 12, 14},
    {"Rogue", CLASS_ROGUE, ITEM_DAGGER, ITEM_STUDDED_LEATHER,
        ITEM_NONE, 14, 18, 12},
    {"Wizard", CLASS_WIZARD, ITEM_QUARTERSTAFF, ITEM_NONE,
        ITEM_NONE, 10, 14, 12},
    {"Cleric", CLASS_CLERIC, ITEM_MACE, ITEM_BREASTPLATE,
        ITEM_HEAVY_STEEL_SHIELD, 14, 12, 14},
    {"Fighter mace", CLASS_FIGHTER, ITEM_MACE, ITEM_FULL_PLATE,
        ITEM_HEAVY_STEEL_SHIELD, 16, 12, 14},
    {"Rogue mace", CLASS_ROGUE, ITEM_MACE,
        ITEM_STUDDED_LEATHER, ITEM_NONE, 14, 18, 12}
};
constexpr unsigned levels[] = {1,3,5,7,8,10,12,13,15,17,20};

Character makeCharacter(const Profile& profile, uint8_t level)
{
    Character character{};
    character.characterClass = profile.role;
    character.level = level;
    character.abilities.strength = profile.strength + level / 4;
    character.abilities.dexterity = profile.dexterity + level / 4;
    character.abilities.constitution = profile.constitution + level / 4;
    character.abilities.intelligence = profile.role == CLASS_WIZARD ?
        16 + level / 4 : 10;
    character.abilities.wisdom = profile.role == CLASS_CLERIC ?
        16 + level / 4 : 10;
    character.equipment.equipped[SLOT_MELEE_WEAPON] = makeItemInstance(profile.weapon);
    character.equipment.equipped[SLOT_ARMOR] = makeItemInstance(profile.armor);
    character.equipment.equipped[SLOT_SHIELD] = makeItemInstance(profile.shield);
    const uint8_t enhancement = std::min<unsigned>(5, level / 4);
    character.equipment.equipped[SLOT_MELEE_WEAPON].enhancementBonus = enhancement;
    if (profile.armor != ITEM_NONE)
        character.equipment.equipped[SLOT_ARMOR].enhancementBonus = enhancement;
    if (profile.shield != ITEM_NONE)
        character.equipment.equipped[SLOT_SHIELD].enhancementBonus = enhancement;
    character.state = STATE_ALIVE;
    character.health.maxHP = getMaxHP(character);
    character.health.currentHP = character.health.maxHP;
    return character;
}

struct Exchange { unsigned hits = 0, attacks = 0; uint64_t damage = 0;
                  uint64_t rawDamage = 0, ineffectiveHits = 0; };
Exchange sampleAttacks(const Character& attacker, const Weapon& weapon,
                       const Entity* undeadTarget, int targetAC,
                       int primaryBonus, int bab,
                       unsigned seed)
{
    randomSeed(seed);
    Exchange result{};
    for (unsigned trial = 0; trial < 5000; ++trial) {
        const uint8_t count = getIterativeAttackCount(bab);
        for (uint8_t index = 0; index < count; ++index) {
            const int attackBonus = primaryBonus - 5 * index;
            const auto roll = resolveAttackRoll(rollDie(20), attackBonus,
                targetAC, weapon.criticalThreat, false);
            ++result.attacks;
            if (!roll.hit) continue;
            ++result.hits;
            int dice = 0;
            for (unsigned die = 0; die < weapon.damageDice; ++die)
                dice += rollDie(weapon.damageSides);
            PhysicalDamageInput input{};
            input.rolledWeaponDamage = dice;
            input.abilityModifier = getAbilityModifier(attacker, ABILITY_STRENGTH);
            input.itemBonus = attacker.equipment.equipped[SLOT_MELEE_WEAPON].enhancementBonus;
            const int raw = calculatePhysicalWeaponDamage(input);
            result.rawDamage += raw;
            int actual = raw;
            if (undeadTarget != nullptr) {
                if (undeadTarget->character.creatureType == CREATURE_SKELETON &&
                    (weapon.damageType == DAMAGE_SLASHING ||
                     weapon.damageType == DAMAGE_PIERCING))
                    actual = std::max(0, actual - 5);
                actual = mitigateUndeadBossPhysicalDamage(*undeadTarget,
                    weapon.damageType, actual,
                    attacker.equipment.equipped[SLOT_MELEE_WEAPON].enhancementBonus > 0);
                actual = modifySupernaturalUndeadDamage(*undeadTarget,
                    weapon.damageType, actual,
                    attacker.equipment.equipped[SLOT_MELEE_WEAPON].enhancementBonus > 0);
            }
            result.damage += actual;
            result.ineffectiveHits += actual == 0;
        }
    }
    return result;
}
}

int main(int argc, char** argv)
{
    try {
        const char* path = argc > 1 ? argv[1] : "undead_c5_combat.csv";
        std::ofstream output(path);
        const char* variantPath = argc > 2 ? argv[2] : "undead_c5_variants.csv";
        std::ofstream variantOutput(variantPath);
        if (!output || !variantOutput)
            throw std::runtime_error("cannot create combat CSV");
        variantOutput << "monster_id,monster_name,variant,level,cr_enum,xp,max_hp,bab,ac,max_mp\n";
        constexpr MonsterID exemplars[] = {MONSTER_SKELETON,
            MONSTER_SKELETON_ARCHER, MONSTER_ZOMBIE, MONSTER_GHOUL,
            MONSTER_GHAST, MONSTER_WIGHT, MONSTER_MUMMY, MONSTER_WRAITH};
        for (MonsterID exemplar : exemplars)
            for (unsigned tier = MONSTER_STANDARD; tier <= MONSTER_LEGENDARY; ++tier) {
                const auto variant = static_cast<MonsterVariant>(tier);
                const unsigned level = tier == MONSTER_VETERAN ? 10 :
                    tier == MONSTER_ELITE ? 13 : tier == MONSTER_LEGENDARY ? 17 : 1;
                if (!monsterVariantEligible(exemplar, variant, level)) continue;
                Entity example[1]{};
                uint8_t exampleCount = 0;
                randomSeed(0xB510u + exemplar);
                Entity* spawned = spawnMonster(example, exampleCount, exemplar,
                    4, 4, variant);
                if (!spawned) throw std::runtime_error("variant spawn failed");
                const Monster* base = getMonster(exemplar);
                const auto cr = getMonsterVariantCR(*base, variant);
                variantOutput << exemplar << ',' << base->name << ',' << tier << ','
                    << level << ',' << cr << ',' << getExperienceAward(cr) << ','
                    << spawned->character.health.maxHP << ','
                    << unsigned(getMonsterVariantBAB(*base, variant)) << ','
                    << getEntityArmorClass(*spawned) << ','
                    << unsigned(spawned->character.magic.maxMP) << '\n';
            }
        output << "level,class,boss_id,boss_name,boss_cr,boss_hp,boss_mp,boss_ac,player_hp,player_ac,player_attack,player_hit_percent,player_physical_dpr,player_raw_dpr,ineffective_hit_percent,estimated_rounds_to_defeat_boss,monster_attack,monster_hit_percent,monster_physical_dpr,estimated_rounds_to_defeat_player,monster_iteratives,monster_fort,monster_reflex,monster_will\n";
        const auto* theme = getDungeonThemeDefinition(ENCOUNTER_UNDEAD);
        if (!theme) throw std::runtime_error("theme missing");
        for (unsigned level : levels) {
            MonsterID id = MONSTER_NONE;
            const auto limit = dungeonEncounterCRLimit(level,
                DUNGEON_ENCOUNTER_NORMAL, true);
            for (uint8_t i = 0; i < theme->boss.count; ++i) {
                const auto& entry = theme->boss.entries[i];
                const auto* candidate = getMonster(entry.id);
                if (level < entry.minimumLevel ||
                    (entry.maximumLevel && level > entry.maximumLevel) ||
                    !candidate || candidate->challengeRating > limit) continue;
                if (id == MONSTER_NONE || candidate->challengeRating >
                    getMonster(id)->challengeRating) id = entry.id;
            }
            const Monster* definition = getMonster(id);
            if (!definition) throw std::runtime_error("boss selection failed");
            Entity monsters[1]{};
            uint8_t count = 0;
            randomSeed(0xB500u + level);
            Entity* monster = spawnMonster(monsters, count, id, 4, 4);
            if (!monster) throw std::runtime_error("boss spawn failed");
            const Weapon* monsterWeapon = getWeapon(definition->weapon);
            if (!monsterWeapon) throw std::runtime_error("boss weapon missing");
            for (unsigned profileIndex = 0;
                 profileIndex < sizeof(profiles)/sizeof(profiles[0]);
                 ++profileIndex) {
                const auto& profile = profiles[profileIndex];
                const auto character = makeCharacter(profile, level);
                const Weapon* weapon = getWeapon(profile.weapon);
                if (!weapon) throw std::runtime_error("player weapon missing");
                const int playerBonus = getMeleeAttackBonus(character);
                const int playerAC = getArmorClass(character);
                const int monsterBAB = getMonsterVariantBAB(*definition, monster->monsterVariant);
                const AbilityScore attackAbility = id == MONSTER_WRAITH ?
                    ABILITY_DEXTERITY : ABILITY_STRENGTH;
                const int monsterBonus = monsterBAB + getAbilityModifier(
                    monster->character, attackAbility) +
                    monster->character.equipment.equipped[SLOT_MELEE_WEAPON].enhancementBonus;
                const auto playerRolls = sampleAttacks(character, *weapon,
                    monster, getEntityArmorClass(*monster), playerBonus,
                    calculateBaseAttackBonus(profile.role, level),
                    0xB501u + level * 41u + profileIndex);
                const auto monsterRolls = sampleAttacks(monster->character,
                    *monsterWeapon, nullptr,
                    id == MONSTER_LICH || id == MONSTER_ANCIENT_LICH ||
                    id == MONSTER_WRAITH ? getTouchArmorClass(character) : playerAC,
                    monsterBonus, monsterBAB,
                    0xB502u + level * 41u + profileIndex);
                output << level << ',' << profile.name << ',' << id << ','
                    << definition->name << ',' << definition->challengeRating << ','
                    << monster->character.health.maxHP << ','
                    << unsigned(monster->character.magic.maxMP) << ','
                    << getEntityArmorClass(*monster) << ','
                    << character.health.maxHP << ',' << playerAC << ','
                    << playerBonus << ',' << (100.0 * playerRolls.hits / playerRolls.attacks)
                    << ',' << (playerRolls.damage / 5000.0)
                    << ',' << (playerRolls.rawDamage / 5000.0)
                    << ',' << (playerRolls.hits ? 100.0 * playerRolls.ineffectiveHits / playerRolls.hits : 0)
                    << ',' << (playerRolls.damage ? 5000.0 * monster->character.health.maxHP / playerRolls.damage : -1)
                    << ',' << monsterBonus
                    << ',' << (100.0 * monsterRolls.hits / monsterRolls.attacks)
                    << ',' << (monsterRolls.damage / 5000.0)
                    << ',' << (monsterRolls.damage ? 5000.0 * character.health.maxHP / monsterRolls.damage : -1)
                    << ','
                    << unsigned(getIterativeAttackCount(monsterBAB)) << ','
                    << getEntitySavingThrowBonus(*monster, SAVE_FORTITUDE) << ','
                    << getEntitySavingThrowBonus(*monster, SAVE_REFLEX) << ','
                    << getEntitySavingThrowBonus(*monster, SAVE_WILL) << '\n';
            }
        }
        std::cout << "PASS deterministic physical attack exchange samples for 11 levels and 6 equipment profiles\n";
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
    return 0;
}
