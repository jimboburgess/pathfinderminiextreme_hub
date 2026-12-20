#include "characters/abilities.h"
#include "characters/conditions.h"
#include "data/entityspawn.h"
#include "data/entitytraits.h"
#include "data/game.h"
#include "dungeon/classicabilities.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/entitypersistence.h"
#include "dungeon/monsterscripts.h"
#include "graphics/display.h"
#include "graphics/messagelog.h"
#include "graphics/monstersprites.h"
#include "map/activemap.h"
#include <Arduino.h>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool condition,const char* description) {
    if (!condition) throw std::runtime_error(description);
}
void resetRoom() {
    gameState=GAME_DUNGEON;
    dungeon.currentRoom=0;
    dungeon.roomCount=1;
    dungeon.entities=dungeon.activeDungeonEntities;
    dungeon.entityCount=0;
    combat=Combat{};
    for (Entity& entity:dungeon.activeDungeonEntities) entity=Entity{};
    for (int y=0;y<ROOM_HEIGHT;++y)
        for (int x=0;x<ROOM_WIDTH;++x)
            dungeon.rooms[0].map.tiles[y][x]=TILE_FLOOR;
}
Entity& playerAt(int x,int y) {
    Entity* player=spawnEntity(dungeon.entities,dungeon.entityCount,
        ENTITY_PLAYER,x,y);
    check(player!=nullptr,"player spawns");
    player->character.team=TEAM_PLAYER;
    player->character.state=STATE_ALIVE;
    player->character.health={200,200};
    player->character.abilities={10,10,10,10,10,10};
    return *player;
}
Entity& monsterAt(MonsterID id,int x,int y) {
    Entity* monster=spawnMonster(dungeon.entities,dungeon.entityCount,id,x,y);
    check(monster!=nullptr,"monster spawns");
    monster->awareOfPlayer=true;
    monster->turn.movementRemaining=monster->character.speed;
    return *monster;
}
void definitionsAndPools() {
    check(MONSTER_DRIDER==60 && MONSTER_MANTICORE==61,
        "MonsterIDs append without moving prior IDs");
    const Monster* d=getMonster(MONSTER_DRIDER);
    const Monster* m=getMonster(MONSTER_MANTICORE);
    check(d && m && d->hitDice==9 && d->baseAttack==6 &&
        d->armorClass==22 && d->challengeRating==CR_SEVEN &&
        d->maxMP==24 && d->casterLevel==6 && d->arcaneUsesCharisma &&
        d->weapon==ITEM_LONGSWORD && d->rangedWeapon==ITEM_SHORTBOW &&
        d->poison.saveDC==18 && d->sprite==drider32x32 &&
        d->walkSprite && d->actionSprite && d->hitSprite &&
        monsterHasSpecialAbility(*d,ABILITY_POISON) &&
        monsterHasSpecialAbility(*d,ABILITY_WEB) &&
        monsterHasSpecialAbility(*d,ABILITY_LIGHTNING_BOLT) &&
        monsterHasSpecialAbility(*d,ABILITY_MAGIC_MISSILE) &&
        monsterHasSpecialAbility(*d,ABILITY_MAGE_ARMOR) &&
        monsterHasSpecialAbility(*d,ABILITY_SLOW),
        "Drider stats, weapons, spells, and traits");
    check(m->hitDice==6 && m->hitDieSides==10 && m->baseAttack==6 &&
        m->armorClass==17 && m->challengeRating==CR_FIVE &&
        m->speed==8 && m->sprite==manticore32x32 &&
        m->walkSprite && m->actionSprite && m->hitSprite,
        "Manticore stats and art");
    bool driderElite=false,driderBoss=false,manticoreElite=false;
    for (int level=1;level<=15;++level)
        for (uint32_t roll=0;roll<150;++roll) {
            const MonsterID ordinary=getThemedMonster(ENCOUNTER_SPIDER,
                0,level,DUNGEON_ENCOUNTER_NORMAL,roll);
            const MonsterID boss=getThemedBossMonster(ENCOUNTER_SPIDER,
                0,level,roll);
            check(level>=11 || (ordinary!=MONSTER_DRIDER &&
                boss!=MONSTER_DRIDER),"Drider level gate");
            check(level>=12 || ordinary!=MONSTER_MANTICORE,
                "Manticore level gate");
            driderElite |= ordinary==MONSTER_DRIDER;
            driderBoss |= boss==MONSTER_DRIDER;
            manticoreElite |= ordinary==MONSTER_MANTICORE;
        }
    check(driderElite && driderBoss && manticoreElite &&
        dungeonThemeContainsMonster(ENCOUNTER_SPIDER,MONSTER_DRIDER) &&
        dungeonThemeContainsMonster(ENCOUNTER_SPIDER,MONSTER_MANTICORE),
        "both monsters reachable in the existing encounter pools");
}
void driderSpellAndEquipment() {
    resetRoom();
    Entity& drider=monsterAt(MONSTER_DRIDER,2,5);
    playerAt(7,5);
    check(drider.character.equipment.equipped[SLOT_MELEE_WEAPON].itemID==
        ITEM_LONGSWORD && drider.character.equipment.equipped[
        SLOT_RANGED_WEAPON].itemID==ITEM_SHORTBOW &&
        drider.character.magic.currentMP==24 &&
        drider.character.abilities.charisma==16,
        "Drider spawns with both weapons and Charisma casting");
    const int before=drider.character.magic.currentMP;
    runMonsterScript(&drider);
    check(hasCondition(drider.character,CONDITION_MAGE_ARMOR) &&
        drider.character.magic.currentMP<before &&
        drider.turn.standardActionUsed,
        "Drider spends MP and action on defensive spell");
    PersistentEntity packed{};
    Entity restored{};
    check(packPersistentEntity(drider,packed) &&
        inflatePersistentEntity(packed,restored) &&
        restored.character.magic.currentMP==drider.character.magic.currentMP &&
        hasCondition(restored.character,CONDITION_MAGE_ARMOR) &&
        restored.character.equipment.equipped[SLOT_RANGED_WEAPON].itemID==
            ITEM_SHORTBOW,"Drider spell state and equipment persist");
    Entity* target=nullptr;
    for (uint8_t i=0;i<dungeon.entityCount;++i)
        if (dungeon.entities[i].type==ENTITY_PLAYER)
            target=&dungeon.entities[i];
    check(target!=nullptr,"spell target exists");
    drider.turn.standardActionUsed=false;
    runMonsterScript(&drider);
    check(drider.turn.standardActionUsed &&
        hasCondition(drider.character,CONDITION_DRIDER_WEB_COOLDOWN),
        "Drider uses existing Web after Mage Armor");
    check(packPersistentEntity(drider,packed) &&
        inflatePersistentEntity(packed,restored) &&
        hasCondition(restored.character,CONDITION_DRIDER_WEB_COOLDOWN),
        "Drider Web cooldown survives room persistence");
    addCondition(target->character,CONDITION_SLOWED,0,3);
    drider.turn.standardActionUsed=false;
    runMonsterScript(&drider);
    check(drider.turn.standardActionUsed &&
        std::strstr(getGameMessage(),"Drider casts Lightning Bolt!")!=nullptr,
        "Drider AI casts Lightning Bolt and identifies it explicitly");
    resetRoom();
    Entity& melee=monsterAt(MONSTER_DRIDER,2,5);
    Entity& victim=playerAt(4,5);
    beginMonsterAttack(&melee,&victim,COMBAT_ATTACK_MELEE);
    check(combat.monsterPoisonousBite &&
        std::strstr(getGameMessage(),"Drider uses Poisonous Bite!")!=nullptr,
        "unpoisoned adjacent target receives explicit bite attack");
    combat.monsterAttackPhase=MONSTER_ATTACK_NONE;
    melee.turn.standardActionUsed=false;
    addCondition(victim.character,CONDITION_POISONED,0,3);
    beginMonsterAttack(&melee,&victim,COMBAT_ATTACK_MELEE);
    check(!combat.monsterPoisonousBite,
        "longsword fallback does not reapply bite poison");
}
void manticoreVolley() {
    resetRoom();
    Entity& monster=monsterAt(MONSTER_MANTICORE,2,5);
    Entity& first=playerAt(7,5);
    Entity& second=playerAt(7,7);
    check(manticoreSpikesRemaining(monster)==24 &&
        canManticoreSpikeTarget(monster,first) &&
        canManticoreSpikeTarget(monster,second),
        "two distinct targets eligible within range six");
    check(beginManticoreVolley(monster,first)==6 &&
        monster.turn.standardActionUsed &&
        manticoreSpikesRemaining(monster)==18 &&
        hasCondition(monster.character,
            CONDITION_MANTICORE_VOLLEY_COOLDOWN),
        "one standard action reserves six finite spikes");
    const AbilityVisualEvent visual=getLastAbilityVisualEvent();
    check(visual.animation==ANIM_MANTICORE_VOLLEY &&
        visual.sourceX==monster.x && visual.targetX==first.x,
        "physical volley visual records source and target");
    replayAbilityVisualEvent(visual);
    check(getLastAbilityVisualEvent().serial==visual.serial,
        "visual event replays without changing network serial");
    check(beginManticoreVolley(monster,first)==0,
        "cannot take a second standard action");
    PersistentEntity cooldownPacked{};
    Entity cooldownRestored{};
    check(packPersistentEntity(monster,cooldownPacked) &&
        inflatePersistentEntity(cooldownPacked,cooldownRestored) &&
        manticoreSpikesRemaining(cooldownRestored)==18 &&
        hasCondition(cooldownRestored.character,
            CONDITION_MANTICORE_VOLLEY_COOLDOWN),
        "ammunition and active cooldown survive room persistence");
    for (int turn=0;turn<3;++turn) {
        processConditionsAtTurnStart(monster.character);
        check(hasCondition(monster.character,
            CONDITION_MANTICORE_VOLLEY_COOLDOWN),
            "three full turns of volley cooldown");
    }
    processConditionsAtTurnStart(monster.character);
    check(!hasCondition(monster.character,
        CONDITION_MANTICORE_VOLLEY_COOLDOWN),
        "volley cooldown expires on fourth later turn");
    const int firstHP=first.character.health.currentHP;
    const ManticoreSpikeResult hit=resolveManticoreSpike(monster,first,
        20,20,6);
    const ManticoreSpikeResult miss=resolveManticoreSpike(monster,second,
        1,1,1);
    check(hit.attempted && hit.hit && hit.damage>=6 &&
        first.character.health.currentHP==firstHP-hit.damage &&
        miss.attempted && !miss.hit,
        "individual ranged attacks resolve hit and miss independently");
    const AreaFlashTile impactTiles[]={{static_cast<int8_t>(first.x),
        static_cast<int8_t>(first.y)}};
    playManticoreVolleyVisual(monster.x,monster.y,first.x,first.y,
        impactTiles,1);
    const AbilityVisualEvent impact=getLastAbilityVisualEvent();
    check(impact.animation==ANIM_MANTICORE_VOLLEY &&
        impact.tileCount==1 && impact.tiles[0].x==first.x,
        "successful spike impact is encoded in multiplayer visual event");
    replayAbilityVisualEvent(impact);
    check(getLastAbilityVisualEvent().serial==impact.serial,
        "impact event replays without duplicate serial");
    for (int y=3;y<=8;++y)
        dungeon.rooms[0].map.tiles[y][5]=TILE_WALL;
    check(!canManticoreSpikeTarget(monster,first),
        "walls prevent spike line of sight");
    for (int y=3;y<=8;++y)
        dungeon.rooms[0].map.tiles[y][5]=TILE_FLOOR;
    PersistentEntity packed{};
    Entity restored{};
    check(packPersistentEntity(monster,packed) &&
        inflatePersistentEntity(packed,restored) &&
        manticoreSpikesRemaining(restored)==18,
        "ammunition and cooldown survive room persistence");
    for (int volley=1;volley<4;++volley) {
        removeCondition(monster.character,
            CONDITION_MANTICORE_VOLLEY_COOLDOWN);
        monster.turn.standardActionUsed=false;
        check(beginManticoreVolley(monster,first)==6,
            "remaining volley is available after cooldown");
    }
    check(manticoreSpikesRemaining(monster)==0,
        "24 spikes exhaust after exactly four volleys");
    removeCondition(monster.character,
        CONDITION_MANTICORE_VOLLEY_COOLDOWN);
    monster.turn.standardActionUsed=false;
    check(beginManticoreVolley(monster,first)==0,
        "exhausted Manticore cannot generate more spikes");
}
void nativeMessagesAndAction() {
    resetRoom();
    Entity& monster=monsterAt(MONSTER_MANTICORE,2,5);
    playerAt(7,5);
    combat.active=true;
    combat.phase=COMBAT_TURN;
    runMonsterScript(&monster);
    check(combat.manticoreVolleyActive &&
        monster.turn.standardActionUsed &&
        std::strstr(getGameMessage(),"Tail Spike Volley")!=nullptr,
        "AI announces one standard-action volley");
    monster.turn.monsterState=MONSTER_ACTION;
    combat.manticoreVolleyStepAt=millis()-350;
    runMonsterTurn(&monster);
    check(combat.manticoreVolleyIndex==1 &&
        std::strstr(getGameMessage(),"Manticore spike 1")!=nullptr,
        "individual native spike result is presented");
    resetRoom();
    Entity& melee=monsterAt(MONSTER_MANTICORE,2,5);
    Entity& target=playerAt(4,5);
    beginMonsterAttack(&melee,&target,COMBAT_ATTACK_MELEE);
    check(std::strstr(getGameMessage(),"Manticore uses Claws!")!=nullptr,
        "melee uses 2d4 claw attack against healthy target");
    combat.monsterAttackPhase=MONSTER_ATTACK_NONE;
    melee.turn.standardActionUsed=false;
    target.character.health.currentHP=50;
    beginMonsterAttack(&melee,&target,COMBAT_ATTACK_MELEE);
    check(std::strstr(getGameMessage(),"Manticore attack")!=nullptr,
        "melee falls back to 1d8 bite against injured target");
    resetRoom();
    Entity& depleted=monsterAt(MONSTER_MANTICORE,2,5);
    playerAt(7,5);
    Condition* reserve=getCondition(depleted.character,
        CONDITION_MANTICORE_SPIKES);
    check(reserve!=nullptr,"spike reserve exists");
    reserve->value=1;
    combat.active=true;
    combat.phase=COMBAT_TURN;
    runMonsterScript(&depleted);
    check(combat.manticoreVolleyCount==1 &&
        manticoreSpikesRemaining(depleted)==0,
        "final volley uses only its remaining spike");
    depleted.turn.monsterState=MONSTER_ACTION;
    combat.manticoreVolleyStepAt=millis()-350;
    runMonsterTurn(&depleted);
    check(combat.manticoreExhaustedPending &&
        std::strstr(getGameMessage(),"Manticore spike 1")!=nullptr,
        "final spike result remains visible before depletion notice");
    combat.manticoreVolleyStepAt=millis()-600;
    runMonsterTurn(&depleted);
    check(!combat.manticoreVolleyActive &&
        std::strstr(getGameMessage(),"The Manticore has")!=nullptr,
        "depletion notice follows final strike without another action");
}
}
int main() {
    try {
        randomSeed(61);
        definitionsAndPools();
        driderSpellAndEquipment();
        manticoreVolley();
        nativeMessagesAndAction();
        std::cout<<"Drider and Manticore focused tests passed.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr<<"FAILED: "<<e.what()<<'\n';
        return 1;
    }
}
