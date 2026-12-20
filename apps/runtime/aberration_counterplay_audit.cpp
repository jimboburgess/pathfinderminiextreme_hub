#include "characters/abilities.h"
#include "characters/characters.h"
#include "characters/combat_rules.h"
#include "characters/items.h"
#include "data/dice.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/combat.h"
#include "dungeon/monstervariants.h"
#include <Arduino.h>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
struct Profile { const char* name; CharacterClass role; ItemID weapon;
    int strength, dexterity, constitution, intelligence, wisdom; };
constexpr Profile profiles[] = {
    {"Fighter",CLASS_FIGHTER,ITEM_LONGSWORD,16,12,14,10,10},
    {"Rogue",CLASS_ROGUE,ITEM_DAGGER,14,18,12,10,10},
    {"Wizard",CLASS_WIZARD,ITEM_QUARTERSTAFF,10,14,12,16,10},
    {"Cleric",CLASS_CLERIC,ITEM_MACE,14,12,14,10,16}
};

bool eligible(const DungeonMonsterPool& pool, MonsterID id, int level) {
    for(uint8_t i=0;i<pool.count;++i) {
        const auto& entry=pool.entries[i];
        if(entry.id==id && level>=entry.minimumLevel &&
           (!entry.maximumLevel || level<=entry.maximumLevel)) return true;
    }
    return false;
}

Character makeCharacter(const Profile& profile, int level) {
    Character character{};
    character.characterClass=profile.role;
    character.level=static_cast<uint8_t>(level);
    character.abilities.strength=profile.strength+level/4;
    character.abilities.dexterity=profile.dexterity+level/4;
    character.abilities.constitution=profile.constitution+level/4;
    character.abilities.intelligence=profile.intelligence+level/4;
    character.abilities.wisdom=profile.wisdom+level/4;
    character.state=STATE_ALIVE;
    character.equipment.equipped[SLOT_MELEE_WEAPON]=
        makeItemInstance(profile.weapon);
    const ItemID armor=profile.role==CLASS_FIGHTER
        ? level>=10 ? ITEM_FULL_PLATE : level>=5 ? ITEM_BREASTPLATE :
            ITEM_CHAINMAIL
        : profile.role==CLASS_CLERIC
            ? level>=5 ? ITEM_BREASTPLATE : ITEM_CHAINMAIL
            : profile.role==CLASS_ROGUE ? ITEM_STUDDED_LEATHER : ITEM_NONE;
    character.equipment.equipped[SLOT_ARMOR]=makeItemInstance(armor);
    if(profile.role==CLASS_FIGHTER || profile.role==CLASS_CLERIC)
        character.equipment.equipped[SLOT_SHIELD]=
            makeItemInstance(ITEM_HEAVY_STEEL_SHIELD);
    const uint8_t enhancement=static_cast<uint8_t>(
        std::min(5,level/4));
    character.equipment.equipped[SLOT_MELEE_WEAPON].enhancementBonus=
        enhancement;
    if(armor!=ITEM_NONE)
        character.equipment.equipped[SLOT_ARMOR].enhancementBonus=enhancement;
    initializeCharacterMagic(character);
    character.health.maxHP=getMaxHP(character);
    character.health.currentHP=character.health.maxHP;
    return character;
}
}

