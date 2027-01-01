#include "runtime.h"
#include "controller_slots.h"
#include "native_rooms.h"
#include "data/game.h"
#include "data/entityspawn.h"
#include "characters/charactercreation.h"
#include "dungeon/combat.h"
#include <iostream>
#include <stdexcept>
using namespace pfme::runtime;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
AdminMonsterMutation command(const char* operation,uint8_t id=0,uint8_t x=5,
                              uint8_t y=5,uint8_t quantity=1,uint8_t variant=0){
    AdminMonsterMutation m;m.operation=operation;m.room=0;m.x=x;m.y=y;
    m.monsterId=id;m.variant=variant;m.quantity=quantity;return m;
}
}
int main(){try{
    initializeControllers(431);
    ControllerState first,second;
    check(bindController(0,first)&&bindController(1,second),"controller leases");
    dungeon.runActive=true;dungeon.roomCount=1;dungeon.encounterLevel=1;
    auto& room=dungeon.rooms[0];room.type=ROOM_COMBAT;room.puzzleType=PUZZLE_NONE;
    for(unsigned y=0;y<ROOM_HEIGHT;++y)for(unsigned x=0;x<ROOM_WIDTH;++x)
        room.map.tiles[y][x]=x&&y&&x+1<ROOM_WIDTH&&y+1<ROOM_HEIGHT?
            TILE_FLOOR:TILE_WALL;
    for(uint8_t id=0;id<2;++id){
        check(selectController(id),"select controller");gameState=GAME_DUNGEON;
        createCharacter(player,CLASS_FIGHTER);
        setCharacterName(player,id?"Ally":"Administrator");
        dungeon.currentRoom=0;
        check(travelNativeRoom(dungeon,ENTRY_START),"enter resident room");
    }
    check(selectController(0),"select owner");
    std::vector<AdminMonsterDefinition> catalog;uint16_t next=UINT16_MAX;
    adminMonsterCatalog(0,catalog,next);
    bool foundGoblin=false,foundBoss=false;
    for(uint16_t offset=next;offset!=UINT16_MAX;){
        std::vector<AdminMonsterDefinition> page;uint16_t following=UINT16_MAX;
        adminMonsterCatalog(offset,page,following);
        catalog.insert(catalog.end(),page.begin(),page.end());offset=following;
    }
    for(const auto& row:catalog){
        if(row.monsterId==MONSTER_GOBLIN_SCIMITAR)foundGoblin=row.themeId==ENCOUNTER_GOBLIN;
        if(row.monsterId==MONSTER_BEHOLDER)foundBoss=row.width==2&&row.role==DUNGEON_MONSTER_BOSS;
    }
    check(foundGoblin&&foundBoss&&catalog.size()>40,"registry catalog metadata and paging");
    AdminMonsterResult result;std::string error;
    auto m=command("spawn",MONSTER_GOBLIN_SCIMITAR);
    room.type=ROOM_ENTRANCE;
    check(!adminMonsterAction(0,m,result,error)&&error=="SafeEntrance","safe entrance rejects spawns");
    room.type=ROOM_COMBAT;
    m=command("spawn",MONSTER_OWLBEAR,8,8);
    room.map.tiles[9][9]=TILE_WALL;
    check(!adminMonsterAction(0,m,result,error)&&error=="BlockedTileOrRoom"&&result.created.empty(),
          "large footprint checks blocked interior tile");
    room.map.tiles[9][9]=TILE_FLOOR;
    check(adminMonsterAction(0,m,result,error)&&result.created.size()==1,
          "valid large monster uses existing two-tile footprint");
    const auto largeId=result.created[0].entityId;
    m=command("remove");m.entityId=largeId;
    check(adminMonsterAction(0,m,result,error),"remove large monster fixture");
    m=command("spawn",MONSTER_GOBLIN_SCIMITAR,5,5,3);
    check(adminMonsterAction(0,m,result,error)&&result.created.size()==3,
          "three existing monsters spawned atomically");
    const auto firstId=result.created[0].entityId;
    check(result.created[0].x==5&&result.created[0].y==5&&
          result.created[0].entityId!=result.created[1].entityId&&
          result.created[1].entityId!=result.created[2].entityId,
          "preferred tile and unique instance IDs");
    AdminMapView map;
    check(adminMap(1,0,map,error)&&map.entities.size()>=5,
          "party peer sees all authoritative spawns");
    check(!adminMonsterAction(0,command("spawn",MONSTER_GOBLIN_SCIMITAR,0,0,2),result,error)&&
          error=="BlockedTileOrRoom","invalid preferred tile leaves no partial spawn");
    m=command("spawn",MONSTER_MEDIUM_SPIDER,10,5,1,MONSTER_VETERAN);
    check(!adminMonsterAction(0,m,result,error)&&error=="InvalidMonsterOrVariant",
          "variant minimum dungeon level enforced");
    dungeon.encounterLevel=10;
    check(adminMonsterAction(0,m,result,error)&&result.created.size()==1,
          "registered Veteran variant initialized");
    const auto veteranId=result.created[0].entityId;
    uint8_t count=0;const Entity* entries=nativeAdminRoomEntities(0,count);
    bool veteran=false;for(uint8_t i=0;i<count;++i)
        if(entries[i].active&&entries[i].adminEntitySerial&&
           result.created[0].entityId=="m:0:"+std::to_string(i)+":"+
                 std::to_string(entries[i].adminEntitySerial))
            veteran=entries[i].monsterVariant==MONSTER_VETERAN&&entries[i].adminSpawned&&
                entries[i].character.health.maxHP>0;
    check(veteran,"variant stats and origin on initialized instance");
    m=command("spawn",MONSTER_GOBLIN_CHIEFTAIN,12,5);
    check(adminMonsterAction(0,m,result,error)&&result.created.size()==1,
          "existing boss initialized through normal monster pipeline");
    entries=nativeAdminRoomEntities(0,count);
    bool boss=false;for(uint8_t i=0;i<count;++i)
        if(entries[i].active&&entries[i].monsterID==MONSTER_GOBLIN_CHIEFTAIN)
            boss=entries[i].monster&&entries[i].monster->isBoss;
    check(boss,"boss definition retained");
    setControllerConnected(0,false);setControllerConnected(0,true);
    check(adminMap(0,0,map,error),"reconnected map available");
    bool retained=false;for(const auto& row:map.entities)
        if(row.entityId==veteranId)retained=row.kind=="monster"&&row.adminPlaced;
    check(retained,"instance identity survives live reconnection");
    m=command("start");m.selectedIds={firstId};
    check(!adminMonsterAction(0,m,result,error)&&error=="StaleEncounterSelection",
          "start rejects incomplete selected roster");
    m.selectedIds.clear();for(const auto& row:map.entities)
        if(row.kind=="monster"&&row.alive)m.selectedIds.push_back(row.entityId);
    check(adminMonsterAction(0,m,result,error)&&combat.active&&combat.combatantCount>=6,
          "selected room combat uses existing initiative pipeline");
    unsigned designatedBosses=0;
    for(uint8_t i=0;i<combat.combatantCount;++i)
        if(combat.initiativeOrder[i]->type==ENTITY_MONSTER&&
           combat.initiativeOrder[i]->monster->isBoss)++designatedBosses;
    check(designatedBosses==1,"existing roster has one selected boss");
    combat.phase=COMBAT_TURN;
    Entity* current=getCurrentCombatant();const uint8_t currentIndex=combat.currentTurnIndex;
    m=command("spawn_join",MONSTER_GOBLIN_ARCHER,7,8);
    check(adminMonsterAction(0,m,result,error)&&result.created.size()==1&&
          getCurrentCombatant()==current&&combat.currentTurnIndex==currentIndex,
          "reinforcement preserves current actor and initiative");
    const std::string reinforcementId=result.created[0].entityId;
    bool nextRoundOnly=false;
    for(uint8_t i=0;i<combat.combatantCount;++i)
        if(combat.initiativeOrder[i]->adminEntitySerial!=0&&
           result.created[0].entityId=="m:0:"+
             std::to_string(combat.initiativeOrder[i]-dungeon.entities)+":"+
             std::to_string(combat.initiativeOrder[i]->adminEntitySerial))
            nextRoundOnly=combat.initiativeOrder[i]->reinforcementJoinedRound==combat.combatRound;
    check(nextRoundOnly,"reinforcement cannot take an immediate turn");
    combat.abilityResolutionPending=true;
    check(!adminMonsterAction(0,command("spawn_join",MONSTER_GOBLIN_ARCHER,9,8),result,error)&&
          error=="ResolutionPending","pending spell blocks roster changes");
    combat.abilityResolutionPending=false;
    check(!adminMonsterAction(0,command("spawn",MONSTER_GOBLIN_ARCHER),result,error)&&
          error=="EncounterActive","ordinary spawn cannot bypass active roster");
    m=command("remove");m.entityId=reinforcementId;
    check(adminMonsterAction(0,m,result,error)&&result.removed.entityId==reinforcementId&&
          combat.active,"remove reinforcement without ending other combatants");
    check(!adminMonsterAction(0,m,result,error)&&error=="StaleEntity",
          "stale monster removal rejected");
    m=command("spawn_join",MONSTER_GOBLIN_ARCHER,7,8);
    check(adminMonsterAction(0,m,result,error)&&result.created[0].entityId!=reinforcementId,
          "reused entity slot receives a new stable identity");
    m=command("remove");m.entityId=reinforcementId;
    check(!adminMonsterAction(0,m,result,error)&&error=="StaleEntity",
          "old identity cannot remove the replacement");
    check(adminMap(0,0,map,error),"refresh combat room map");
    std::vector<std::string> remaining;
    for(const auto& row:map.entities)if(row.kind=="monster"&&row.alive)
        remaining.push_back(row.entityId);
    const auto xpBefore=nativeActor(0)->character.xp;
    room.completed=false;
    for(const auto& entityId:remaining){
        m=command("remove");m.entityId=entityId;
        check(adminMonsterAction(0,m,result,error),"remove selected combat monster");
    }
    if(combat.active||nativeActor(0)->character.xp!=xpBefore||room.completed)
        std::cerr<<"completion active="<<combat.active<<" xp="<<nativeActor(0)->character.xp
                 <<" before="<<xpBefore<<" room="<<room.completed<<'\n';
    check(!combat.active&&nativeActor(0)->character.xp==xpBefore&&
          !room.completed,"final administrative removal completes combat without rewards");
    updateCurrentDungeonRoomCompletion(dungeon);
    check(!room.completed,"later room checks cannot turn administrative removal into completion credit");
    check(adminMap(1,0,map,error),"peer observes removed monsters");
    for(const auto& row:map.entities)check(row.kind!="monster"||!row.alive,
                                           "no living hostiles after removal");
    Entity* chest=spawnEntity(dungeon.entities,dungeon.entityCount,ENTITY_CHEST,8,8);
    check(chest,"guarded chest fixture");
    chest->active=false;chest->mimicGuarded=true;
    saveNativeRoomView(dungeon);
    m=command("spawn",MONSTER_MIMIC,8,8);
    check(adminMonsterAction(0,m,result,error)&&result.created.size()==1,
          "revealed Mimic fixture");
    m=command("remove");m.entityId=result.created[0].entityId;
    check(adminMonsterAction(0,m,result,error)&&chest->active&&
          !chest->mimicGuarded&&!chest->loot.generated&&!chest->opened,
          "administrative Mimic removal restores original unopened reward chest");
    for(unsigned y=1;y+1<ROOM_HEIGHT;++y)for(unsigned x=1;x+1<ROOM_WIDTH;++x){
        const unsigned distance=(x>5?x-5:5-x)+(y>5?y-5:5-y);
        if(distance<=6&&(x!=5||y!=5))room.map.tiles[y][x]=TILE_WALL;
    }
    const uint8_t beforeCount=dungeon.entityCount;
    m=command("spawn",MONSTER_GOBLIN_SCIMITAR,5,5,2);
    check(!adminMonsterAction(0,m,result,error)&&error=="NoSpawnTiles"&&
          dungeon.entityCount==beforeCount,"group placement is all-or-nothing");
    for(unsigned y=1;y+1<ROOM_HEIGHT;++y)for(unsigned x=1;x+1<ROOM_WIDTH;++x)
        room.map.tiles[y][x]=TILE_FLOOR;
    for(unsigned i=0;i<MAX_ENTITIES;++i)
        if(!spawnEntity(dungeon.entities,dungeon.entityCount,ENTITY_LOOT,2,2))break;
    saveNativeRoomView(dungeon);
    check(!adminMonsterAction(0,m,result,error)&&error=="RoomFull"&&
          result.created.empty(),"capacity rejects entire group");
    std::cout<<"PASS admin monster catalog, atomic spawn, variants, combat roster and removal"
             <<" (native Entity="<<sizeof(Entity)<<" bytes, Combat="<<sizeof(Combat)<<" bytes)\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
