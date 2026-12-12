#include "characters/conditions.h"
#include "characters/abilities.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "data/game.h"
#include "dungeon/abilityresolver.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/entitypersistence.h"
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

void floorRoom() {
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
    Entity& entity = dungeon.entities[dungeon.entityCount++];
    entity = Entity{};
    entity.active = true;
    entity.type = ENTITY_PLAYER;
    entity.x = x; entity.y = y;
    entity.character.team = TEAM_PLAYER;
    entity.character.state = STATE_ALIVE;
    entity.character.level = 12;
    entity.character.health.currentHP = 100;
    entity.character.health.maxHP = 100;
    entity.character.abilities = {16,14,14,12,12,10};
    return entity;
}

void definitionsAndEncounters() {
    check(MONSTER_VAMPIRE == 33 && MONSTER_MUMMY_LORD == 34,
        "stable appended C3 IDs");
    const Monster* vampire = getMonster(MONSTER_VAMPIRE);
    const Monster* lord = getMonster(MONSTER_MUMMY_LORD);
    check(vampire && lord && vampire->challengeRating == CR_NINE &&
        vampire->hitDice == 12 && vampire->baseAttack == 9 &&
        vampire->armorClass == 24 && vampire->maxMP == 24 &&
        vampire->casterLevel == 10 && vampire->arcaneUsesCharisma &&
        vampire->sprite == vampire16x16 &&
        lord->challengeRating == CR_EIGHT && lord->hitDice == 10 &&
        lord->baseAttack == 7 && lord->armorClass == 23 &&
        lord->maxMP == 30 && lord->casterLevel == 9 &&
        lord->sprite == mummyLord16x16 && lord->isBoss,
        "C3 definitions");
    for (AbilityID id : {ABILITY_BANE,ABILITY_RAY_OF_ENFEEBLEMENT,
                         ABILITY_INFLICT_MODERATE_WOUNDS,ABILITY_SLOW,
                         ABILITY_INFLICT_SERIOUS_WOUNDS,
                         ABILITY_SOUND_BURST,ABILITY_DIVINE_FAVOR})
        check(isAbilitySupported(id),"C3 AI only selects supported spells");
    bool sawVampire = false, sawVampireBoss = false, sawLordBoss = false;
    for (uint32_t roll = 0; roll < 512; ++roll) {
        check(getThemedMonster(ENCOUNTER_UNDEAD,1,11,
            DUNGEON_ENCOUNTER_NORMAL,roll) != MONSTER_VAMPIRE,
            "Vampire minimum level");
        check(getThemedBossMonster(ENCOUNTER_UNDEAD,0,9,roll) !=
            MONSTER_MUMMY_LORD,"Mummy Lord minimum level");
        sawVampire |= getThemedMonster(ENCOUNTER_UNDEAD,1,12,
            DUNGEON_ENCOUNTER_NORMAL,roll) == MONSTER_VAMPIRE;
        sawLordBoss |= getThemedBossMonster(ENCOUNTER_UNDEAD,0,10,roll) ==
            MONSTER_MUMMY_LORD;
        sawVampireBoss |= getThemedBossMonster(ENCOUNTER_UNDEAD,0,12,roll) ==
            MONSTER_VAMPIRE;
        check(getThemedMonster(ENCOUNTER_UNDEAD,0,12,
            DUNGEON_ENCOUNTER_NORMAL,roll) != MONSTER_VAMPIRE,
            "one Vampire per ordinary room");
        const MonsterID boss = getThemedBossMonster(
            ENCOUNTER_UNDEAD,0,12,roll);
        for (uint8_t escort = 1; escort < 3; ++escort) {
            const MonsterID id = getThemedBossMonster(
                ENCOUNTER_UNDEAD,escort,12,roll);
            check(dungeonThemeContainsMonster(ENCOUNTER_UNDEAD,id) &&
                id != boss,"one designated boss and same-theme escorts");
        }
    }
    check(sawVampire && sawLordBoss && sawVampireBoss,
        "C3 encounter opportunities");
}