int main(int argc,char** argv) {
    try {
        const char* path=argc>1 ? argv[1] : "aberration_counterplay.csv";
        std::ofstream out(path);
        if(!out) throw std::runtime_error("cannot create counterplay CSV");
        out << "level,class,monster_id,monster_name,variant,effective_cr,xp,"
               "monster_hp,monster_ac,player_hp,player_ac,attack_bonus,"
               "hit_percent,physical_dpr,physical_rounds,force_damage,"
               "force_casts,enemy_hit_percent,enemy_physical_dpr,"
               "player_survival_rounds,projected_blocker\n";
        const EncounterTheme selectedTheme=argc>2 &&
            std::string(argv[2])=="classic" ? ENCOUNTER_SPIDER :
                ENCOUNTER_ABERRATION;
        const auto* theme=getDungeonThemeDefinition(selectedTheme);
        if(!theme) throw std::runtime_error("theme missing");
        for(int level=1;level<=20;++level) {
            const auto normalLimit=dungeonEncounterCRLimit(level,
                DUNGEON_ENCOUNTER_NORMAL,false);
            const auto bossLimit=dungeonEncounterCRLimit(level,
                DUNGEON_ENCOUNTER_NORMAL,true);
            for(unsigned number=1;number<MONSTER_COUNT;++number) {
                const MonsterID id=static_cast<MonsterID>(number);
                const Monster* definition=getMonster(id);
                if(!definition || !dungeonThemeContainsMonster(
                    selectedTheme,id)) continue;
                const bool regular=eligible(theme->common,id,level) ||
                    eligible(theme->elite,id,level) ||
                    eligible(theme->supporting,id,level);
                const bool boss=eligible(theme->boss,id,level);
                if(!regular && !boss) continue;
                const auto limit=regular ? normalLimit : bossLimit;
                if(definition->challengeRating>limit) continue;
                const MonsterVariant variant=regular ? selectMonsterVariant(
                    id,static_cast<uint8_t>(level),limit,
                    0xD500u+number*17u+level*31u) : MONSTER_STANDARD;
                Entity monsters[1]{}; uint8_t count=0;
                randomSeed(0xD510u+number*53u+level*131u);
                Entity* enemy=spawnMonster(monsters,count,id,4,4,variant);
                if(!enemy) throw std::runtime_error("spawn failed");
                const int hp=enemy->character.health.maxHP;
                const int ac=getEntityArmorClass(*enemy);
                const auto cr=getMonsterVariantCR(*definition,variant);
                for(unsigned p=0;p<4;++p) {
                    const Profile& profile=profiles[p];
                    Character actor=makeCharacter(profile,level);
                    const Weapon* weapon=getWeapon(profile.weapon);
                    if(!weapon) throw std::runtime_error("weapon missing");
                    const int attack=getMeleeAttackBonus(actor);
                    const int bab=calculateBaseAttackBonus(profile.role,level);
                    randomSeed(0xD520u+number*151u+level*41u+p);
                    unsigned attempts=0,hits=0,totalDamage=0;
                    for(unsigned trial=0;trial<1000;++trial)
                        for(uint8_t iterative=0;
                            iterative<calculateIterativeAttackCount(bab);
                            ++iterative) {
                            const auto result=resolveAttackRoll(rollDie(20),
                                attack-5*iterative,ac,
                                weapon->criticalThreat,false);
                            ++attempts;
                            if(!result.hit) continue;
                            ++hits;
                            const int rolled=rollDice(weapon->damageDice,
                                weapon->damageSides) +
                                getAbilityModifier(actor,ABILITY_STRENGTH) +
                                actor.equipment.equipped[SLOT_MELEE_WEAPON]
                                    .enhancementBonus;
                            totalDamage+=std::max(1,rolled);
                        }
                    const double dpr=totalDamage/1000.0;
                    int forceDamage=0,forceCasts=0;
                    const Ability* missile=getAbility(ABILITY_MAGIC_MISSILE);
                    if(profile.role==CLASS_WIZARD && missile &&
                       knowsAbility(actor,ABILITY_MAGIC_MISSILE) &&
                       missile->mpCost>0) {
                        const auto& effect=missile->effects[0];
                        forceDamage=effect.baseValue+
                            effect.valuePerLevel*level;
                        forceCasts=actor.magic.maxMP/missile->mpCost;
                    }
                    const Weapon* enemyWeapon=getWeapon(definition->weapon);
                    unsigned enemyAttempts=0,enemyHits=0,enemyDamage=0;
                    if(enemyWeapon) {
                        const int enemyBAB=getMonsterVariantBAB(*definition,
                            variant);
                        const int enemyAttack=enemyBAB+
                            getAbilityModifier(enemy->character,
                                ABILITY_STRENGTH) +
                            enemy->character.equipment.equipped[
                                SLOT_MELEE_WEAPON].enhancementBonus;
                        randomSeed(0xD530u+number*173u+level*67u+p);
                        for(unsigned trial=0;trial<1000;++trial)
                            for(uint8_t iterative=0;
                                iterative<calculateIterativeAttackCount(
                                    enemyBAB);++iterative) {
                                const auto result=resolveAttackRoll(
                                    rollDie(20),enemyAttack-5*iterative,
                                    getArmorClass(actor),
                                    enemyWeapon->criticalThreat,false);
                                ++enemyAttempts;
                                if(!result.hit) continue;
                                ++enemyHits;
                                const int dice=definition->
                                    primaryNaturalDamageDice ?
                                    definition->primaryNaturalDamageDice :
                                    enemyWeapon->damageDice;
                                const int sides=definition->
                                    primaryNaturalDamageSides ?
                                    definition->primaryNaturalDamageSides :
                                    enemyWeapon->damageSides;
                                enemyDamage+=std::max(1,
                                    rollDice(dice,sides)+
                                    getAbilityModifier(enemy->character,
                                        ABILITY_STRENGTH));
                            }
                    }
                    const double enemyDpr=enemyDamage/1000.0;
                    const bool projectedBlocker=
                        (dpr<=0 || hp/dpr>60.0) &&
                        forceDamage*forceCasts<hp;
                    out << level << ',' << profile.name << ',' << number
                        << ',' << definition->name << ',' <<
                        static_cast<unsigned>(variant) << ','
                        << cr << ',' << getExperienceAward(cr) << ',' << hp
                        << ',' << ac << ',' << actor.health.maxHP << ','
                        << getArmorClass(actor) << ',' << attack << ','
                        << (100.0*hits/attempts) << ',' << dpr << ','
                        << (dpr>0 ? hp/dpr : -1) << ',' << forceDamage
                        << ',' << forceCasts << ','
                        << (enemyAttempts ? 100.0*enemyHits/enemyAttempts : 0)
                        << ',' << enemyDpr << ','
                        << (enemyDpr>0 ? actor.health.maxHP/enemyDpr : -1)
                        << ',' << projectedBlocker << '\n';
                }
            }
        }
        std::cout << "PASS deterministic " <<
            (selectedTheme==ENCOUNTER_SPIDER ? "classic" : "aberration") <<
            " attack exchange audit\n";
    } catch(const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
