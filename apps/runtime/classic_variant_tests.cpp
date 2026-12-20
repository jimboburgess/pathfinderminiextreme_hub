#include "characters/abilities.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "data/dice.h"
#include "data/game.h"
#include "dungeon/abilityresolver.h"
#include "dungeon/classicabilities.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/entitypersistence.h"
#include "dungeon/monstervariants.h"
#include "graphics/display.h"

#include <Arduino.h>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void eligibilityAndBudget() {
    struct Entry { MonsterID id; uint8_t firstLevel; };
    constexpr Entry entries[] = {
        {MONSTER_MEDIUM_SPIDER,1}, {MONSTER_GIANT_SPIDER,1},
        {MONSTER_ETTERCAP,3}, {MONSTER_OWLBEAR,5},
        {MONSTER_ANKHEG,6}, {MONSTER_MIMIC,6},
        {MONSTER_BASILISK,7}, {MONSTER_PHASE_SPIDER,9},
        {MONSTER_BULETTE,10}, {MONSTER_DRIDER,11},
        {MONSTER_MANTICORE,12}, {MONSTER_CHIMERA,13},
        {MONSTER_GORGON,14}
    };
    for (const Entry& entry : entries) {
        const Monster* base = getMonster(entry.id);
        check(base && isClassicVariantMonster(entry.id) &&
            classicVariantMinimumLevel(entry.id) == entry.firstLevel &&
            !monsterVariantEligible(entry.id,MONSTER_VETERAN,9) &&
            monsterVariantEligible(entry.id,MONSTER_VETERAN,
                entry.firstLevel > 10 ? entry.firstLevel : 10) &&
            !monsterVariantEligible(entry.id,MONSTER_ELITE,12) &&
            monsterVariantEligible(entry.id,MONSTER_ELITE,
                entry.firstLevel > 13 ? entry.firstLevel : 13) &&
            !monsterVariantEligible(entry.id,MONSTER_LEGENDARY,16) &&
            monsterVariantEligible(entry.id,MONSTER_LEGENDARY,17),
            "classic tier and original-level eligibility");
        check(getMonsterVariantCR(*base,MONSTER_LEGENDARY) >=
                  getMonsterVariantCR(*base,MONSTER_ELITE) &&
              getMonsterVariantCR(*base,MONSTER_ELITE) >
                  getMonsterVariantCR(*base,MONSTER_VETERAN) &&
              getExperienceAward(getMonsterVariantCR(*base,
                  MONSTER_VETERAN)) >
                  getExperienceAward(base->challengeRating),
            "variant effective CR and XP");
    }
    check(!isClassicVariantMonster(MONSTER_GIANT_SPIDER_QUEEN) &&
          !isClassicVariantMonster(MONSTER_HYDRA) &&
          !monsterVariantEligible(MONSTER_HYDRA,MONSTER_VETERAN,20),
        "dedicated bosses stay standard");
    check(selectMonsterVariant(MONSTER_GORGON,17,CR_EIGHT,1)==
              MONSTER_STANDARD &&
          selectMonsterVariant(MONSTER_GORGON,17,CR_TWENTY,1)==
              MONSTER_LEGENDARY,
        "selection respects effective CR ceiling");
    bool selected = false;
    for (uint32_t roll=0; roll<512; ++roll) {
        const MonsterID id = getThemedMonster(ENCOUNTER_SPIDER,0,17,
            DUNGEON_ENCOUNTER_NORMAL,roll);
        if (!isClassicVariantMonster(id)) continue;
        const ChallengeRating limit = dungeonEncounterCRLimit(17,
            DUNGEON_ENCOUNTER_NORMAL,false);
        const MonsterVariant variant=selectMonsterVariant(id,17,limit,roll);
        selected |= variant != MONSTER_STANDARD;
        check(getMonsterVariantCR(*getMonster(id),variant)<=limit,
            "selected encounter fits effective CR budget");
    }
    check(selected, "caverns encounter pool admits variants");
}

void instanceAndPersistence() {
    const MonsterID ids[] = {MONSTER_MEDIUM_SPIDER,MONSTER_OWLBEAR,
        MONSTER_BASILISK,MONSTER_DRIDER,MONSTER_MIMIC};
    for (MonsterID id : ids) {
        Entity entities[1]{}; uint8_t count=0;
        Entity* monster=spawnMonster(entities,count,id,3,4,MONSTER_ELITE);
        const Monster* base=getMonster(id);
        check(monster && monster->monsterVariant==MONSTER_ELITE &&
              getEntityArmorClass(*monster)==base->armorClass+
                  monsterVariantProgressionFor(*base,MONSTER_ELITE).armorClass &&
              getEffectiveHitDice(*monster) > base->hitDice &&
              getMonsterVariantBAB(*base,MONSTER_ELITE)>base->baseAttack &&
              std::strncmp(getEntityName(monster),"Elite ",6)==0,
            "instance stats and full variant name");
        PersistentEntity packed{}; Entity restored{};
        check(packPersistentEntity(*monster,packed) &&
              inflatePersistentEntity(packed,restored) &&
              restored.monsterVariant==MONSTER_ELITE &&
              restored.character.health.maxHP==monster->character.health.maxHP &&
              restored.character.abilities.strength==
                  monster->character.abilities.strength &&
              restored.character.magic.maxMP==monster->character.magic.maxMP &&
              getEntityArmorClass(restored)==getEntityArmorClass(*monster),
            "room persistence restores variant without duplicate progression");
        if (id==MONSTER_DRIDER) {
            const Ability* spell=getAbility(ABILITY_SLOW);
            check(spell && restored.character.level > base->casterLevel &&
                  restored.character.magic.maxMP > base->maxMP &&
                  restored.character.abilities.charisma >
                      base->abilities.charisma &&
                  restored.character.equipment.equipped[SLOT_RANGED_WEAPON]
                      .enhancementBonus ==
                      monsterVariantProgressionFor(*base,
                          MONSTER_ELITE).weaponEnhancement &&
                  getAbilitySaveDC(restored,*spell) ==
                      10+spell->level+getAbilityModifier(
                          restored.character.abilities.charisma),
                "Drider caster progression has one Charisma contribution");
        }
    }
}

