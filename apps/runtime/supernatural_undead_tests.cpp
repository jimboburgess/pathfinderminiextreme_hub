#include "characters/conditions.h"
#include "characters/abilities.h"
#include "characters/items.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "data/game.h"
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
void check(bool good, const char* message) {
    if (!good) throw std::runtime_error(message);
}

void roomFloor() {
    gameState = GAME_DUNGEON;
    dungeon.entities = dungeon.activeDungeonEntities;
    dungeon.entityCount = 0;
    dungeon.roomCount = 1;
    dungeon.currentRoom = 0;
    for (int y = 0; y < ROOM_HEIGHT; ++y)
        for (int x = 0; x < ROOM_WIDTH; ++x)
            dungeon.rooms[0].map.tiles[y][x] = TILE_FLOOR;
}

Entity& livingPlayer(uint8_t x, uint8_t y) {
    Entity& entity = dungeon.entities[dungeon.entityCount++];
    entity = Entity{};
    entity.active = true;
    entity.type = ENTITY_PLAYER;
    entity.x = x; entity.y = y;
    entity.character.team = TEAM_PLAYER;
    entity.character.state = STATE_ALIVE;
    entity.character.characterClass = CLASS_FIGHTER;
    entity.character.level = 8;
    entity.character.abilities = {14,14,12,10,10,10};
    entity.character.health.currentHP = 100;
    entity.character.health.maxHP = 100;
    return entity;
}

void definitionsAndLevels() {
    struct Row { MonsterID id; uint8_t level, hd, bab, ac, speed;
        ChallengeRating cr; ItemID weapon; const uint16_t* sprite; };
    const Row rows[] = {
        {MONSTER_GHAST,5,4,3,16,6,CR_THREE,ITEM_CLAWS,ghast16x16},
        {MONSTER_MUMMY,7,8,6,20,4,CR_FIVE,ITEM_SLAM,mummy16x16},
        {MONSTER_WRAITH,8,5,3,18,8,CR_FIVE,ITEM_SPECTRAL_TOUCH,wraith16x16}
    };
    for (const Row& row : rows) {
        const Monster* monster = getMonster(row.id);
        check(monster && monster->hitDice == row.hd &&
            monster->baseAttack == row.bab && monster->armorClass == row.ac &&
            monster->speed == row.speed && monster->challengeRating == row.cr &&
            monster->weapon == row.weapon && monster->sprite == row.sprite &&
            monster->creatureType == CREATURE_UNDEAD, "C2 definition");
        roomFloor();
        randomSeed(2026 + row.id);
        Entity* spawned = spawnMonster(dungeon.entities, dungeon.entityCount,
            row.id, 4, 4);
        check(spawned && spawned->character.health.maxHP >= row.hd &&
            spawned->character.health.maxHP <= 8 * row.hd &&
            getEntityArmorClass(*spawned) == row.ac,
            "C2 effective AC and zero-CON HP");
        PersistentEntity saved{}; Entity restored{};
        check(packPersistentEntity(*spawned, saved) &&
            inflatePersistentEntity(saved, restored) &&
            restored.monsterID == row.id, "C2 stable persistence");
        for (uint8_t level = 1; level < row.level; ++level)
            for (uint32_t roll = 0; roll < 100; ++roll)
                for (uint8_t slot = 0; slot < 2; ++slot)
                    check(getThemedMonster(ENCOUNTER_UNDEAD,slot,level,
                        DUNGEON_ENCOUNTER_NORMAL,roll) != row.id,
                        "C2 minimum dungeon level");
    }
    bool ghast = false, mummy = false, wraith = false;
    for (uint32_t roll = 0; roll < 1024; ++roll) {
        const MonsterID id = getThemedMonster(ENCOUNTER_UNDEAD,1,8,
            DUNGEON_ENCOUNTER_NORMAL,roll);
        ghast |= id == MONSTER_GHAST;
        mummy |= id == MONSTER_MUMMY;
        wraith |= id == MONSTER_WRAITH;
        check(dungeonThemeContainsMonster(ENCOUNTER_UNDEAD,id),
            "same-theme regular encounter");
        const MonsterID front = getThemedMonster(ENCOUNTER_UNDEAD,0,8,
            DUNGEON_ENCOUNTER_NORMAL,roll);
        check(front != MONSTER_GHAST && front != MONSTER_WRAITH,
            "one Ghast or Wraith per ordinary room");
    }
    check(ghast && mummy && wraith, "C2 selection opportunities");
    check(getThemedBossMonster(ENCOUNTER_UNDEAD,0,1,0)==
        MONSTER_SKELETON_MAGE,"introductory boss preserved");
    bool mummyBoss = false;
    for (uint32_t roll = 0; roll < 64; ++roll) {
        const MonsterID boss = getThemedBossMonster(ENCOUNTER_UNDEAD,0,7,roll);
        mummyBoss |= boss == MONSTER_MUMMY;
        for (uint8_t escort = 1; escort < 3; ++escort) {
            const MonsterID id = getThemedBossMonster(
                ENCOUNTER_UNDEAD,escort,7,roll);
            check(dungeonThemeContainsMonster(ENCOUNTER_UNDEAD,id) &&
                id != MONSTER_MUMMY,"one designated undead boss with escorts");
        }
    }
    check(mummyBoss,"intermediate Mummy boss");
}

