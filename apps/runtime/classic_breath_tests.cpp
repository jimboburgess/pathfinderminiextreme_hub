#include "characters/conditions.h"
#include "data/entityspawn.h"
#include "data/game.h"
#include "dungeon/abilityresolver.h"
#include "dungeon/classicabilities.h"
#include "dungeon/combat.h"
#include "dungeon/dungeon.h"
#include "dungeon/dungeonthemes.h"
#include "dungeon/monsters.h"
#include "graphics/display.h"
#include "graphics/monstersprites.h"
#include "multiplayer/network_protocol.h"
#include <iostream>
#include <stdexcept>

static void check(bool good,const char* what) { if(!good) throw std::runtime_error(what); }
static void room() {
    gameState=GAME_DUNGEON; dungeon.currentRoom=0; dungeon.roomCount=1;
    dungeon.entities=dungeon.activeDungeonEntities; dungeon.entityCount=0;
    for(Entity& e:dungeon.activeDungeonEntities)e=Entity{};
    for(int y=0;y<ROOM_HEIGHT;++y)for(int x=0;x<ROOM_WIDTH;++x)
        dungeon.rooms[0].map.tiles[y][x]=TILE_FLOOR;
}
static Entity& playerAt(int x,int y) {
    Entity* e=spawnEntity(dungeon.entities,dungeon.entityCount,ENTITY_PLAYER,x,y);
    check(e,"player spawn"); e->character.team=TEAM_PLAYER;
    e->character.state=STATE_ALIVE; e->character.health={200,200};
    e->character.abilities={10,10,10,10,10,10};return *e;
}
static Entity& monster(MonsterID id) {
    Entity* e=spawnMonster(dungeon.entities,dungeon.entityCount,id,3,4);
    check(e,"monster spawn");
    e->turn.movementRemaining=e->character.speed;
    return *e;
}
int main() {
 try {
    check(MONSTER_MANTICORE==61 && MONSTER_CHIMERA==62 && MONSTER_GORGON==63,
        "stable appended monster IDs");
    const Monster* c=getMonster(MONSTER_CHIMERA),*g=getMonster(MONSTER_GORGON);
    check(c&&g&&c->hitDice==9&&c->baseAttack==9&&c->armorClass==19&&
        c->challengeRating==CR_SEVEN&&c->sprite==chimera32x32&&
        c->walkSprite&&c->actionSprite&&c->hitSprite&&
        g->hitDice==12&&g->baseAttack==12&&g->armorClass==20&&
        g->challengeRating==CR_EIGHT&&g->sprite==gorgon32x32&&
        g->walkSprite&&g->actionSprite&&g->hitSprite,"stats and art");
    check(classicNaturalAttackProfile(MONSTER_CHIMERA,1).dice==2&&
        classicNaturalAttackProfile(MONSTER_CHIMERA,1).sides==6&&
        classicNaturalAttackProfile(MONSTER_CHIMERA,2).sides==8&&
        classicNaturalAttackProfile(MONSTER_CHIMERA,3).claws&&
        gorgonGoreStrengthBonus(6)==9,"natural attack profiles");
    room();Entity& clawing=monster(MONSTER_CHIMERA);
    Entity& nearTarget=playerAt(5,4);
    combat=Combat{};
    beginMonsterAttack(&clawing,&nearTarget,COMBAT_ATTACK_MELEE);
    check(combat.monsterIterativeAttackCount==4&&
        clawing.turn.standardActionUsed,"stationary natural full attack consumes one action");
    room();Entity& moved=monster(MONSTER_CHIMERA);
    Entity& movedTarget=playerAt(5,4);
    moved.turn.moveActionUsed=true;
    combat=Combat{};
    beginMonsterAttack(&moved,&movedTarget,COMBAT_ATTACK_MELEE);
    check(combat.monsterIterativeAttackCount==1,
        "moving Chimera gets only one natural strike");
    bool cElite=false,cBoss=false,gElite=false,gBoss=false;
    for(int level=1;level<=20;++level)for(unsigned roll=0;roll<120;++roll){
        const MonsterID elite=getThemedMonster(ENCOUNTER_SPIDER,0,level,
            DUNGEON_ENCOUNTER_NORMAL,roll);
        const MonsterID escort=getThemedMonster(ENCOUNTER_SPIDER,1,level,
            DUNGEON_ENCOUNTER_NORMAL,roll);
        const MonsterID boss=getThemedBossMonster(ENCOUNTER_SPIDER,0,level,roll);
        check(level>=13||(elite!=MONSTER_CHIMERA&&boss!=MONSTER_CHIMERA),
            "Chimera level gate");
        check(level>=14||(elite!=MONSTER_GORGON&&boss!=MONSTER_GORGON),
            "Gorgon level gate");
        check(escort!=MONSTER_CHIMERA&&escort!=MONSTER_GORGON,
            "one breath specialist per encounter");
        cElite|=elite==MONSTER_CHIMERA;cBoss|=boss==MONSTER_CHIMERA;
        gElite|=elite==MONSTER_GORGON;gBoss|=boss==MONSTER_GORGON;
    }
    check(cElite&&cBoss&&gElite&&gBoss,"elite and boss selection");
    room();Entity& chimera=monster(MONSTER_CHIMERA);
    Entity& a=playerAt(7,4);Entity& b=playerAt(7,5);
    check(selectMonsterBreathDirection(chimera,dungeon.entities,
        dungeon.entityCount)==DIR_EAST,"AI selects multi-target cone");
    check(beginMonsterBreath(chimera,DIR_EAST),"breath starts");
    const AbilityVisualEvent visual=getLastAbilityVisualEvent();
    check(visual.animation==ANIM_CHIMERA_BREATH&&visual.tileCount==0&&
        visual.sourceX==chimera.x&&visual.sourceY==chimera.y&&
        visual.targetX==DIR_EAST&&visual.type==SPELL_VISUAL_AREA,
        "compact synchronized visual event");
    check(!beginMonsterBreath(chimera,DIR_EAST),"one standard action");
    const auto hit=resolveMonsterBreathTarget(chimera,a,DIR_EAST,1,48);
    const auto save=resolveMonsterBreathTarget(chimera,b,DIR_EAST,20,48);
    check(hit.affected&&!hit.saved&&hit.damage==48&&
        save.affected&&save.saved&&save.damage==24,"6d8 fire and Reflex half");
    chimera.turn.standardActionUsed=false;
    for(int i=0;i<4;++i){processConditionsAtTurnStart(chimera.character);
        check(!beginMonsterBreath(chimera,DIR_EAST),"four-turn cooldown");}
    processConditionsAtTurnStart(chimera.character);
    check(beginMonsterBreath(chimera,DIR_EAST),"breath cooldown ends");
    room();Entity& blocked=monster(MONSTER_CHIMERA);Entity& victim=playerAt(7,4);
    for(int y=0;y<ROOM_HEIGHT;++y)dungeon.rooms[0].map.tiles[y][6]=TILE_WALL;
    check(selectMonsterBreathDirection(blocked,dungeon.entities,
        dungeon.entityCount)<0,"walls block cone selection");
    check(!resolveMonsterBreathTarget(blocked,victim,DIR_EAST,1,48).affected,
        "walls block damage");
    room();Entity& gorgon=monster(MONSTER_GORGON);Entity& target=playerAt(7,4);
    check(beginMonsterBreath(gorgon,DIR_EAST),"petrifying breath starts");
    check(getLastAbilityVisualEvent().animation==ANIM_GORGON_BREATH,
        "petrifying visual event");
    const auto partial=resolveMonsterBreathTarget(gorgon,target,DIR_EAST,1,0);
    check(partial.partial&&hasCondition(target.character,
        CONDITION_PARTIAL_PETRIFICATION),"failed Fortitude causes partial");
    gorgon.turn.standardActionUsed=false;
    for(int i=0;i<4;++i)processConditionsAtTurnStart(gorgon.character);
    check(!beginMonsterBreath(gorgon,DIR_EAST),"gorgon cooldown");
    processConditionsAtTurnStart(gorgon.character);
    check(beginMonsterBreath(gorgon,DIR_EAST),"gorgon breath ready");
    const auto full=resolveMonsterBreathTarget(gorgon,target,DIR_EAST,1,0);
    check(full.full&&!canCharacterAct(target.character),"second failure full");
    target.character.abilities.constitution=1;
    processConditionsAtTurnStart(target.character);
    processConditionsAtTurnStart(target.character);
    check(canCharacterAct(target.character)&&hasCondition(target.character,
        CONDITION_PETRIFICATION_IMMUNE),"automatic recovery and immunity");
    const auto immune=resolveMonsterBreathTarget(gorgon,target,DIR_EAST,1,0);
    check(!immune.full&&!immune.partial,"immunity blocks reapplication");
    std::cout<<"Classic breath tests passed\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