void signatureAndVisuals() {
    check(monsterVariantSpecialDCBonus(MONSTER_VETERAN)==1 &&
          monsterVariantSpecialDCBonus(MONSTER_ELITE)==2 &&
          monsterVariantSpecialDCBonus(MONSTER_LEGENDARY)==3,
        "fixed signature save DC tier increments");
    check(monsterVariantPoisonDC(*getMonster(MONSTER_PHASE_SPIDER),
              MONSTER_LEGENDARY)==21 &&
          monsterVariantPoisonDC(*getMonster(MONSTER_ETTERCAP),
              MONSTER_VETERAN)==16,
        "spider and Ettercap poison DCs use the same tier rule");
    Entity entities[1]{}; uint8_t count=0;
    Entity* ettercap=spawnMonster(entities,count,MONSTER_ETTERCAP,
        3,4,MONSTER_ELITE);
    check(ettercap && getMonsterAbilitySaveDC(*ettercap,ABILITY_WEB)==
        10+getAbilityModifier(ettercap->monster->abilities.constitution)+
        ettercap->monster->hitDice/2+
        ettercap->monster->abilitySaveDCBonus+2,
        "Web applies the tier DC once without doubling stat progression");
    randomSeed(31);
    const int expectedSpray = rollDice(4,6);
    randomSeed(31);
    check(rollClassicVariantDamage(*ettercap,2,6)==expectedSpray,
        "Elite acid spray gains two damage dice");
    gameState=GAME_DUNGEON;
    dungeon.currentRoom=0; dungeon.roomCount=1;
    dungeon.entities=dungeon.activeDungeonEntities;
    dungeon.entityCount=0;
    for (int y=0;y<ROOM_HEIGHT;++y)
        for (int x=0;x<ROOM_WIDTH;++x)
            dungeon.rooms[0].map.tiles[y][x]=TILE_FLOOR;
    Entity* basilisk=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_BASILISK,3,4,MONSTER_ELITE);
    Entity* target=spawnEntity(dungeon.entities,dungeon.entityCount,
        ENTITY_PLAYER,7,4);
    check(basilisk && target, "Basilisk gaze fixture");
    target->character.team=TEAM_PLAYER;
    target->character.state=STATE_ALIVE;
    target->character.characterClass=CLASS_ROGUE;
    target->character.level=1;
    target->character.abilities={10,14,10,10,10,10};
    target->character.health.maxHP=30;
    target->character.health.currentHP=30;
    const int threshold=19-getEntitySavingThrowBonus(*target,
        SAVE_FORTITUDE);
    check(threshold>1 && threshold<20 &&
          tryBasiliskGaze(*basilisk,*target,threshold).resisted,
        "Elite gaze is resisted at base DC plus two");
    removeCondition(basilisk->character,
        CONDITION_BASILISK_GAZE_COOLDOWN);
    basilisk->turn.standardActionUsed=false;
    check(tryBasiliskGaze(*basilisk,*target,threshold-1).partial,
        "Elite gaze applies partial petrification below raised DC");
    constexpr uint16_t base=0x7B6D;
    check(getMonsterVariantColor(base,MONSTER_STANDARD)==base &&
          getMonsterVariantColor(base,MONSTER_VETERAN)!=base &&
          getMonsterVariantColor(base,MONSTER_ELITE)!=base &&
          getMonsterVariantColor(base,MONSTER_LEGENDARY)!=base &&
          getMonsterVariantColor(base,MONSTER_VETERAN)!=
              getMonsterVariantColor(base,MONSTER_ELITE) &&
          getMonsterVariantColor(base,MONSTER_LEGENDARY)!=
              getMonsterVariantColor(base,MONSTER_ELITE),
        "variant palette metadata is distinct");
}
}

int main() {
    try {
        randomSeed(613);
        eligibilityAndBudget();
        instanceAndPersistence();
        signatureAndVisuals();
        std::cout << "Classic variant eligibility, CR, stats, DC, visuals, and persistence passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