void contactAndConditions() {
    for (MonsterID id : {MONSTER_GHOUL,MONSTER_GHAST,
                         MONSTER_WIGHT,MONSTER_WRAITH}) {
        roomFloor();
        Entity& victim = livingPlayer(5,4);
        Entity* attacker = spawnMonster(dungeon.entities,dungeon.entityCount,
            id,4,4);
        check(attacker,"contact source");
        const ConditionType condition = id == MONSTER_GHOUL ||
            id == MONSTER_GHAST ? CONDITION_PARALYZED : CONDITION_LIFE_DRAIN;
        check(resolveUndeadContact(*attacker,victim,0,1)==
            UNDEAD_EFFECT_NONE && !hasCondition(victim.character,condition),
            "contact requires damaging hit");
        check(resolveUndeadContact(*attacker,victim,2,20)==
            UNDEAD_EFFECT_RESISTED && !hasCondition(victim.character,condition),
            "successful Fortitude save");
        randomSeed(37);
        check(resolveUndeadContact(*attacker,victim,2,1)==
            UNDEAD_EFFECT_APPLIED && hasCondition(victim.character,condition),
            "failed Fortitude save applies effect");
        const int rounds = getCondition(victim.character,condition)->roundsRemaining;
        check(rounds>=1 && rounds<=3,"contact duration");
        if (condition==CONDITION_PARALYZED)
            check(!canCharacterAct(victim.character) &&
                resolveUndeadContact(*attacker,victim,2,1)==UNDEAD_EFFECT_NONE &&
                getCondition(victim.character,condition)->roundsRemaining==rounds,
                "paralysis blocks actions without duration stacking");
        else check(getConditionAttackModifier(victim.character)==-2 &&
            getConditionSaveModifier(victim.character)==-2,
            "Life Drain penalties");
        for (int n=0;n<3;++n) tickConditions(victim.character);
        check(!hasCondition(victim.character,condition),"contact expiry");
        victim.character.creatureType = CREATURE_SKELETON;
        check(resolveUndeadContact(*attacker,victim,2,1)==
            UNDEAD_EFFECT_IMMUNE,"undead contact immunity");
    }
}

