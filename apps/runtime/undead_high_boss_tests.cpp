#include "characters/abilities.h"
#include "characters/combat_rules.h"
#include "characters/conditions.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "data/game.h"
#include "dungeon/abilityresolver.h"
#include "dungeon/combat.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/entitypersistence.h"
#include "dungeon/monstervariants.h"
#include "dungeon/supernaturalundead.h"
#include "graphics/monstersprites.h"
#include "multiplayer/network_protocol.h"
#include <Arduino.h>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool okay, const char* message) {
    if (!okay) throw std::runtime_error(message);
}
void room() {
    gameState = GAME_DUNGEON;
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.entityCount = 0;
    dungeon.roomCount = 1;
    dungeon.currentRoom = 0;
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            dungeon.rooms[0].map.tiles[y][x] = TILE_FLOOR;
}
Entity& playerAt(uint8_t x, uint8_t y) {
    Entity& player = dungeon.entities[dungeon.entityCount++];
    player = Entity{};
    player.active = true; player.type = ENTITY_PLAYER;
    player.x = x; player.y = y;
    player.character.team = TEAM_PLAYER;
    player.character.state = STATE_ALIVE;
    player.character.level = 17;
    player.character.health.currentHP = 200;
    player.character.health.maxHP = 200;
    player.character.abilities = {16,14,14,12,12,10};
    return player;
}
void definitionsAndBossPools() {
    check(MONSTER_DEATH_KNIGHT == 35 && MONSTER_LICH == 36 &&
        MONSTER_ANCIENT_LICH == 37, "stable appended C4 IDs");
    const Monster* knight = getMonster(MONSTER_DEATH_KNIGHT);
    const Monster* lich = getMonster(MONSTER_LICH);
    const Monster* ancient = getMonster(MONSTER_ANCIENT_LICH);
    check(knight && lich && ancient &&
        knight->challengeRating == CR_TWELVE && knight->hitDice == 16 &&
        knight->baseAttack == 16 && knight->armorClass == 28 &&
        knight->maxMP == 20 && knight->casterLevel == 10 &&
        knight->sprite == deathKnight16x16 &&
        lich->challengeRating == CR_FOURTEEN && lich->hitDice == 15 &&
        lich->armorClass == 24 && lich->maxMP == 50 &&
        lich->sprite == lich16x16 &&
        ancient->challengeRating == CR_EIGHTEEN &&
        ancient->hitDice == 20 && ancient->armorClass == 30 &&
        ancient->maxMP == 80 && ancient->sprite == ancientLich16x16 &&
        knight->isBoss && lich->isBoss && ancient->isBoss &&
        knight->lootTable == LOOT_BOSS &&
        lich->lootTable == LOOT_BOSS &&
        ancient->lootTable == LOOT_BOSS &&
        knight->abilities.constitution == 0 &&
        lich->abilities.constitution == 0 &&
        ancient->abilities.constitution == 0 &&
        knight->bonusHPPerHitDie == 5 &&
        lich->bonusHPPerHitDie == 6 &&
        ancient->bonusHPPerHitDie == 8,
        "C4 definitions and explicit zero-CON durability");
    for (AbilityID id : {ABILITY_DIVINE_FAVOR,
         ABILITY_INFLICT_SERIOUS_WOUNDS,ABILITY_BANE,ABILITY_SOUND_BURST,
         ABILITY_MAGE_ARMOR,ABILITY_FIREBALL,ABILITY_LIGHTNING_BOLT,
         ABILITY_SLOW,ABILITY_HASTE})
        check(isAbilitySupported(id), "C4 spells supported");
    bool seenKnight=false,seenLich=false,seenAncient=false;
    for (int level=1; level<=20; ++level) {
        bool seenBoss=false;
        for (uint32_t roll=0; roll<256; ++roll) {
            MonsterID boss=getThemedBossMonster(ENCOUNTER_UNDEAD,0,level,roll);
            check(boss!=MONSTER_NONE &&
                dungeonThemeContainsMonster(ENCOUNTER_UNDEAD,boss) &&
                getMonster(boss)->challengeRating <=
                    dungeonEncounterCRLimit(level,DUNGEON_ENCOUNTER_NORMAL,true),
                "same-theme budgeted boss at every dungeon level");
            check((level>=13 || boss!=MONSTER_DEATH_KNIGHT) &&
                (level>=15 || boss!=MONSTER_LICH) &&
                (level>=17 || boss!=MONSTER_ANCIENT_LICH),
                "C4 boss minimum level");
            if (level==1) check(boss==MONSTER_SKELETON_MAGE,
                "introductory Skeleton Mage preserved");
            seenKnight |= boss==MONSTER_DEATH_KNIGHT;
            seenLich |= boss==MONSTER_LICH;
            seenAncient |= boss==MONSTER_ANCIENT_LICH;
            seenBoss=true;
            for (uint8_t escort=1; escort<=2; ++escort) {
                MonsterID id=getThemedBossMonster(ENCOUNTER_UNDEAD,
                    escort,level,roll);
                check(id!=MONSTER_NONE && id!=boss &&
                    dungeonThemeContainsMonster(ENCOUNTER_UNDEAD,id) &&
                    !getMonster(id)->isBoss,
                    "one designated boss and nonboss undead escorts");
            }
        }
        check(seenBoss,"boss available");
    }
    check(seenKnight && seenLich && seenAncient,
        "all three C4 bosses selectable");
    bool sawVeteran=false,sawElite=false,sawLegendary=false;
    for (uint8_t level=1; level<=20; ++level)
        for (uint32_t roll=0; roll<256; ++roll)
            for (uint8_t slot=0; slot<2; ++slot) {
                const MonsterID id=getThemedMonster(ENCOUNTER_UNDEAD,slot,
                    level,DUNGEON_ENCOUNTER_NORMAL,roll);
                check(id!=MONSTER_NONE &&
                    dungeonThemeContainsMonster(ENCOUNTER_UNDEAD,id),
                    "regular undead encounter remains in theme");
                const ChallengeRating limit=dungeonEncounterCRLimit(level,
                    DUNGEON_ENCOUNTER_NORMAL,false);
                const MonsterVariant variant=selectMonsterVariant(id,level,
                    limit,roll+slot);
                check(getMonsterVariantCR(*getMonster(id),variant)<=limit &&
                    monsterVariantEligible(id,variant,level),
                    "encounter variant stays within level and CR budget");
                sawVeteran |= variant==MONSTER_VETERAN;
                sawElite |= variant==MONSTER_ELITE;
                sawLegendary |= variant==MONSTER_LEGENDARY;
            }
    check(sawVeteran && sawElite && sawLegendary,
        "all undead variant tiers occur in level-scaled encounters");
}
void variantsAndPersistence() {
    const MonsterID eligible[] = {MONSTER_SKELETON,
        MONSTER_SKELETON_ARCHER,MONSTER_ZOMBIE,MONSTER_SKELETAL_WARRIOR,
        MONSTER_GHOUL,MONSTER_GHAST,MONSTER_WIGHT,MONSTER_MUMMY,
        MONSTER_WRAITH};
    for (MonsterID id : eligible) {
        const Monster* base=getMonster(id);
        check(base && !monsterVariantEligible(id,MONSTER_VETERAN,9) &&
            monsterVariantEligible(id,MONSTER_VETERAN,10) &&
            !monsterVariantEligible(id,MONSTER_ELITE,12) &&
            monsterVariantEligible(id,MONSTER_ELITE,13) &&
            !monsterVariantEligible(id,MONSTER_LEGENDARY,16) &&
            monsterVariantEligible(id,MONSTER_LEGENDARY,17),
            "undead tier eligibility");
        for (MonsterVariant variant : {MONSTER_VETERAN,MONSTER_ELITE,
             MONSTER_LEGENDARY}) {
            check(getMonsterVariantCR(*base,variant) >
                    base->challengeRating &&
                getExperienceAward(getMonsterVariantCR(*base,variant)) >
                    getExperienceAward(base->challengeRating) &&
                getMonsterVariantHitDice(*base,variant)>base->hitDice &&
                monsterVariantProgressionFor(*base,variant).constitution==0,
                "effective undead CR, XP, HP, and zero-CON profile");
        }
    }
    for (MonsterID id : {MONSTER_SKELETAL_CHAMPION,MONSTER_VAMPIRE,
         MONSTER_MUMMY_LORD,MONSTER_DEATH_KNIGHT,MONSTER_LICH,
         MONSTER_ANCIENT_LICH})
        check(!monsterVariantEligible(id,MONSTER_VETERAN,20),
            "bosses and Vampire excluded from variants");
    room();
    randomSeed(4404);
    Entity* archer=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_SKELETON_ARCHER,4,4,MONSTER_LEGENDARY);
    check(archer && archer->character.abilities.constitution==0 &&
        archer->character.abilities.dexterity>16 &&
        archer->character.equipment.equipped[
            SLOT_RANGED_WEAPON].enhancementBonus==3 &&
        getEntityArmorClass(*archer)>13 &&
        getEffectiveHitDice(*archer)>1 &&
        getEntityName(archer)!=nullptr,
        "Legendary Archer role progression and display");
    PersistentEntity packed{}; Entity restored{};
    check(packPersistentEntity(*archer,packed) &&
        inflatePersistentEntity(packed,restored) &&
        restored.monsterVariant==MONSTER_LEGENDARY &&
        restored.character.abilities.constitution==0 &&
        restored.character.abilities.dexterity==
            archer->character.abilities.dexterity &&
        restored.character.health.maxHP==
            archer->character.health.maxHP &&
        getMonsterVariantCR(*restored.monster,
            restored.monsterVariant)==
            getMonsterVariantCR(*archer->monster,archer->monsterVariant),
        "variant and effective stats restore once");
    Entity* wraith=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_WRAITH,5,4,MONSTER_ELITE);
    check(wraith && wraith->character.abilities.strength==0 &&
        wraith->character.abilities.constitution==0 &&
        wraith->character.abilities.dexterity>20 &&
        getUndeadContactSaveDC(*wraith)==21,
        "incorporeal absent scores and Life Drain DC");
    Entity* zombie=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_ZOMBIE,6,4,MONSTER_VETERAN);
    check(zombie && zombie->character.speed==getMonster(
        MONSTER_ZOMBIE)->speed && zombie->character.abilities.constitution==0,
        "Zombie slow movement and absent Constitution");
    check(isGoblinoidMonster(MONSTER_GOBLIN_SCIMITAR) &&
        monsterVariantEligible(MONSTER_GOBLIN_SCIMITAR,
            MONSTER_VETERAN,10),
        "existing goblin variant unaffected");
}
void supernaturalAndSpells() {
    room();
    Entity& victim=playerAt(6,4);
    Entity* knight=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_DEATH_KNIGHT,4,4);
    Entity* lich=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_LICH,5,4);
    Entity* ancient=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_ANCIENT_LICH,4,5);
    check(knight && lich && ancient &&
        getEntityArmorClass(*knight)==28 &&
        getEntityArmorClass(*lich)==24 &&
        getEntityArmorClass(*ancient)==30 &&
        knight->character.equipment.equipped[
            SLOT_MELEE_WEAPON].enhancementBonus==3 &&
        monsterHasSpecialAbility(*knight->monster,ABILITY_POWER_ATTACK) &&
        getMonsterVariantBAB(*knight->monster,MONSTER_STANDARD)==16 &&
        calculateIterativeAttackCount(16)==4 &&
        calculateSequenceAttackBAB(16,3,0)==1 &&
        calculatePowerAttackPenalty(CLASS_FIGHTER,16,16)<0,
        "unbuffed AC, enhanced sword, Power Attack and iterative BAB");
    for (const Entity* boss : {knight,lich,ancient})
        check(boss->character.abilities.constitution==0 &&
            boss->character.health.maxHP >=
                boss->monster->hitDice *
                    (1+boss->monster->bonusHPPerHitDie) &&
            boss->character.health.maxHP <=
                boss->monster->hitDice *
                    (8+boss->monster->bonusHPPerHitDie),
            "definition-driven undead HP without Constitution");
    check(getUndeadContactSaveDC(*knight)==22 &&
        getUndeadContactSaveDC(*lich)==23 &&
        getUndeadContactSaveDC(*ancient)==26 &&
        resolveUndeadContact(*lich,victim,2,1)==UNDEAD_EFFECT_APPLIED &&
        hasCondition(victim.character,CONDITION_PARALYZED) &&
        resolveUndeadContact(*lich,victim,2,1)==UNDEAD_EFFECT_NONE,
        "Paralytic Touch Fort DC and nonstacking duration");
    removeCondition(victim.character,CONDITION_PARALYZED);
    check(resolveMummyDespair(*ancient,victim,2,1)==
            UNDEAD_EFFECT_APPLIED &&
        resolveMummyDespair(*ancient,victim,2,1)==
            UNDEAD_EFFECT_NONE &&
        hasCondition(victim.character,CONDITION_FRIGHTENED),
        "Ancient Lich fear aura once per encounter");
    removeCondition(victim.character,CONDITION_FRIGHTENED);
    check(mitigateUndeadBossPhysicalDamage(*knight,DAMAGE_SLASHING,
            20,false)==10 &&
        mitigateUndeadBossPhysicalDamage(*knight,DAMAGE_SLASHING,
            20,true)==20 &&
        mitigateUndeadBossPhysicalDamage(*lich,DAMAGE_BLUDGEONING,
            20,true)==20 &&
        mitigateUndeadBossPhysicalDamage(*lich,DAMAGE_BLUDGEONING,
            20,false)==10 &&
        mitigateUndeadBossPhysicalDamage(*lich,DAMAGE_SLASHING,
            20,true)==10 &&
        mitigateUndeadBossPhysicalDamage(*ancient,DAMAGE_SLASHING,
            20,true)==5 &&
        mitigateUndeadBossPhysicalDamage(*ancient,DAMAGE_FIRE,
            20,false)==20,
        "DR requires magic and bludgeoning for Liches only");
    check(modifySupernaturalUndeadDamage(*lich,DAMAGE_COLD,12,true)==0 &&
        modifySupernaturalUndeadDamage(*ancient,DAMAGE_ELECTRIC,12,true)==0 &&
        modifySupernaturalUndeadDamage(*lich,DAMAGE_FIRE,12,true)==12 &&
        applyCombatDamage(*lich,12,DAMAGE_COLD,true).damageApplied==0,
        "Lich energy immunity uses shared spell damage path");
    check(getAbilitySaveDC(*knight,*getAbility(ABILITY_BANE))==
            10+getAbility(ABILITY_BANE)->level+4 &&
        getAbilitySaveDC(*lich,*getAbility(ABILITY_SLOW))==
            10+getAbility(ABILITY_SLOW)->level+8 &&
        getAbilitySaveDC(*ancient,
            *getAbility(ABILITY_INFLICT_SERIOUS_WOUNDS))==
            10+getAbility(ABILITY_INFLICT_SERIOUS_WOUNDS)->level+10,
        "Wisdom and Intelligence casting modifiers");
    const int initialMP=lich->character.magic.currentMP;
    AbilityResolution armor=resolveAbility(*lich,lich,ABILITY_MAGE_ARMOR);
    check(armor.result==ABILITY_RESULT_SUCCESS &&
        lich->character.magic.currentMP<initialMP &&
        getEntityArmorClass(*lich)>24 &&
        hasCondition(lich->character,CONDITION_MAGE_ARMOR),
        "Mage Armor costs MP and modifies effective AC");
    ancient->character.health.currentHP=20;
    const int oldHP=ancient->character.health.currentHP;
    const int oldMP=ancient->character.magic.currentMP;
    AbilityResolution heal=resolveAbility(*ancient,ancient,
        ABILITY_INFLICT_SERIOUS_WOUNDS);
    check(heal.result==ABILITY_RESULT_SUCCESS && heal.healing>0 &&
        ancient->character.health.currentHP>oldHP &&
        ancient->character.magic.currentMP<oldMP &&
        getEnergyInteraction(DAMAGE_POSITIVE,CREATURE_UNDEAD)==
            EnergyInteraction::DAMAGE,
        "negative-energy undead healing and positive-energy interaction");
    NetworkCharacterState sent{};
    sent.playerID=0; sent.maxHP=1; sent.conditionCount=2;
    sent.conditions[0].type=CONDITION_DESPAIR_RESOLVED;
    sent.conditions[0].value=4;
    sent.conditions[1].type=CONDITION_PARALYZED;
    sent.conditions[1].roundsRemaining=2;
    uint8_t packet[NETWORK_MAX_PAYLOAD_SIZE]={};
    size_t packetSize=0; NetworkCharacterState received{};
    check(encodeNetworkCharacterState(sent,packet,sizeof(packet),
            packetSize) &&
        decodeNetworkCharacterState(packet,packetSize,received) &&
        received.conditions[0].value==4 &&
        received.conditions[1].roundsRemaining==2,
        "fear immunity and paralysis survive multiplayer encoding");
    knight->character.health.currentHP=4;
    check(applyCombatDamage(*knight,10,DAMAGE_POSITIVE,true).defeated,
        "boss reaches zero HP and is defeated normally");
}
}

int main() {
    try {
        definitionsAndBossPools();
        variantsAndPersistence();
        supernaturalAndSpells();
        std::cout<<"PASS C4 undead bosses and progression\n";
    } catch (const std::exception& error) {
        std::cerr<<"FAILED: "<<error.what()<<'\n';
        return 1;
    }
}