void vampireAbilities() {
    floorRoom();
    Entity& victim = playerAt(5,4);
    Entity* vampire = spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_VAMPIRE,4,4);
    check(vampire && isUndeadCreature(*vampire) &&
        getEntityArmorClass(*vampire)==24 &&
        !canReceiveCondition(vampire->character,CONDITION_POISONED),
        "Vampire spawn and immunity");
    check(getAbilitySaveDC(*vampire,*getAbility(ABILITY_BANE))==17 &&
        getAbilitySaveDC(*vampire,*getAbility(ABILITY_RAY_OF_ENFEEBLEMENT))==17,
        "Vampire Charisma casting");
    check(resolveUndeadContact(*vampire,victim,2,1)==
        UNDEAD_EFFECT_APPLIED &&
        hasCondition(victim.character,CONDITION_LIFE_DRAIN),
        "Vampire Fortitude DC 20 Life Drain");
    vampire->character.health.maxHP=100;
    vampire->character.health.currentHP=90;
    check(resolveVampireBloodDrain(*vampire,victim,2,20).save==
        UNDEAD_EFFECT_RESISTED,"Blood Drain saving throw");
    randomSeed(91);
    const int before=victim.character.health.currentHP;
    const VampireBloodDrainResult blood = resolveVampireBloodDrain(
        *vampire,victim,2,1);
    check(blood.save==UNDEAD_EFFECT_APPLIED && blood.damage>=1 &&
        blood.damage<=6 && blood.healing==blood.damage &&
        victim.character.health.currentHP==before-blood.damage &&
        resolveVampireBloodDrain(*vampire,victim,2,1).damage==0,
        "Blood Drain damage, healing and once-per-turn limit");
    vampire->character.health.currentHP=99;
    check(beginVampireTurn(*vampire)==1 &&
        vampire->character.health.currentHP==100 &&
        !hasCondition(vampire->character,CONDITION_VAMPIRE_BLOOD_USED),
        "Fast Healing cap and turn reset");
    vampire->character.health.currentHP=80;
    check(applyCombatDamage(*vampire,5,DAMAGE_POSITIVE,true).damageApplied==5 &&
        hasCondition(vampire->character,CONDITION_VAMPIRE_HEAL_SUPPRESSED) &&
        beginVampireTurn(*vampire)==0 &&
        beginVampireTurn(*vampire)==5,
        "positive energy suppresses exactly next Fast Healing turn");
    check(mitigateVampirePhysicalDamage(*vampire,DAMAGE_SLASHING,12,false)==7 &&
        mitigateVampirePhysicalDamage(*vampire,DAMAGE_SLASHING,12,true)==12 &&
        mitigateVampirePhysicalDamage(*vampire,DAMAGE_FIRE,12,false)==12,
        "temporary DR 5/magic only reduces mundane physical damage");
    vampire->character.health.currentHP=80;
    check(applyCombatDamage(*vampire,10,DAMAGE_SLASHING,false).damageApplied==5 &&
        applyCombatDamage(*vampire,10,DAMAGE_SLASHING,true).damageApplied==10 &&
        applyCombatDamage(*vampire,10,DAMAGE_FIRE,false).damageApplied==10,
        "shared damage path applies DR only to mundane physical attacks");
    vampire->character.health.currentHP=99;
    const VampireBloodDrainResult capped = resolveVampireBloodDrain(
        *vampire,victim,2,1);
    check(capped.damage>=1 && capped.healing==1 &&
        vampire->character.health.currentHP==100,
        "Blood Drain never heals beyond maximum HP");
    vampire->character.magic.currentMP=0;
    check(vampire->monster->script==SCRIPT_SPELLCASTER &&
        vampire->character.equipment.equipped[SLOT_MELEE_WEAPON].itemID==
            ITEM_SLAM &&
        validateAbility(*vampire,&victim,ABILITY_BANE)==
            ABILITY_RESULT_NOT_ENOUGH_MP,
        "depleted Vampire has a natural melee fallback");
    addCondition(vampire->character,CONDITION_VAMPIRE_HEAL_SUPPRESSED,0,0);
    PersistentEntity saved{}; Entity restored{};
    check(packPersistentEntity(*vampire,saved) &&
        inflatePersistentEntity(saved,restored) &&
        hasCondition(restored.character,CONDITION_VAMPIRE_HEAL_SUPPRESSED) &&
        hasCondition(restored.character,CONDITION_VAMPIRE_BLOOD_USED) &&
        resolveVampireBloodDrain(restored,victim,2,1).damage==0,
        "Vampire turn state persists without duplicate Blood Drain");
    NetworkCharacterState transmitted{};
    transmitted.playerID = 0;
    transmitted.maxHP = 1;
    transmitted.conditionCount = 2;
    transmitted.conditions[0].type = CONDITION_VAMPIRE_HEAL_SUPPRESSED;
    transmitted.conditions[1].type = CONDITION_VAMPIRE_BLOOD_USED;
    uint8_t packet[NETWORK_MAX_PAYLOAD_SIZE] = {};
    size_t packetSize = 0;
    NetworkCharacterState received{};
    check(encodeNetworkCharacterState(transmitted,packet,sizeof(packet),
              packetSize) &&
        decodeNetworkCharacterState(packet,packetSize,received) &&
        received.conditionCount == 2 &&
        received.conditions[0].type == CONDITION_VAMPIRE_HEAL_SUPPRESSED &&
        received.conditions[1].type == CONDITION_VAMPIRE_BLOOD_USED,
        "Vampire turn state survives multiplayer condition encoding");
    vampire->character.health.currentHP=4;
    check(applyCombatDamage(*vampire,10,DAMAGE_POSITIVE,true).defeated &&
        beginVampireTurn(*vampire)==0,
        "Vampire defeat prevents resurrection");
}

