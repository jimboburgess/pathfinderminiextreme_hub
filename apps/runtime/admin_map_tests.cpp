#include "runtime.h"
#include "controller_slots.h"
#include "native_rooms.h"
#include "data/game.h"
#include "data/entityspawn.h"
#include "characters/charactercreation.h"
#include "dungeon/combat.h"
#include "dungeon/entitypersistence.h"
#include "map/worlditems.h"
#include <iostream>
#include <stdexcept>
#include <string>
using namespace pfme::runtime;
namespace {
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
AdminMapMutation move(uint8_t room,uint8_t fromRoom,uint8_t fromX,uint8_t fromY,uint8_t x,uint8_t y){
    AdminMapMutation m;m.operation="player_move";m.room=room;m.fromRoom=fromRoom;
    m.fromX=fromX;m.fromY=fromY;m.x=x;m.y=y;return m;
}
}
int main(){try{
    initializeControllers(87);
    ControllerState first,second;
    check(bindController(0,first)&&bindController(1,second),"bind controllers");
    dungeon.runActive=true;dungeon.roomCount=2;
    for(unsigned room=0;room<2;++room){
        dungeon.rooms[room].type=room?ROOM_COMBAT:ROOM_ENTRANCE;
        dungeon.rooms[room].puzzleType=PUZZLE_NONE;
        for(unsigned y=0;y<ROOM_HEIGHT;++y)for(unsigned x=0;x<ROOM_WIDTH;++x)
            dungeon.rooms[room].map.tiles[y][x]=(x&&y&&x+1<ROOM_WIDTH&&y+1<ROOM_HEIGHT)?TILE_FLOOR:TILE_WALL;
    }
    dungeon.rooms[0].east=1;dungeon.rooms[1].west=0;
    for(uint8_t id=0;id<2;++id){
        check(selectController(id),"select controller");
        gameState=GAME_DUNGEON;
        createCharacter(::player,CLASS_FIGHTER);
        setCharacterName(::player,id?"Second":"First");
        dungeon.currentRoom=0;
        check(travelNativeRoom(dungeon,ENTRY_START),"attach dungeon actor");
    }
    check(selectController(0),"select first");
    auto* firstActor=nativeActor(0);auto* secondActor=nativeActor(1);
    check(firstActor&&secondActor&&nativeActorRoom(0)==0&&nativeActorRoom(1)==0,"shared room actors");
    const uint8_t secondX=secondActor->x,secondY=secondActor->y;
    AdminMapView map;std::string error;
    const bool mapped=adminMap(0,255,map,error);
    if(!mapped||map.width!=15||map.height!=14||map.tiles.size()!=210)
        std::cerr<<"map="<<mapped<<" error="<<error<<" state="<<gameState
                 <<" run="<<dungeon.runActive<<" room="<<unsigned(nativeActorRoom(0))
                 <<" dimensions="<<unsigned(map.width)<<"x"<<unsigned(map.height)<<'\n';
    check(mapped&&map.width==15&&map.height==14&&map.tiles.size()==210,
          "authoritative 15x14 map");
    check(map.entities.size()>=2,"tile occupant list");
    check(!adminMap(0,1,map,error)&&error=="RoomUnavailable","uninitialized room hidden");
    auto m=move(0,0,firstActor->x,firstActor->y,3,3);
    check(adminMapAction(0,m,error)&&nativeActor(0)->x==3&&nativeActor(0)->y==3,"same room teleport");
    check(nativeActor(1)->x==secondX&&nativeActor(1)->y==secondY,"other player stays put");
    check(!adminMapAction(0,m,error)&&error=="StaleEntity","stale player position rejected");
    m=move(0,0,3,3,0,0);
    check(!adminMapAction(0,m,error)&&error=="BlockedTileOrRoom","wall rejected");
    m.x=ROOM_WIDTH;
    check(!adminMapAction(0,m,error)&&error=="BlockedTileOrRoom","out of bounds rejected");
    m.x=secondX;m.y=secondY;
    check(!adminMapAction(0,m,error)&&error=="BlockedTileOrRoom","player collision rejected");
    uint8_t itemIndex=0;
    check(nativeAdminPlaceItem(dungeon,0,4,4,ITEM_POTION_CURE_LIGHT_WOUNDS,3,itemIndex,error),
          "stackable floor item placed");
    check(adminMap(0,0,map,error),"inspect placed item");
    bool found=false;for(const auto& e:map.entities)if(e.index==itemIndex&&e.kind=="item")
        found=e.adminPlaced&&e.quantity==3&&e.x==4&&e.y==4;
    check(found,"inspector shows exact placed stack");
    uint8_t count=0;const Entity* entities=nativeAdminRoomEntities(0,count);
    PersistentEntity packed{};Entity restored{};
    check(entities&&packPersistentEntity(entities[itemIndex],packed)&&
          inflatePersistentEntity(packed,restored)&&restored.adminPlaced&&
          getDroppedWorldItem(restored)->quantity==3,"item marker and stack persist");
    check(!nativeAdminRemoveItem(dungeon,0,itemIndex,ITEM_DAGGER,4,4,error)&&
          error=="StaleEntity","wrong item cannot be removed");
    check(nativeAdminRemoveItem(dungeon,0,itemIndex,ITEM_POTION_CURE_LIGHT_WOUNDS,4,4,error),
          "console item removed");
    check(!nativeAdminRemoveItem(dungeon,0,itemIndex,ITEM_POTION_CURE_LIGHT_WOUNDS,4,4,error),
          "item removal cannot repeat");
    check(!nativeAdminPlaceItem(dungeon,0,4,4,ITEM_LONGSWORD,2,itemIndex,error)&&
          error=="InvalidItem","nonstackable floor quantity rejected");
    check(nativeAdminPlaceItem(dungeon,0,4,4,ITEM_POTION_CURE_LIGHT_WOUNDS,3,itemIndex,error),
          "stack placed for pickup");
    const unsigned beforePotions=getItemQuantity(nativeActor(0)->character,ITEM_POTION_CURE_LIGHT_WOUNDS);
    uint8_t dropCount=0;const Entity* roomEntities=nativeAdminRoomEntities(0,dropCount);
    Entity& pickup=const_cast<Entity&>(roomEntities[itemIndex]);
    check(pickupWorldItem(*nativeActor(0),pickup)==WorldItemResult::SUCCESS&&
          getItemQuantity(nativeActor(0)->character,ITEM_POTION_CURE_LIGHT_WOUNDS)==beforePotions+3&&
          !pickup.active,"normal pickup transfers the full placed stack once");
    Entity* ordinary=spawnEntity(dungeon.entities,dungeon.entityCount,ENTITY_LOOT,4,4);
    check(ordinary,"ordinary floor item fixture");
    ordinary->loot.generated=true;ordinary->loot.itemCount=1;
    ordinary->loot.slots[0]={makeItemInstance(ITEM_DAGGER),1};
    saveNativeRoomView(dungeon);
    const uint8_t ordinaryIndex=static_cast<uint8_t>(ordinary-dungeon.entities);
    check(!nativeAdminRemoveItem(dungeon,0,ordinaryIndex,ITEM_DAGGER,4,4,error)&&
          error=="StaleEntity","ordinary loot cannot be removed through console");
    check(selectController(0),"select monster room");
    Entity* monster=spawnMonster(dungeon.entities,dungeon.entityCount,MONSTER_OWLBEAR,5,5);
    check(monster&&getEntityTileWidth(*monster)==2,"large monster fixture");
    const int hp=monster->character.health.currentHP;
    saveNativeRoomView(dungeon);
    const uint8_t monsterIndex=static_cast<uint8_t>(monster-dungeon.entities);
    dungeon.rooms[0].map.tiles[9][9]=TILE_WALL;
    check(!nativeAdminMoveMonster(dungeon,0,monsterIndex,MONSTER_OWLBEAR,5,5,8,8,error)&&
          error=="BlockedTileOrRoom","large footprint checks every tile");
    dungeon.rooms[0].map.tiles[9][9]=TILE_FLOOR;
    check(nativeAdminMoveMonster(dungeon,0,monsterIndex,MONSTER_OWLBEAR,5,5,8,8,error)&&
          monster->character.health.currentHP==hp&&monster->x==8&&monster->y==8,
          "monster relocated without changing state");
    check(!nativeAdminMoveMonster(dungeon,0,monsterIndex,MONSTER_OWLBEAR,5,5,6,6,error)&&
          error=="StaleEntity","stale monster position rejected");
    uint8_t retainedItemIndex=0;
    check(nativeAdminPlaceItem(dungeon,0,10,4,ITEM_RATIONS,1,retainedItemIndex,error),
          "placed item retained across rooms");
    combat.active=true;
    combat.combatantCount=1;combat.currentTurnIndex=0;combat.initiativeOrder[0]=monster;
    m=move(0,0,3,3,4,3);
    check(!adminMapAction(0,m,error)&&error=="CombatBusy"&&nativeActor(0)->x==3,
          "combat teleport rejected without changing initiative");
    check(!nativeAdminMoveMonster(dungeon,0,monsterIndex,MONSTER_OWLBEAR,8,8,6,6,error)&&
          error=="CombatBusy"&&combat.initiativeOrder[0]==monster&&combat.currentTurnIndex==0,
          "combat relocation preserves initiative");
    combat=Combat{};
    check(selectController(0),"select cross-room traveler");
    dungeon.currentRoom=1;
    check(travelNativeRoom(dungeon,ENTRY_START),"initialize second room through existing travel");
    check(nativeActorRoom(0)==1,"first traveler in second room");
    dungeon.currentRoom=0;
    check(travelNativeRoom(dungeon,ENTRY_START),"return to first room");
    firstActor=nativeActor(0);m=move(1,0,firstActor->x,firstActor->y,4,4);
    check(adminMapAction(0,m,error)&&nativeActorRoom(0)==1&&nativeActor(0)->x==4,
          "cross-room teleport uses resident rooms");
    check(nativeActorRoom(1)==0&&nativeActor(1)->x==secondX,"cross-room move leaves peer in place");
    check(adminMap(0,1,map,error)&&map.actorRoom==1,"target sees new room");
    check(adminMap(1,0,map,error)&&map.actorRoom==0,"peer sees original room");
    bool retainedMonster=false,retainedItem=false;
    for(const auto& e:map.entities){
        if(e.index==monsterIndex&&e.kind=="monster")retainedMonster=e.x==8&&e.y==8;
        if(e.index==retainedItemIndex&&e.kind=="item")retainedItem=e.adminPlaced&&e.x==10&&e.y==4;
    }
    check(retainedMonster&&retainedItem,"room transition retains monster and item edits");
    setControllerConnected(0,false);setControllerConnected(0,true);
    check(adminMap(0,1,map,error)&&map.actorX==4&&map.actorY==4,
          "reconnected controller retains teleported position");
    std::cout<<"PASS admin dungeon map, teleport, monster footprint, item persistence and combat safety\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
