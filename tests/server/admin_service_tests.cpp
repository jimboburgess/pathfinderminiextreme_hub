#include "service.h"
#include "runtime.h"
#include "data/game.h"
#include "characters/characters.h"
#include "characters/charactercreation.h"
#include "character_saves.h"
#include "data/savegame.h"
#include "data/progression.h"
#include "characters/items.h"
#include "dungeon/dungeon.h"
#include "dungeon/combat.h"
#include "data/entityspawn.h"
#include "native_rooms.h"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
using namespace pfme;
using namespace pfme::server;
namespace {
void check(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
json::object call(Service& service,ConnectionState& c,unsigned& sequence,const char* type,json::object fields={}) {
    fields["v"]=1;fields["id"]=std::to_string(++sequence);fields["type"]=type;
    return json::parse(service.handle(c,json::serialize(fields)).text).as_object();
}
bool ok(const json::object& reply){return reply.at("ok").as_bool();}
bool denied(const json::object& reply,const char* code){return !ok(reply)&&reply.at("error").at("code").as_string()==code;}
int64_t number(const json::value& value){return value.is_uint64()?static_cast<int64_t>(value.as_uint64()):value.as_int64();}
}
int main(){try{
    namespace fs=std::filesystem;
    struct TemporarySaves {
        fs::path path=fs::temp_directory_path()/("pfme-admin-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        TemporarySaves(){fs::create_directories(path);fs::permissions(path,fs::perms::owner_all,fs::perm_options::replace);
#ifdef _WIN32
            _putenv_s("PFME_SAVE_DIR",path.string().c_str());
#else
            setenv("PFME_SAVE_DIR",path.string().c_str(),1);
#endif
        }
        ~TemporarySaves(){std::error_code error;fs::remove_all(path,error);}
    } saves;
    auto clock=std::chrono::steady_clock::now();
    SecretDigest unused{};Service service(unused,127,true,true,[&clock]{
        const auto now=clock;clock+=std::chrono::milliseconds(200);return now;
    });
    ConnectionState admin{},player{};admin.serial=1;admin.verifiedPrincipal="verified-admin";
    player.serial=2;player.verifiedPrincipal="verified-player";
    unsigned a=0,p=0;
    check(denied(call(service,player,p,"admin_roster"),"NotAuthenticated"),"unauthenticated roster denied");
    check(ok(call(service,admin,a,"authenticate"))&&ok(call(service,player,p,"authenticate")),"verified authentication");
    check(ok(call(service,admin,a,"join",{{"name","Administrator"}}))&&
          ok(call(service,player,p,"join",{{"name","Hero"}})),"two owned participants");
    check(ok(call(service,admin,a,"play"))&&ok(call(service,player,p,"play")),"two production controllers");
    const auto target=player.player;
    check(runtime::selectController(target),"target controller");
    createCharacter(::player,CLASS_WIZARD);setCharacterName(::player,"Hero");::player.level=4;
    ::player.health={12,30};::player.magic.currentMP=5;::player.magic.maxMP=10;
    ::player.inventory.gold=75;::player.xp=9000;gameState=GAME_TOWN;
    check(runtime::saveAccountCharacter(0)==nullptr,"initial account save slot");
    check(runtime::selectController(admin.player),"store target character");
    check(!call(service,player,p,"admin_access").at("data").at("enabled").as_bool(),"ordinary player sees no console grant");
    check(denied(call(service,player,p,"admin_roster"),"Forbidden"),"ordinary roster denied");
    check(denied(call(service,player,p,"admin_character",{{"controller",target}}),"Forbidden"),"ordinary inspection denied");
    check(denied(call(service,player,p,"admin_map",{{"controller",target},{"room",255}}),"Forbidden"),"ordinary map denied");
    check(denied(call(service,player,p,"admin_map_action",{{"controller",target},{"operation","player_move"},
        {"room",0},{"x",4},{"y",4},{"index",0},{"monster_id",0},{"item_id",0},
        {"quantity",0},{"from_room",0},{"from_x",3},{"from_y",3}}),"Forbidden"),"ordinary map mutation denied");
    check(denied(call(service,player,p,"admin_set",{{"controller",target},{"field","gold"},{"value",999}}),"Forbidden"),"ordinary edit denied");
    admin.adminAuthorized=true; // Transport grants this only after root-policy validation.
    check(call(service,admin,a,"admin_access").at("data").at("enabled").as_bool(),"explicit console grant");
    check(denied(call(service,admin,a,"admin_map",{{"controller",target},{"room",255}}),"DungeonUnavailable"),
          "map only available in active dungeon");
    auto roster=call(service,admin,a,"admin_roster");check(ok(roster)&&!roster.at("data").at("parties").as_array().empty(),"admin sees active parties");
    auto detail=call(service,admin,a,"admin_character",{{"controller",target}});
    check(ok(detail)&&number(detail.at("data").at("character").at("gold"))==75,"admin inspects chosen character");
    const auto before=detail.at("data").at("character");
    check(denied(call(service,admin,a,"admin_set",{{"controller",target},{"field","hp"},{"value",31}}),"InvalidValue"),"HP above maximum rejected");
    check(denied(call(service,admin,a,"admin_set",{{"controller",target},{"field","hp"},{"value",0}}),"InvalidValue"),"alive zero HP rejected");
    check(denied(call(service,admin,a,"admin_set",{{"controller",target},{"field","mp"},{"value",11}}),"InvalidValue"),"mana above maximum rejected");
    check(denied(call(service,admin,a,"admin_set",{{"controller",target},{"field","gold"},{"value",-1}}),"InvalidValue"),"negative gold rejected");
    check(denied(call(service,admin,a,"admin_set",{{"controller",target},{"field","xp"},{"value",100}}),"InvalidRequest"),"unscoped field rejected");
    check(call(service,admin,a,"admin_character",{{"controller",target}}).at("data").at("character")==before,"invalid edits leave state intact");
    check(ok(call(service,admin,a,"admin_set",{{"controller",target},{"field","hp"},{"value",20}})),"HP edit");
    check(ok(call(service,admin,a,"admin_set",{{"controller",target},{"field","mp"},{"value",9}})),"mana edit");
    check(ok(call(service,admin,a,"admin_set",{{"controller",target},{"field","gold"},{"value",250}})),"gold edit");
    check(runtime::selectController(target),"inspect target save slot");
    Character restored{};
    const bool loaded=loadGameFromSlot(restored,0);
    if(!loaded||restored.health.currentHP!=20||restored.magic.currentMP!=9||restored.inventory.gold!=250)
        std::cerr<<"saved="<<loaded<<" hp="<<restored.health.currentHP<<" mp="<<restored.magic.currentMP<<" gold="<<restored.inventory.gold<<'\n';
    check(loaded&&restored.health.currentHP==20&&restored.magic.currentMP==9&&restored.inventory.gold==250,
          "admin edits persisted through existing account save path");
    auto seen=call(service,player,p,"browser_state",{{"since","0"}});
    check(ok(seen)&&number(seen.at("data").at("character").at("hp"))==20&&
          number(seen.at("data").at("character").at("mp"))==9&&
          number(seen.at("data").at("character").at("gold"))==250,"target browser observes authoritative edits");
    const auto& character=seen.at("data").at("character");
    check(number(character.at("level"))==4&&number(character.at("total_xp"))==9000&&
          number(character.at("max_hp"))==30&&number(character.at("max_mp"))==10,
          "level, XP, and maximum values remain unchanged");
    auto mutate=[&](const char* operation,uint32_t value=0,uint8_t slot=0,
                    uint8_t itemId=0,uint8_t enhancement=0,uint8_t properties=0,uint8_t quantity=0){
        return call(service,admin,a,"admin_mutate",{{"controller",target},{"operation",operation},
            {"value",value},{"slot",slot},{"item_id",itemId},{"enhancement",enhancement},
            {"properties",properties},{"quantity",quantity}});
    };
    auto inspect=[&](){return call(service,admin,a,"admin_character",{{"controller",target}}).at("data").at("character").as_object();};
    check(denied(call(service,player,p,"admin_catalog",{{"offset",0}}),"Forbidden"),"ordinary catalog denied");
    check(denied(call(service,player,p,"admin_mutate",{{"controller",target},{"operation","xp"},
        {"value",15000},{"slot",0},{"item_id",0},{"enhancement",0},{"properties",0},{"quantity",0}}),"Forbidden"),"ordinary mutation denied");
    auto catalog=call(service,admin,a,"admin_catalog",{{"offset",0}});
    check(ok(catalog)&&!catalog.at("data").at("items").as_array().empty(),"existing item catalog accessible");
    check(denied(mutate("level",3),"UnsafeLevelDecrease"),"unsafe level decrease rejected");
    check(denied(mutate("xp",5000),"UnsafeLevelDecrease"),"XP cannot silently delevel");
    check(ok(mutate("level",5)),"level advancement uses progression");
    auto progressed=inspect();
    check(number(progressed.at("level"))==5&&number(progressed.at("total_xp"))==getExperienceForLevel(5)&&
          number(progressed.at("next_level_xp"))==getExperienceForLevel(6)&&
          number(progressed.at("derived").at("bab"))==getBaseAttackBonus(CLASS_WIZARD,5),"level and derived progression");
    check(ok(mutate("xp",22000))&&number(inspect().at("level"))==5,"cumulative XP within level");
    check(ok(mutate("xp",23000))&&number(inspect().at("level"))==6,"XP crossing threshold advances level");
    check(denied(mutate("xp",14999),"UnsafeLevelDecrease"),"level stays consistent after XP rejection");
    auto prior=inspect();
    const auto baseCon=number(prior.at("base_abilities").as_array()[2]);
    check(ok(mutate("con",static_cast<uint32_t>(baseCon+2))),"base constitution edited");
    auto adjusted=inspect();
    check(number(adjusted.at("max_hp"))==number(prior.at("max_hp"))+1,"CON modifier updates HP maximum");
    check(denied(mutate("str",0),"InvalidValue"),"invalid ability score rejected");
    const auto beforeDex=inspect();
    check(ok(mutate("dex",18))&&number(inspect().at("base_abilities").as_array()[1])==18,"DEX edited");
    auto afterDex=inspect();
    check(number(afterDex.at("derived").at("reflex"))==number(beforeDex.at("derived").at("reflex"))+2&&
          number(afterDex.at("derived").at("ranged_attack"))==number(beforeDex.at("derived").at("ranged_attack"))+2,
          "DEX recalculates saves and ranged attack");
    const auto beforeInt=inspect();
    check(ok(mutate("int",20))&&number(inspect().at("base_abilities").as_array()[3])==20,"INT edited");
    check(number(inspect().at("max_mp"))==number(beforeInt.at("max_mp"))+1,"INT recalculates wizard mana");
    check(ok(mutate("wis",17))&&number(inspect().at("base_abilities").as_array()[4])==17,"WIS edited");
    check(ok(mutate("cha",16))&&number(inspect().at("base_abilities").as_array()[5])==16,"CHA edited");
    const auto beforeStr=inspect();
    check(ok(mutate("str",15))&&number(inspect().at("base_abilities").as_array()[0])==15,"STR edited");
    check(number(inspect().at("derived").at("melee_attack"))==number(beforeStr.at("derived").at("melee_attack"))+3,
          "STR recalculates melee attack");
    check(denied(mutate("item_add",ITEM_COUNT,0,0,0,0,1),"InvalidItem"),"invalid item rejected");
    check(ok(mutate("item_add",ITEM_LONGSWORD,0,0,0,0,1)),"existing weapon added");
    auto inventory=inspect().at("inventory").as_array();
    uint8_t swordSlot=255;
    for(const auto& entry:inventory)if(number(entry.at("item_id"))==ITEM_LONGSWORD)swordSlot=static_cast<uint8_t>(number(entry.at("slot")));
    check(swordSlot!=255,"weapon appears in inventory");
    check(ok(mutate("item_equip",0,swordSlot,ITEM_LONGSWORD)),"existing equipment path equips weapon");
    check(number(inspect().at("equipment").as_array()[SLOT_MELEE_WEAPON].at("item_id"))==ITEM_LONGSWORD,"weapon equipped in correct slot");
    auto equippedState=call(service,player,p,"browser_state",{{"since","0"}});
    check(equippedState.at("data").at("character").at("equipment").at("melee").as_string().find("Longsword")!=boost::json::string::npos,
          "affected multiplayer client sees equipment change");
    check(denied(mutate("item_equip",0,swordSlot,ITEM_LONGSWORD),"StaleItem"),"stale slot cannot re-equip");
    check(ok(mutate("item_unequip",0,SLOT_MELEE_WEAPON,ITEM_LONGSWORD)),"existing equipment path unequips weapon");
    inventory=inspect().at("inventory").as_array();
    for(const auto& entry:inventory)if(number(entry.at("item_id"))==ITEM_LONGSWORD)swordSlot=static_cast<uint8_t>(number(entry.at("slot")));
    check(ok(mutate("item_remove",0,swordSlot,ITEM_LONGSWORD,0,0,1)),"weapon removed");
    check(ok(mutate("item_add",ITEM_SPELLBREAKER,0,0,0,0,1)),"unique enhanced item added");
    check(denied(mutate("item_add",ITEM_SPELLBREAKER,0,0,0,0,1),"InventoryFullOrDuplicate"),
          "unique item cannot be duplicated");
    inventory=inspect().at("inventory").as_array();uint8_t uniqueSlot=255;
    for(const auto& entry:inventory)if(number(entry.at("item_id"))==ITEM_SPELLBREAKER){
        uniqueSlot=static_cast<uint8_t>(number(entry.at("slot")));
        check(number(entry.at("enhancement"))==2,"enhanced item identity shown");
    }
    check(uniqueSlot!=255&&ok(mutate("item_equip",0,uniqueSlot,ITEM_SPELLBREAKER,2)),
          "unique enhanced item equipped by exact identity");
    check(denied(mutate("item_add",ITEM_SPELLBREAKER,0,0,0,0,1),"InventoryFullOrDuplicate"),
          "equipped unique item cannot be duplicated");
    check(ok(mutate("item_unequip",0,SLOT_MELEE_WEAPON,ITEM_SPELLBREAKER,2)),
          "unique enhanced item unequipped");
    inventory=inspect().at("inventory").as_array();
    for(const auto& entry:inventory)if(number(entry.at("item_id"))==ITEM_SPELLBREAKER)
        uniqueSlot=static_cast<uint8_t>(number(entry.at("slot")));
    check(ok(mutate("item_remove",0,uniqueSlot,ITEM_SPELLBREAKER,2,0,1)),"unique item removed");
    check(ok(mutate("item_add",ITEM_POTION_CURE_LIGHT_WOUNDS,0,0,0,0,2)),"stackable item added");
    inventory=inspect().at("inventory").as_array();uint8_t potionSlot=255;
    for(const auto& entry:inventory)if(number(entry.at("item_id"))==ITEM_POTION_CURE_LIGHT_WOUNDS)potionSlot=static_cast<uint8_t>(number(entry.at("slot")));
    check(potionSlot!=255&&ok(mutate("item_quantity",0,potionSlot,ITEM_POTION_CURE_LIGHT_WOUNDS,0,0,5)),"stack quantity increased");
    check(denied(mutate("item_quantity",0,potionSlot,ITEM_POTION_CURE_LIGHT_WOUNDS,0,0,0),"InvalidQuantity"),"zero stack rejected");
    check(ok(mutate("item_remove",0,potionSlot,ITEM_POTION_CURE_LIGHT_WOUNDS,0,0,5)),"stack removed");
    check(denied(mutate("item_add",ITEM_DAGGER,0,0,0,0,65),"InventoryFullOrDuplicate"),"inventory capacity enforced atomically");
    auto afterMutation=inspect();
    check(number(afterMutation.at("level"))==6&&number(afterMutation.at("total_xp"))==23000,"invalid edits preserve progression");
    check(runtime::selectController(target),"inspect saved progression");
    check(loadGameFromSlot(restored,0)&&restored.level==6&&restored.xp==23000&&restored.inventory.gold==250,
          "progression and inventory edits persisted");
    check(runtime::selectController(admin.player),"return to admin world");
    seen=call(service,player,p,"browser_state",{{"since","0"}});
    check(number(seen.at("data").at("character").at("level"))==6&&
          number(seen.at("data").at("character").at("total_xp"))==23000,"target receives level and XP changes");
    check(ok(mutate("level",20)),"maximum level is reachable through normal progression");
    const auto maximum=inspect();
    check(number(maximum.at("level"))==20&&number(maximum.at("total_xp"))==getExperienceForLevel(20)&&
          number(maximum.at("next_level_xp"))==0,"maximum-level XP threshold is consistent");
    check(denied(mutate("level",19),"UnsafeLevelDecrease"),"maximum-level decrease rejected safely");
    check(runtime::selectController(target),"select dungeon target");
    gameState=GAME_DUNGEON;dungeon.runActive=true;dungeon.roomCount=1;
    dungeon.rooms[0].type=ROOM_ENTRANCE;dungeon.rooms[0].puzzleType=PUZZLE_NONE;
    for(unsigned y=0;y<ROOM_HEIGHT;++y)for(unsigned x=0;x<ROOM_WIDTH;++x)
        dungeon.rooms[0].map.tiles[y][x]=(x&&y&&x+1<ROOM_WIDTH&&y+1<ROOM_HEIGHT)?TILE_FLOOR:TILE_WALL;
    dungeon.currentRoom=0;
    check(runtime::travelNativeRoom(dungeon,ENTRY_START),"target enters authoritative dungeon room");
    auto mapReply=call(service,admin,a,"admin_map",{{"controller",target},{"room",255}});
    check(ok(mapReply)&&number(mapReply.at("data").at("map").at("width"))==15&&
          number(mapReply.at("data").at("map").at("height"))==14,"authorized map inspection");
    const auto mapBefore=mapReply.at("data").at("map").as_object();
    auto mapAction=[&](const char* operation,uint8_t x,uint8_t y,uint8_t index=0,uint8_t itemId=0,uint8_t quantity=0){
        return call(service,admin,a,"admin_map_action",{{"controller",target},{"operation",operation},
            {"room",0},{"x",x},{"y",y},{"index",index},{"monster_id",0},
            {"item_id",itemId},{"quantity",quantity},{"from_room",0},
            {"from_x",number(mapBefore.at("actor_x"))},{"from_y",number(mapBefore.at("actor_y"))}});
    };
    check(denied(mapAction("player_move",0,0),"BlockedTileOrRoom"),"server rejects wall teleport");
    check(ok(mapAction("player_move",3,3))&&runtime::nativeActor(target)->x==3,
          "authorized server teleport applies to target actor");
    check(denied(mapAction("player_move",4,3),"StaleEntity"),"stale server teleport rejected");
    auto placed=mapAction("item_place",4,4,0,ITEM_RATIONS,2);
    check(ok(placed),"authorized floor item placement");
    uint8_t dropIndex=255;
    for(const auto& entity:placed.at("data").at("map").at("entities").as_array())
        if(entity.at("kind").as_string()=="item"&&entity.at("admin_placed").as_bool())
            dropIndex=static_cast<uint8_t>(number(entity.at("index")));
    check(dropIndex!=255&&ok(mapAction("item_remove",4,4,dropIndex,ITEM_RATIONS)),
          "authorized exact floor item removal");
    const auto idleCombat=call(service,admin,a,"admin_combat",{{"controller",target}});
    check(ok(idleCombat)&&!idleCombat.at("data").at("combat").at("active").as_bool(),
          "authorized inspector reports no active encounter");
    check(denied(call(service,player,p,"admin_combat",{{"controller",target}}),"Forbidden"),
          "ordinary client cannot inspect combat");
    check(denied(call(service,player,p,"admin_combat_action",{{"controller",target},
        {"action","force_end"},{"encounter",44},{"turn",1},{"actor_id","m:0:1"},
        {"confirmed",false}}),"Forbidden"),"ordinary client cannot force turn");
    check(denied(call(service,player,p,"admin_monster_catalog",{{"offset",0}}),"Forbidden"),
          "ordinary client cannot browse monster definitions");
    auto monsters=call(service,admin,a,"admin_monster_catalog",{{"offset",0}});
    check(ok(monsters)&&!monsters.at("data").at("monsters").as_array().empty(),
          "authorized server registry enumeration");
    auto monsterAction=[&](ConnectionState& who,unsigned& sequence,const char* operation,
                           uint8_t id,const std::string& entityId=""){
        return call(service,who,sequence,"admin_monster_action",{{"controller",target},
            {"operation",operation},{"room",0},{"x",8},{"y",8},
            {"monster_id",id},{"variant",0},{"quantity",1},
            {"entity_id",entityId},{"entity_ids",json::array{}}});
    };
    check(denied(monsterAction(player,p,"spawn",MONSTER_GOBLIN_SCIMITAR),"Forbidden"),
          "ordinary client cannot spawn monsters");
    check(denied(monsterAction(admin,a,"spawn",MONSTER_GOBLIN_SCIMITAR),"SafeEntrance"),
          "server preserves the safe entrance");
    check(runtime::selectController(target),"select combat room for admin spawn");
    dungeon.rooms[0].type=ROOM_COMBAT;
    auto created=monsterAction(admin,a,"spawn",MONSTER_GOBLIN_SCIMITAR);
    check(ok(created)&&created.at("data").at("created").as_array().size()==1,
          "authorized existing-monster spawn");
    const std::string spawnedId=created.at("data").at("created").as_array()[0]
        .at("entity_id").as_string().c_str();
    check(denied(monsterAction(admin,a,"remove",0,"m:0:1:0"),"StaleEntity"),
          "reused slot without current serial is rejected");
    check(ok(monsterAction(admin,a,"remove",0,spawnedId)),
          "authorized removal returns no combat rewards");
    check(denied(monsterAction(admin,a,"remove",0,spawnedId),"StaleEntity"),
          "monster cannot be removed twice");
    check(runtime::selectController(target),"select target combat world");
    Entity* enemy=spawnMonster(dungeon.entities,dungeon.entityCount,MONSTER_LESSER_GRAY_OOZE,5,5);
    Entity* owner=runtime::nativeActor(target);
    check(enemy&&owner,"combat diagnostic fixture");
    enemy->awareOfPlayer=false;runtime::saveNativeRoomView(dungeon);
    combat=Combat{};combat.active=true;combat.phase=COMBAT_TURN;
    combat.encounterSerial=44;combat.combatRound=3;combat.combatantCount=2;
    combat.initiativeOrder[0]=enemy;combat.initiativeOrder[1]=owner;
    combat.currentTurnIndex=0;resetActions(enemy);
    auto encounter=call(service,admin,a,"admin_combat",{{"controller",target}});
    check(ok(encounter)&&number(encounter.at("data").at("combat").at("round"))==3&&
          encounter.at("data").at("combat").at("order").as_array().size()==2,
          "authorized combat state and initiative");
    const auto combatState=encounter.at("data").at("combat").as_object();
    const std::string actorId=combatState.at("actor_id").as_string().c_str();
    auto ai=call(service,admin,a,"admin_combat_monster",{{"controller",target},{"entity_id",actorId}});
    check(ok(ai)&&!ai.at("data").at("monster").at("aware").as_bool()&&
          ai.at("data").at("monster").at("target_valid").as_bool(),
          "authorized unaware-monster diagnostics");
    auto combatAction=[&](const char* action,uint32_t turn,const std::string& actor,bool confirmed){
        return call(service,admin,a,"admin_combat_action",{{"controller",target},
            {"action",action},{"encounter",44},{"turn",turn},
            {"actor_id",actor},{"confirmed",confirmed}});
    };
    const auto turn=static_cast<uint32_t>(number(combatState.at("turn")));
    check(denied(combatAction("force_end",turn+1,actorId,false),"StaleTurn"),
          "server rejects stale force end");
    check(ok(combatAction("force_end",turn,actorId,false))&&
          getCurrentCombatant()==owner,"server force end advances exactly one turn");
    check(denied(combatAction("force_end",turn,actorId,false),"StaleTurn"),
          "server rejects duplicate force end");
    auto playerState=call(service,admin,a,"admin_combat",{{"controller",target}}).at("data").at("combat").as_object();
    const uint32_t playerTurn=static_cast<uint32_t>(number(playerState.at("turn")));
    check(denied(combatAction("force_end",playerTurn,playerState.at("actor_id").as_string().c_str(),false),
                 "ConfirmationRequired"),"player turn requires explicit confirmation");
    check(ok(combatAction("resync",playerTurn,playerState.at("actor_id").as_string().c_str(),false)),
          "authorized resync retains encounter");
    const auto resumedView=call(service,player,p,"browser_state",{{"since","0"}});
    check(ok(resumedView)&&resumedView.at("data").at("character").at("in_combat").as_bool(),
          "resynchronized target browser retains authoritative encounter");
    check(denied(call(service,player,p,"admin_combat_monster",{{"controller",target},
        {"entity_id",actorId}}),"Forbidden"),"ordinary client cannot inspect AI");
    admin.adminAuthorized=false; // Root policy revocation on the next privileged request.
    check(denied(call(service,admin,a,"admin_set",{{"controller",target},{"field","gold"},{"value",1000}}),"Forbidden"),"revoked admin cannot edit");
    check(denied(call(service,admin,a,"admin_roster"),"Forbidden"),"revoked admin cannot read");
    check(denied(mutate("xp",35000),"Forbidden"),"revoked admin cannot mutate progression");
    check(denied(call(service,admin,a,"admin_catalog",{{"offset",0}}),"Forbidden"),"revoked admin cannot inspect catalog");
    check(denied(call(service,admin,a,"admin_map",{{"controller",target},{"room",255}}),"Forbidden"),
          "revoked admin cannot inspect map");
    check(denied(call(service,admin,a,"admin_combat",{{"controller",target}}),"Forbidden"),
          "revoked admin cannot inspect combat");
    check(denied(call(service,admin,a,"admin_monster_catalog",{{"offset",0}}),"Forbidden"),
          "revoked admin cannot enumerate monsters");
    check(denied(monsterAction(admin,a,"spawn",MONSTER_GOBLIN_SCIMITAR),"Forbidden"),
          "revoked admin cannot spawn monsters");
    check(denied(combatAction("force_end",playerTurn,"p:1",true),"Forbidden"),
          "revoked admin cannot advance a turn");
    check(call(service,admin,a,"admin_access").at("data").at("enabled").as_bool()==false,"revoked console hidden");
    check(number(call(service,player,p,"browser_state",{{"since","0"}}).at("data").at("character").at("gold"))==250,"revocation leaves game intact");
    std::cout<<"PASS admin authorization, progression, abilities, inventory, equipment, persistence, sync and revocation\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