void mummyLordAndEnergy() {
    floorRoom();
    Entity& victim = playerAt(5,4);
    Entity* lord = spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_MUMMY_LORD,4,4);
    check(lord && getEntityArmorClass(*lord)==23 &&
        isUndeadCreature(*lord) &&
        getAbilitySaveDC(*lord,*getAbility(ABILITY_BANE))==16,
        "Mummy Lord AC, undead type and Wisdom casting");
    check(resolveMummyDespair(*lord,victim,1,1)==UNDEAD_EFFECT_APPLIED &&
        resolveMummyDespair(*lord,victim,1,1)==UNDEAD_EFFECT_NONE &&
        hasCondition(victim.character,CONDITION_FRIGHTENED),
        "Mummy Lord Despair once per encounter");
    check(modifySupernaturalUndeadDamage(*lord,DAMAGE_FIRE,10,true)==15,
        "Mummy Lord fire vulnerability");
    lord->character.health.maxHP=100;
    lord->character.health.currentHP=30;
    const int initialMP=lord->character.magic.currentMP;
    randomSeed(117);
    const AbilityResolution heal = resolveAbility(*lord,lord,
        ABILITY_INFLICT_SERIOUS_WOUNDS);
    check(heal.result==ABILITY_RESULT_SUCCESS && heal.healing>0 &&
        lord->character.health.currentHP>30 &&
        lord->character.magic.currentMP<initialMP,
        "negative energy heals undead and consumes MP");
    Entity* skeleton = spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_SKELETON,4,5);
    check(skeleton != nullptr,"undead healing target spawn");
    skeleton->character.health.maxHP=30;
    skeleton->character.health.currentHP=5;
    const AbilityResolution allyHeal = resolveAbility(*lord,skeleton,
        ABILITY_INFLICT_SERIOUS_WOUNDS);
    check(allyHeal.result==ABILITY_RESULT_SUCCESS &&
        allyHeal.healing>0 &&
        skeleton->character.health.currentHP>5,
        "Mummy Lord heals wounded undead ally");
    removeCondition(victim.character,CONDITION_FRIGHTENED);
    victim.character.magic.currentMP=20;
    victim.character.magic.maxMP=20;
    const int lordBefore=lord->character.health.currentHP;
    const AbilityResolution positive = resolveAbility(victim,lord,
        ABILITY_CURE_LIGHT_WOUNDS);
    check(positive.result==ABILITY_RESULT_SUCCESS &&
        positive.healing==0 && positive.damage>0 &&
        lord->character.health.currentHP<lordBefore,
        "positive energy damages undead instead of healing it");
    check(getEnergyInteraction(DAMAGE_POSITIVE,CREATURE_UNDEAD)==
        EnergyInteraction::DAMAGE &&
        getEnergyInteraction(DAMAGE_NEGATIVE,CREATURE_UNDEAD)==
        EnergyInteraction::HEAL,
        "positive and negative energy undead interactions");
}
}

int main() {
    try {
        definitionsAndEncounters(); vampireAbilities(); mummyLordAndEnergy();
        std::cout << "PASS undead lords definitions, combat and persistence\n";
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