void stenchAndDespair() {
    roomFloor();
    Entity& victim=livingPlayer(5,4);
    Entity* ghast=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_GHAST,4,4);
    check(resolveGhastStench(*ghast,victim,1,20)==UNDEAD_EFFECT_RESISTED &&
        resolveGhastStench(*ghast,victim,1,1)==UNDEAD_EFFECT_NONE,
        "Ghast save grants per-source immunity");
    check(resolveGhastStench(*ghast,victim,2,1)==UNDEAD_EFFECT_APPLIED &&
        hasCondition(victim.character,CONDITION_SICKENED) &&
        getConditionAttackModifier(victim.character)==-2 &&
        getConditionDamageModifier(victim.character)==-2 &&
        getConditionSaveModifier(victim.character)==-2,
        "Sickened penalties");
    check(resolveGhastStench(*ghast,victim,3,1)==UNDEAD_EFFECT_APPLIED &&
        hasUndeadSourceSave(victim.character,CONDITION_STENCH_RESOLVED,1) &&
        hasUndeadSourceSave(victim.character,CONDITION_STENCH_RESOLVED,2) &&
        hasUndeadSourceSave(victim.character,CONDITION_STENCH_RESOLVED,3) &&
        getConditionAttackModifier(victim.character)==-2,
        "overlapping stench does not stack");
    victim.x=8;
    check(resolveGhastStench(*ghast,victim,4,1)==UNDEAD_EFFECT_NONE,
        "Stench radius is two tiles");
    victim.x=5;
    Entity* mummy=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_MUMMY,4,5);
    check(resolveMummyDespair(*mummy,victim,2,20)==UNDEAD_EFFECT_RESISTED &&
        resolveMummyDespair(*mummy,victim,2,1)==UNDEAD_EFFECT_NONE,
        "one Despair save per Mummy");
    check(resolveMummyDespair(*mummy,victim,3,1)==UNDEAD_EFFECT_APPLIED &&
        hasCondition(victim.character,CONDITION_FRIGHTENED) &&
        !canCharacterAct(victim.character),"Despair fear and action economy");
    // Monster room payloads preserve condition slots across room changes;
    // player condition slots use the existing character save/snapshot path.
    addCondition(mummy->character,CONDITION_STENCH_RESOLVED,2,0);
    addCondition(mummy->character,CONDITION_DESPAIR_RESOLVED,4,0);
    PersistentEntity saved{}; Entity restored{};
    check(packPersistentEntity(*mummy,saved) &&
        inflatePersistentEntity(saved,restored) &&
        hasUndeadSourceSave(restored.character,CONDITION_STENCH_RESOLVED,1) &&
        hasUndeadSourceSave(restored.character,CONDITION_DESPAIR_RESOLVED,2) &&
        hasUndeadSourceSave(victim.character,CONDITION_STENCH_RESOLVED,1) &&
        resolveGhastStench(*ghast,victim,1,1)==UNDEAD_EFFECT_NONE &&
        resolveMummyDespair(*mummy,victim,2,1)==UNDEAD_EFFECT_NONE,
        "per-source saves survive room persistence");
    NetworkCharacterState transmitted{};
    transmitted.playerID = 0;
    transmitted.maxHP = 1;
    transmitted.conditionCount = 2;
    transmitted.conditions[0].type = CONDITION_STENCH_RESOLVED;
    transmitted.conditions[0].value = 2;
    transmitted.conditions[1].type = CONDITION_DESPAIR_RESOLVED;
    transmitted.conditions[1].value = 4;
    uint8_t packet[NETWORK_MAX_PAYLOAD_SIZE] = {};
    size_t packetSize = 0;
    NetworkCharacterState received{};
    check(encodeNetworkCharacterState(transmitted,packet,sizeof(packet),
              packetSize) &&
          decodeNetworkCharacterState(packet,packetSize,received) &&
          received.conditionCount == 2 &&
          received.conditions[0].type == CONDITION_STENCH_RESOLVED &&
          received.conditions[0].value == 2 &&
          received.conditions[1].type == CONDITION_DESPAIR_RESOLVED &&
          received.conditions[1].value == 4,
          "per-source saves survive multiplayer character encoding");
    victim.character.creatureType=CREATURE_UNDEAD;
    check(resolveGhastStench(*ghast,victim,5,1)==UNDEAD_EFFECT_IMMUNE &&
        resolveMummyDespair(*mummy,victim,5,1)==UNDEAD_EFFECT_IMMUNE,
        "undead aura immunity");
}

