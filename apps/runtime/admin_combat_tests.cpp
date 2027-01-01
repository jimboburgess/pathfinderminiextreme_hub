#include "runtime.h"
#include "controller_slots.h"
#include "native_rooms.h"
#include "data/game.h"
#include "data/entityspawn.h"
#include "characters/charactercreation.h"
#include "dungeon/combat.h"
#include <Arduino.h>
#include <iostream>
#include <stdexcept>
using namespace pfme::runtime;
namespace {void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}}
int main(){try{
    initializeControllers(191,true);
    ControllerState state;
    check(bindController(0,state)&&selectController(0),"controller bound");
    gameState=GAME_DUNGEON;dungeon.runActive=true;dungeon.roomCount=1;
    auto& room=dungeon.rooms[0];room.type=ROOM_COMBAT;room.puzzleType=PUZZLE_NONE;
    for(unsigned y=0;y<ROOM_HEIGHT;++y)for(unsigned x=0;x<ROOM_WIDTH;++x)
        room.map.tiles[y][x]=x&&y&&x+1<ROOM_WIDTH&&y+1<ROOM_HEIGHT?TILE_FLOOR:TILE_WALL;
    createCharacter(player,CLASS_FIGHTER);setCharacterName(player,"Inspector");
    dungeon.currentRoom=0;
    check(travelNativeRoom(dungeon,ENTRY_START),"entered room");
    Entity* hero=nativeActor(0);
    Entity* monster=spawnMonster(dungeon.entities,dungeon.entityCount,MONSTER_LESSER_GRAY_OOZE,5,5);
    check(hero&&monster,"fixture entities");
    monster->awareOfPlayer=true;saveNativeRoomView(dungeon);
    startCombat();
    check(combat.active&&combat.encounterSerial!=0,"real combat assigns encounter identity");
    combat=Combat{};monster->awareOfPlayer=false;
    combat=Combat{};combat.active=true;combat.phase=COMBAT_TURN;
    combat.encounterSerial=91;combat.combatRound=2;
    combat.combatantCount=2;combat.initiativeOrder[0]=monster;combat.initiativeOrder[1]=hero;
    combat.currentTurnIndex=0;resetActions(monster);
    AdminCombatView view;AdminAiView ai;std::string error;
    check(adminCombat(0,view,error)&&view.active&&view.encounter==91&&view.round==2&&
          view.actorMonster&&view.order.size()==2&&view.order[0].monster&&view.order[1].entityId=="p:0",
          "authoritative round and initiative inspection");
    ControllerState unrelated;
    check(bindController(1,unrelated),"unrelated controller bound");
    AdminCombatView otherWorld;
    check(adminCombat(1,otherWorld,error)&&!otherWorld.active&&otherWorld.order.empty()&&
          otherWorld.events.empty(),
          "other party cannot inherit combat diagnostics");
    check(adminCombat(0,view,error)&&view.active,"inspected party restored");
    const std::string monsterId=view.actorId;
    check(adminCombatMonster(0,monsterId,ai,error)&&ai.available&&ai.monsterId==MONSTER_LESSER_GRAY_OOZE&&
          !ai.aware&&ai.targetValid&&ai.distance>=0&&ai.detectionRange==COMBAT_DETECTION_RANGE,
          "unaware ooze and target diagnostics");
    check(!adminCombatAction(0,"force_end",91,view.turn+1,monsterId,false,view,error)&&error=="StaleTurn",
          "stale turn rejected");
    check(adminCombatAction(0,"force_end",91,view.turn,monsterId,false,view,error)&&
          view.actorId=="p:0"&&view.round==2,"monster force end advances one actor");
    check(!adminCombatAction(0,"force_end",91,1,monsterId,false,view,error)&&error=="StaleTurn",
          "duplicate force end does not skip player");
    check(!adminCombatAction(0,"force_end",91,view.turn,"p:0",false,view,error)&&
          error=="ConfirmationRequired","player turn requires confirmation");
    delay(PFME_ENEMY_TURN_HARD_LIMIT_MS+100);
    check(!checkEnemyTurnWatchdog(),"player turn remains unlimited");
    const uint32_t playerTurn=view.turn;
    check(adminCombatAction(0,"force_end",91,playerTurn,"p:0",true,view,error)&&
          view.actorId==monsterId&&view.round==3,"confirmed player turn advances normally");
    check(!adminCombatAction(0,"force_end",91,playerTurn,"p:0",true,view,error)&&
          error=="StaleTurn","repeat player command rejected");
    combat.abilityResolutionPending=true;
    check(!adminCombatAction(0,"force_end",91,view.turn,monsterId,false,view,error)&&
          error=="ResolutionPending","pending spell cannot be skipped");
    combat.abilityResolutionPending=false;
    delay(PFME_ENEMY_TURN_WATCHDOG_MS+1);
    check(checkEnemyTurnWatchdog()&&adminCombat(0,view,error)&&view.actorId=="p:0"&&
          view.lastWatchdogReason=="inactivity","watchdog advances stalled unaware ooze");
    check(!adminCombatAction(0,"force_end",91,view.turn-1,monsterId,false,view,error)&&
          error=="StaleTurn","watchdog/admin race cannot advance twice");
    check(!adminCombatAction(0,"complete",91,view.turn,view.actorId,false,view,error)&&
          error=="HostilesRemainOrResolutionPending","living hostile blocks completion");
    monster->character.health.currentHP=0;monster->character.state=STATE_DEAD;
    check(adminCombat(0,view,error)&&view.canComplete,"empty encounter diagnostic");
    check(adminCombatAction(0,"complete",91,view.turn,view.actorId,false,view,error)&&
          !view.active,"normal encounter completion path");
    check(adminCombat(0,view,error)&&!view.active&&view.events.size()<=16,
          "no encounter message and bounded event history");
    std::cout<<"PASS combat inspector, AI diagnostics, watchdog, stale turn, recovery and completion\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