void damageRules() {
    roomFloor();
    Entity* mummy=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_MUMMY,4,4);
    check(modifySupernaturalUndeadDamage(*mummy,DAMAGE_FIRE,10,true)==15 &&
        modifySupernaturalUndeadDamage(*mummy,DAMAGE_COLD,10,true)==10,
        "Mummy fire vulnerability");
    mummy->character.health.currentHP=50;
    mummy->character.health.maxHP=50;
    check(applyCombatDamage(*mummy,10,DAMAGE_FIRE,true).damageApplied==15,
        "shared spell fire vulnerability");
    mummy->character.health.currentHP=10;
    check(applyCombatDamage(*mummy,8,DAMAGE_FIRE,true).defeated &&
        mummy->character.state==STATE_DEAD,
        "Mummy combat defeat completes through shared damage path");
    Entity* wraith=spawnMonster(dungeon.entities,dungeon.entityCount,
        MONSTER_WRAITH,5,4);
    check(modifySupernaturalUndeadDamage(*wraith,DAMAGE_SLASHING,10,false)==0 &&
        modifySupernaturalUndeadDamage(*wraith,DAMAGE_SLASHING,10,true)==5 &&
        modifySupernaturalUndeadDamage(*wraith,DAMAGE_FIRE,10,true)==5 &&
        modifySupernaturalUndeadDamage(*wraith,DAMAGE_FORCE,10,true)==10 &&
        modifySupernaturalUndeadDamage(*wraith,DAMAGE_POSITIVE,10,true)==10,
        "Wraith mundane/magic/force/positive damage");
    wraith->character.health.currentHP=50;
    wraith->character.health.maxHP=50;
    check(applyCombatDamage(*wraith,10,DAMAGE_FIRE,true).damageApplied==5 &&
        applyCombatDamage(*wraith,10,DAMAGE_FORCE,true).damageApplied==10 &&
        applyCombatDamage(*wraith,10,DAMAGE_POSITIVE,true).damageApplied==10,
        "shared spell damage path");
    Entity& armored = livingPlayer(6,4);
    armored.character.equipment.equipped[SLOT_ARMOR] =
        makeItemInstance(ITEM_CHAINMAIL);
    check(getWeapon(ITEM_SPECTRAL_TOUCH)->damageType==DAMAGE_NEGATIVE &&
        supernaturalAttackTargetAC(*wraith,armored)==
            getTouchArmorClass(armored.character) &&
        getTouchArmorClass(armored.character) <
            getArmorClass(armored.character),
        "spectral attack uses existing touch AC rules");
    // Fighter and Rogue have the existing +1 weapon purchase path; Wizard
    // and Cleric have force and positive-energy spells respectively.
    ItemInstance magical{};
    check(tryMakeMagicEquipment(ITEM_LONGSWORD,1,WEAPON_PROPERTY_NONE,
              magical) && magical.enhancementBonus==1 &&
          getItemMagicalValue(magical)==2000 &&
          modifySupernaturalUndeadDamage(*wraith,DAMAGE_SLASHING,8,true)==4,
          "magical manufactured weapon exists");
    check(getAbility(ABILITY_MAGIC_MISSILE)->effects[0].damageType==
              DAMAGE_FORCE &&
          getAbility(ABILITY_DISRUPT_UNDEAD)->effects[0].damageType==
              DAMAGE_POSITIVE,
          "Wizard and Cleric have existing Wraith damage spells");
}
}

int main() {
    try {
        definitionsAndLevels(); contactAndConditions();
        stenchAndDespair(); damageRules();
        std::cout << "PASS supernatural undead definitions, saves, auras and damage\n";
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
