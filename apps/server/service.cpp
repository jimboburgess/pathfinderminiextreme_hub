#include "../runtime/performance.h"
#include "service.h"
#include "server_limits.h"
#include <stdexcept>
#include <charconv>
#include <iostream>
#include <limits>
#ifdef PFME_HAS_PLAYABLE
#include "runtime.h"
#include "character_saves.h"
#include "characters/items.h"
#endif

namespace pfme::server
{
namespace
{
json::object playerJson(const SessionPlayer& player)
{ return {{"player_id", player.id}, {"name", player.name}, {"room", player.room}, {"connected", player.connected}}; }
json::value roomJson(uint8_t room)
{ return room == NO_ROOM ? json::value(nullptr) : json::value(room); }
#ifdef PFME_HAS_PLAYABLE
json::object adminCharacterJson(PlayerID id,const runtime::BrowserCharacterView& c) {
    return {{"controller",id},{"name",c.name},{"class",c.characterClass},{"level",c.level},
        {"hp",c.hp},{"max_hp",c.maxHp},{"mp",c.mp},{"max_mp",c.maxMp},
        {"total_xp",c.totalXp},{"next_level_xp",c.nextLevelXp},{"gold",c.gold}};
}
json::object adminItemJson(const runtime::AdminItemView& item){
    return {{"slot",item.slot},{"item_id",item.itemId},{"quantity",item.quantity},
        {"enhancement",item.enhancement},{"properties",item.properties},{"name",item.name},
        {"description",item.description},{"stackable",item.stackable},{"equippable",item.equippable}};
}
json::object adminDetailsJson(PlayerID id,const runtime::AdminCharacterDetails& details){
    auto result=adminCharacterJson(id,details.character);
    json::array base;for(int score:details.baseAbilities)base.push_back(score);result["base_abilities"]=std::move(base);
    result["derived"]=json::object{{"bab",details.bab},{"fortitude",details.fortitude},
        {"reflex",details.reflex},{"will",details.will},{"melee_attack",details.meleeAttack},
        {"ranged_attack",details.rangedAttack},{"ac",details.character.armorClass}};
    json::array inventory,equipment;
    for(const auto& item:details.inventory)inventory.push_back(adminItemJson(item));
    for(const auto& item:details.equipment)equipment.push_back(adminItemJson(item));
    result["inventory"]=std::move(inventory);result["equipment"]=std::move(equipment);
    return result;
}
json::object adminMapJson(const runtime::AdminMapView& map){
    json::array rooms,tiles,flags,entities,environment;
    for(uint8_t room:map.rooms)rooms.push_back(room);
    for(uint8_t tile:map.tiles)tiles.push_back(tile);
    for(uint8_t flag:map.flags)flags.push_back(flag);
    for(const auto& feature:map.environment)environment.push_back(json::object{
        {"x",feature.x},{"y",feature.y},{"depth_ft",feature.depthFeet},
        {"kind",feature.kind},{"state",feature.state}});
    for(const auto& e:map.entities)entities.push_back(json::object{
        {"index",e.index},{"x",e.x},{"y",e.y},{"width",e.width},{"height",e.height},
        {"controller",e.controller},{"monster_id",e.monsterId},{"item_id",e.itemId},
        {"quantity",e.quantity},{"kind",e.kind},{"name",e.name},
        {"entity_id",e.entityId},{"admin_placed",e.adminPlaced},{"alive",e.alive}});
    return {{"room",map.room},{"room_type",map.roomType},{"actor_room",map.actorRoom},{"actor_x",map.actorX},
        {"actor_y",map.actorY},{"width",map.width},
        {"height",map.height},{"encounter_level",map.encounterLevel},
        {"rooms",std::move(rooms)},{"tiles",std::move(tiles)},
        {"flags",std::move(flags)},{"entities",std::move(entities)},
        {"environment",std::move(environment)}};
}
json::object adminCombatJson(const runtime::AdminCombatView& state){
    json::array order,events;
    for(const auto& e:state.order)order.push_back(json::object{
        {"entity_id",e.entityId},{"name",e.name},{"controller",e.controller},
        {"monster_id",e.monsterId},{"room",e.room},{"x",e.x},{"y",e.y},
        {"hp",e.hp},{"max_hp",e.maxHp},{"monster",e.monster},
        {"alive",e.alive},{"defeated",e.defeated},{"disconnected",e.disconnected},
        {"unable_to_act",e.unableToAct},{"movement",e.movement},
        {"standard_available",e.standardAvailable},{"ai_state",e.aiState},
        {"aware",e.aware},{"visible",e.visible},{"conditions",e.conditions}});
    for(const auto& e:state.events)events.push_back(json::object{
        {"at",e.at},{"encounter",e.encounter},{"turn",e.turn},
        {"kind",e.kind},{"actor",e.actor},{"detail",e.detail}});
    return {{"active",state.active},{"party_id",state.partyId},{"party_world",state.partyWorld},
        {"encounter",state.encounter},{"turn",state.turn},
        {"round",state.round},{"phase",state.phase},{"current_index",state.currentIndex},
        {"actor_id",state.actorId},{"turn_owner",state.turnOwner},
        {"turn_started_at",state.turnStartedAt},{"elapsed_ms",state.elapsedMs},
        {"actor_monster",state.actorMonster},{"watchdog_armed",state.watchdogArmed},
        {"watchdog_timeout_ms",state.watchdogTimeoutMs},
        {"watchdog_hard_limit_ms",state.watchdogHardLimitMs},
        {"watchdog_active_ms",state.watchdogActiveMs},
        {"watchdog_pending_kind",state.watchdogPendingKind},
        {"watchdog_pending_ms",state.watchdogPendingMs},
        {"last_watchdog_at",state.lastWatchdogAt},
        {"last_watchdog_reason",state.lastWatchdogReason},
        {"can_complete",state.canComplete},{"inconsistent",state.inconsistent},
        {"warning",state.warning},{"order",std::move(order)},
        {"events",std::move(events)}};
}
json::object adminAiJson(const runtime::AdminAiView& a){
    return {{"entity_id",a.entityId},{"name",a.name},{"monster_id",a.monsterId},
        {"ai_state",a.aiState},{"x",a.x},{"y",a.y},
        {"target_id",a.targetId},{"target_x",a.targetX},{"target_y",a.targetY},
        {"target_valid",a.targetValid},{"target_detected",a.targetDetected},
        {"aware",a.aware},{"line_of_sight",a.lineOfSight},
        {"path_available",a.pathAvailable},{"distance",a.distance},
        {"detection_range",a.detectionRange},{"movement",a.movement},
        {"move_available",a.moveAvailable},{"in_encounter",a.inEncounter},
        {"standard_available",a.standardAvailable},{"can_act",a.canAct},
        {"conditions",a.conditions},{"attacks",a.attacks},{"spells",a.spells},
        {"last_attempt",a.lastAttempt},{"last_result",a.lastResult}};
}
bool adminNumber(const Request& request,const char* key,uint64_t maximum,uint64_t& out){
    const auto* value=request.fields.if_contains(key);if(!value)return false;
    if(value->is_uint64())out=value->as_uint64();
    else if(value->is_int64()&&value->as_int64()>=0)out=static_cast<uint64_t>(value->as_int64());
    else return false;
    return out<=maximum;
}
json::value adminMutationValue(const runtime::AdminCharacterDetails& details,const runtime::AdminMutation& m){
    if(m.operation=="level")return json::object{{"level",details.character.level},
        {"total_xp",details.character.totalXp}};
    if(m.operation=="xp")return details.character.totalXp;
    constexpr const char* abilities[]={"str","dex","con","int","wis","cha"};
    for(unsigned i=0;i<6;++i)if(m.operation==abilities[i])return details.baseAbilities[i];
    ItemInstance item=m.operation=="item_add"?makeItemInstance(static_cast<ItemID>(m.value)):
        ItemInstance{static_cast<ItemID>(m.itemId),m.enhancement,m.properties};
    unsigned carried=0,equipped=0;
    for(const auto& entry:details.inventory)
        if(entry.itemId==item.itemID&&entry.enhancement==item.enhancementBonus&&entry.properties==item.weaponProperties)
            carried+=entry.quantity;
    for(const auto& entry:details.equipment)
        if(entry.itemId==item.itemID&&entry.enhancement==item.enhancementBonus&&entry.properties==item.weaponProperties)
            equipped+=entry.quantity;
    return json::object{{"item_id",static_cast<unsigned>(item.itemID)},{"enhancement",item.enhancementBonus},
        {"properties",item.weaponProperties},{"carried",carried},{"equipped",equipped}};
}
bool adminController(const Request& request,PlayerID& id) {
    uint64_t number=0;if(!adminNumber(request,"controller",runtime::NATIVE_CONTROLLER_CAPACITY-1,number))return false;
    if(number>=runtime::NATIVE_CONTROLLER_CAPACITY)return false;
    id=static_cast<PlayerID>(number);return true;
}
#endif
}
Service::Service(const SecretDigest& gate, uint32_t seed, bool partyMode,bool serveMode,Now now) : now_(std::move(now)),game_(partyMode),gate_(gate),serveMode_(serveMode)
{
#ifdef PFME_HAS_PLAYABLE
    seed_=seed;partyMode_=partyMode;lastTick_=now_();
#endif
    if (game_.initialize(seed) != SessionError::Ok) throw std::runtime_error("session initialization failed");
#ifdef PFME_HAS_PLAYABLE
    if(partyMode_)party_=std::make_unique<runtime::PartyRuntime>(game_,seed);
#else
    (void)partyMode;
#endif
}
std::string Service::hello(bool serveMode)
{ return json::serialize(response("", "hello", {{"authentication_required", true}, {"authentication",serveMode?"serve":"development"},{"navigation", "topology-only"}})); }
void Service::tick()
{
    perf::Scope measured(perf::metrics.tick);
    expireReservations();
#ifdef PFME_HAS_PLAYABLE
    const auto now=now_();
    const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(now-lastTick_).count();
    lastTick_=now;
    if(partyMode_) {
        for(PlayerID id=0;id<runtime::NATIVE_CONTROLLER_CAPACITY;++id)if(partyStarted_[id] && participants_[id].activeConnection) {
            if(now-partyLastInput_[id]>std::chrono::milliseconds(1500))
                party_->input(participants_[id].handle,participants_[id].activeConnection,"release",false);
        }
        bool allocated=false;for(bool started:partyStarted_)allocated=allocated||started;
        if(allocated)party_->tick(static_cast<uint32_t>(std::min<int64_t>(elapsed,100)));
        return;
    }
    if(runtime::isValidController(playOwner_) && !playRetired_ && participants_[playOwner_].activeConnection) {
        if(now-lastInput_>std::chrono::milliseconds(1500)) runtime::releaseInputs();
        runtime::advance(static_cast<uint32_t>(std::min<int64_t>(elapsed,100)));
    }
#endif
}
void Service::detach(ConnectionState& connection)
{
    bool reserved=false;
    if (runtime::isValidController(connection.player))
    {
        auto& participant = participants_[connection.player];
        if (participant.occupied && participant.activeConnection == connection.serial)
        {
#ifdef PFME_HAS_PLAYABLE
            if(partyMode_ && partyStarted_[connection.player])party_->detach(participant.handle,connection.serial);
            else if(connection.player==playOwner_) runtime::releaseInputs();
#endif
            game_.disconnect(participant.handle);
            participant.activeConnection = 0;reserved=true;
        }
    }
    if(connection.authenticated&&!connection.verifiedPrincipal.empty()){
        for(const auto& p:participants_)if(p.occupied&&p.ownerPrincipal==connection.verifiedPrincipal)reserved=true;
        leases_.detach(connection.verifiedPrincipal,connection.serial,reserved,now_());
    }
    connection.player = INVALID_PLAYER_ID;
}
Reply Service::handle(ConnectionState& connection, std::string_view message)
{
    try
    {
        const auto now = now_();
        if (now - connection.window >= std::chrono::seconds(1))
        { connection.window = now; connection.commands = 0; }
        if (++connection.commands > COMMANDS_PER_SECOND)
            return {json::serialize(failure("", "RateLimited")), true};
        Request request;
        std::string error;
        if (!parseRequest(message, request, error)) return {json::serialize(failure(request.id, error)), false};
        if(serveMode_) {
            if(connection.verifiedPrincipal.empty())return {json::serialize(failure(request.id,"IdentityRequired")),true};
            uint64_t sequence=0;const auto parsed=std::from_chars(request.id.data(),request.id.data()+request.id.size(),sequence);
            if(request.id.empty()||request.id.front()=='0'||parsed.ec!=std::errc{}||parsed.ptr!=request.id.data()+request.id.size()||sequence<=connection.lastRequest)
                return {json::serialize(failure(request.id,"ReplayRejected")),true};
            connection.lastRequest=sequence;
            auto found=principalBudgets_.find(connection.verifiedPrincipal);
            if(found==principalBudgets_.end()) {
                if(principalBudgets_.size()>=32)return {json::serialize(failure(request.id,"Capacity")),true};
                found=principalBudgets_.emplace(connection.verifiedPrincipal,PrincipalBudget{}).first;
            }
            auto& budget=found->second;
            if(now-budget.window>=std::chrono::seconds(1)){budget.window=now;budget.requests=0;}
            if(++budget.requests>COMMANDS_PER_SECOND)return {json::serialize(failure(request.id,"RateLimited")),true};
        }
        ++requests_;auto result = dispatch(connection, request);
        if(result.at("ok").as_bool()){
            if(request.type=="reconnect")++reconnects_;
            if(request.type=="screen"){const auto& data=result.at("data").as_object();if(data.at("offset").as_uint64()==0){++frames_;unchanged_+=data.at("total").as_uint64()==0;}}
        }else{auto code=result.at("error").as_object().at("code").as_string();full_+=code=="ServerFull";authFailures_+=code=="AuthenticationFailed"; }
#ifdef PFME_HAS_PLAYABLE
        // Audio uses the existing authenticated reply channel and server-owned
        // cursor. A client cannot select a different listener or fetch history.
        if(partyMode_ && connection.authenticated && runtime::isValidController(connection.player) && partyStarted_[connection.player]) {
            const auto& participant=participants_[connection.player];runtime::AudioBatch batch;
            if(participant.activeConnection==connection.serial &&
               party_->audio(participant.handle,connection.serial,connection.audioCursor,!connection.audioReady,batch)) {
                json::array events;
                for(std::size_t i=0;i<batch.count;++i) {
                    const auto& event=batch.events[i];
                    events.push_back(json::array{std::to_string(event.sequence),event.at,event.frequency,event.duty});
                }
                result["audio"]=json::object{{"cursor",std::to_string(batch.cursor)},{"now_ms",batch.now},
                    {"frequency",batch.frequency},{"duty",batch.duty},{"reset",batch.reset},{"events",std::move(events)}};
                connection.audioCursor=batch.cursor;connection.audioReady=true;
            }
        }
#endif
        std::string text;{perf::Scope measured(perf::metrics.serialize);text = json::serialize(result);}
        if(perf::enabled() && runtime::isValidController(connection.player))perf::metrics.wireBytes[connection.player]+=text.size();
        bytes_+=text.size();
        if (text.size() > MAX_RESPONSE_BYTES) return {json::serialize(failure(request.id, "ResponseLimit")), true};
        return {std::move(text), connection.authFailures >= AUTH_FAILURE_LIMIT};
    }
    catch (...)
    { return {json::serialize(failure("", "InternalError")), true}; }
}
json::object Service::dispatch(ConnectionState& connection, const Request& request)
{
    auto fail = [&](const std::string& code) { return failure(request.id, code); };
    auto ok = [&](json::object data = {}) { return response(request.id, request.type, std::move(data)); };
    if (request.type == "hello")
        return fieldsAre(request, {}) ? ok({{"authentication_required", !connection.authenticated}}) : fail("InvalidRequest");
    if (request.type == "authenticate")
    {
        if (connection.authenticated) return fail("AlreadyAuthenticated");
        if(serveMode_) {
            if(!fieldsAre(request,{})||connection.verifiedPrincipal.empty())return fail("AuthenticationFailed");
            expireReservations();
            if(!leases_.admit(connection.verifiedPrincipal,connection.serial)){lifecycle("SERVER_FULL",connection);return fail("ServerFull");}
            connection.identity=randomCredential();connection.authenticated=true;lifecycle("AUTHENTICATED",connection);
            return ok({{"authentication","serve"}});
        }
        std::string secret;
        SecretDigest candidate{};
        if (!fieldsAre(request, {"secret"}) || !textField(request, "secret", 64, secret) ||
            !credentialDigest(secret, candidate) || !sameDigest(candidate, gate_))
        { ++connection.authFailures; return fail("AuthenticationFailed"); }
        connection.identity = randomCredential();
        connection.authenticated = true;
        return ok({{"connection_id", connection.identity}});
    }
    if (!connection.authenticated) return fail("NotAuthenticated");
#ifdef PFME_HAS_PLAYABLE
    if(request.type=="admin_access")return fieldsAre(request,{})?ok({{"enabled",serveMode_&&partyMode_&&connection.adminAuthorized}}):fail("InvalidRequest");
    if(request.type=="admin_roster"||request.type=="admin_character"||request.type=="admin_set"||
       request.type=="admin_catalog"||request.type=="admin_mutate"||
       request.type=="admin_map"||request.type=="admin_map_action"||
       request.type=="admin_combat"||request.type=="admin_combat_monster"||
       request.type=="admin_combat_action"||
       request.type=="admin_monster_catalog"||request.type=="admin_monster_action") {
        if(!serveMode_||!partyMode_||!connection.adminAuthorized||connection.verifiedPrincipal.empty())return fail("Forbidden");
        if(request.type=="admin_monster_catalog"){
            uint64_t offset=0;
            if(!fieldsAre(request,{"offset"})||
               !adminNumber(request,"offset",UINT16_MAX,offset))return fail("InvalidRequest");
            std::vector<runtime::AdminMonsterDefinition> rows;uint16_t next=UINT16_MAX;
            runtime::adminMonsterCatalog(static_cast<uint16_t>(offset),rows,next);
            json::array monsters;
            for(const auto& row:rows){
                json::array variants;for(uint8_t variant:row.variants)variants.push_back(variant);
                monsters.push_back(json::object{{"monster_id",row.monsterId},
                    {"name",row.name},{"theme_id",row.themeId},{"theme",row.theme},
                    {"min_level",row.minLevel},{"cr",row.cr},{"role",row.role},
                    {"width",row.width},{"height",row.height},
                    {"variants",std::move(variants)}});
            }
            return ok({{"monsters",std::move(monsters)},{"offset",offset},
                {"next",next!=UINT16_MAX?json::value(next):json::value(nullptr)}});
        }
        if(request.type=="admin_catalog") {
            uint64_t offset=0;if(!fieldsAre(request,{"offset"})||!adminNumber(request,"offset",ITEM_COUNT,offset))return fail("InvalidRequest");
            json::array items;constexpr unsigned page=24;unsigned cursor=static_cast<unsigned>(offset);
            while(cursor<ITEM_COUNT&&items.size()<page){
                const auto id=static_cast<ItemID>(cursor++);const Item* item=getItem(id);
                if(!item||!isValidItemInstance(makeItemInstance(id)))continue;
                items.push_back(json::object{{"item_id",static_cast<unsigned>(id)},{"name",item->name},{"description",item->description?item->description:""},
                    {"type",static_cast<unsigned>(item->type)},{"stackable",item->stackable}});
            }
            return ok({{"items",std::move(items)},{"offset",offset},{"next",cursor<ITEM_COUNT?json::value(cursor):json::value(nullptr)}});
        }
        if(request.type=="admin_roster") {
            if(!fieldsAre(request,{}))return fail("InvalidRequest");
            std::map<std::string,json::array> groups;
            for(PlayerID id=0;id<runtime::NATIVE_CONTROLLER_CAPACITY;++id) {
                if(!partyStarted_[id]||!participants_[id].occupied||!participants_[id].activeConnection)continue;
                runtime::BrowserCharacterView c;PartySnapshot party;
                if(!party_->adminInspect(id,c,party))continue;
                const std::string key=party.id.high||party.id.low?
                    std::to_string(party.id.high)+":"+std::to_string(party.id.low):"solo:"+std::to_string(id);
                groups[key].push_back(adminCharacterJson(id,c));
            }
            json::array parties;
            for(auto& group:groups)parties.push_back(json::object{{"id",group.first},{"players",std::move(group.second)}});
            return ok({{"parties",std::move(parties)}});
        }
        PlayerID id=INVALID_PLAYER_ID;
        if(!adminController(request,id))return fail("InvalidRequest");
        if(request.type=="admin_monster_action"){
            if(!fieldsAre(request,{"controller","operation","room","x","y",
                "monster_id","variant","quantity","entity_id","entity_ids"}))
                return fail("InvalidRequest");
            runtime::AdminMonsterMutation mutation;
            if(!textField(request,"operation",16,mutation.operation))
                return fail("InvalidRequest");
            const auto* entityId=request.fields.if_contains("entity_id");
            if(!entityId||!entityId->is_string()||entityId->as_string().size()>32)
                return fail("InvalidRequest");
            mutation.entityId.assign(entityId->as_string().data(),entityId->as_string().size());
            uint64_t room=0,x=0,y=0,monsterId=0,variant=0,quantity=0;
            if(!adminNumber(request,"room",UINT8_MAX,room)||
               !adminNumber(request,"x",UINT8_MAX,x)||
               !adminNumber(request,"y",UINT8_MAX,y)||
               !adminNumber(request,"monster_id",UINT8_MAX,monsterId)||
               !adminNumber(request,"variant",3,variant)||
               !adminNumber(request,"quantity",5,quantity))return fail("InvalidValue");
            mutation.room=static_cast<uint8_t>(room);
            mutation.x=static_cast<uint8_t>(x);mutation.y=static_cast<uint8_t>(y);
            mutation.monsterId=static_cast<uint8_t>(monsterId);
            mutation.variant=static_cast<uint8_t>(variant);
            mutation.quantity=static_cast<uint8_t>(quantity);
            const auto* ids=request.fields.if_contains("entity_ids");
            if(!ids||!ids->is_array()||ids->as_array().size()>16)
                return fail("InvalidRequest");
            for(const auto& value:ids->as_array()){
                if(!value.is_string()||value.as_string().size()>32)
                    return fail("InvalidRequest");
                mutation.selectedIds.emplace_back(value.as_string().c_str());
            }
            runtime::AdminMonsterResult result;std::string reason;
            if(!partyStarted_[id]||!participants_[id].activeConnection||
               !party_->adminMonsterAction(id,mutation,result,reason))
                return fail(reason.empty()?"InvalidRequest":reason);
            json::array created;
            for(const auto& entity:result.created)
                created.push_back(json::object{{"entity_id",entity.entityId},
                    {"name",entity.name},{"room",entity.room},{"x",entity.x},{"y",entity.y}});
            const json::value removed=result.removed.entityId.empty()?json::value(nullptr):
                json::value(json::object{{"entity_id",result.removed.entityId},
                    {"name",result.removed.name},{"room",result.removed.room},
                    {"x",result.removed.x},{"y",result.removed.y}});
            std::clog<<json::serialize(json::object{{"event","ADMIN_MONSTER_ACTION"},
                {"administrator",connection.verifiedPrincipal},{"controller",id},
                {"operation",mutation.operation},{"room",mutation.room},
                {"x",mutation.x},{"y",mutation.y},{"monster_id",mutation.monsterId},
                {"variant",mutation.variant},{"quantity",mutation.quantity},
                {"created",created},{"removed",removed}})<<'\n';
            return ok({{"created",std::move(created)},{"removed",removed},
                {"encounter_active",result.encounterActive}});
        }
        if(request.type=="admin_combat"){
            if(!fieldsAre(request,{"controller"}))return fail("InvalidRequest");
            runtime::AdminCombatView view;std::string reason;
            if(!partyStarted_[id]||!participants_[id].activeConnection||
               !party_->adminCombat(id,view,reason))return fail(reason.empty()?"CharacterUnavailable":reason);
            return ok({{"combat",adminCombatJson(view)}});
        }
        if(request.type=="admin_combat_monster"){
            std::string entityId;
            if(!fieldsAre(request,{"controller","entity_id"})||
               !textField(request,"entity_id",24,entityId))return fail("InvalidRequest");
            runtime::AdminAiView view;std::string reason;
            if(!partyStarted_[id]||!participants_[id].activeConnection||
               !party_->adminCombatMonster(id,entityId,view,reason))
                return fail(reason.empty()?"StaleEntity":reason);
            return ok({{"monster",adminAiJson(view)}});
        }
        if(request.type=="admin_combat_action"){
            std::string action,actorId;uint64_t encounter=0,turn=0;
            const auto* confirmation=request.fields.if_contains("confirmed");
            if(!fieldsAre(request,{"controller","action","encounter","turn","actor_id","confirmed"})||
               !textField(request,"action",16,action)||!textField(request,"actor_id",24,actorId)||
               !adminNumber(request,"encounter",UINT32_MAX,encounter)||
               !adminNumber(request,"turn",UINT32_MAX,turn)||
               !confirmation||!confirmation->is_bool())return fail("InvalidRequest");
            runtime::AdminCombatView view;std::string reason;
            if(!partyStarted_[id]||!participants_[id].activeConnection||
               !party_->adminCombatAction(id,action,static_cast<uint32_t>(encounter),
                   static_cast<uint32_t>(turn),actorId,confirmation->as_bool(),view,reason))
                return fail(reason.empty()?"InvalidRequest":reason);
            std::clog<<json::serialize(json::object{{"event","ADMIN_COMBAT_ACTION"},
                {"administrator",connection.verifiedPrincipal},{"controller",id},
                {"operation",action},{"encounter",encounter},{"turn",turn},
                {"actor",actorId}})<<'\n';
            return ok({{"combat",adminCombatJson(view)}});
        }
        if(request.type=="admin_map"){
            uint64_t room=0;
            if(!fieldsAre(request,{"controller","room"})||!adminNumber(request,"room",UINT8_MAX,room))return fail("InvalidRequest");
            runtime::AdminMapView map;std::string reason;
            if(!partyStarted_[id]||!participants_[id].activeConnection||
               !party_->adminMap(id,static_cast<uint8_t>(room),map,reason))
                return fail(reason.empty()?"DungeonUnavailable":reason);
            return ok({{"map",adminMapJson(map)}});
        }
        if(request.type=="admin_map_action"){
            if(!fieldsAre(request,{"controller","operation","room","x","y","index",
                "monster_id","item_id","quantity","from_room","from_x","from_y"}))return fail("InvalidRequest");
            runtime::AdminMapMutation mutation;
            if(!textField(request,"operation",16,mutation.operation))return fail("InvalidRequest");
            uint64_t values[10]{};
            constexpr const char* keys[]={"room","x","y","index","monster_id","item_id","quantity","from_room","from_x","from_y"};
            for(unsigned i=0;i<10;++i)if(!adminNumber(request,keys[i],UINT8_MAX,values[i]))return fail("InvalidValue");
            mutation.room=static_cast<uint8_t>(values[0]);mutation.x=static_cast<uint8_t>(values[1]);
            mutation.y=static_cast<uint8_t>(values[2]);mutation.index=static_cast<uint8_t>(values[3]);
            mutation.monsterId=static_cast<uint8_t>(values[4]);mutation.itemId=static_cast<uint8_t>(values[5]);
            mutation.quantity=static_cast<uint8_t>(values[6]);mutation.fromRoom=static_cast<uint8_t>(values[7]);
            mutation.fromX=static_cast<uint8_t>(values[8]);mutation.fromY=static_cast<uint8_t>(values[9]);
            runtime::AdminMapView before,after;std::string reason;
            if(!partyStarted_[id]||!participants_[id].activeConnection||
               !party_->adminMap(id,mutation.room,before,reason))
                return fail(reason.empty()?"DungeonUnavailable":reason);
            uint8_t oldRoom=before.actorRoom,oldX=0,oldY=0,oldQuantity=0;
            if(mutation.operation=="player_move"){
                runtime::AdminMapView origin;
                if(!party_->adminMap(id,oldRoom,origin,reason))return fail("DungeonUnavailable");
                for(const auto& e:origin.entities)if(e.kind=="player"&&e.controller==id){oldX=e.x;oldY=e.y;break;}
            }else{oldRoom=mutation.room;oldX=mutation.fromX;oldY=mutation.fromY;
                if(mutation.operation=="item_remove")
                    for(const auto& e:before.entities)if(e.index==mutation.index&&e.kind=="item"){
                        oldX=e.x;oldY=e.y;oldQuantity=e.quantity;break;
                    }
            }
            if(!party_->adminMapAction(id,mutation,reason))return fail(reason.empty()?"InvalidRequest":reason);
            if(!party_->adminMap(id,mutation.room,after,reason))return fail("InternalError");
            uint8_t logIndex=mutation.index;
            if(mutation.operation=="item_place")for(const auto& e:after.entities)
                if(e.kind=="item"&&e.adminPlaced&&e.x==mutation.x&&e.y==mutation.y&&e.itemId==mutation.itemId){
                    logIndex=e.index;break;
                }
            const json::value oldState=mutation.operation=="item_place"?json::value(nullptr):
                json::value(json::object{{"room",oldRoom},{"x",oldX},{"y",oldY},
                    {"item_id",mutation.operation=="item_remove"?mutation.itemId:0},
                    {"quantity",oldQuantity},
                    {"monster_id",mutation.operation=="monster_move"?mutation.monsterId:0}});
            const json::value newState=mutation.operation=="item_remove"?json::value(nullptr):
                json::value(json::object{{"room",mutation.room},{"x",mutation.x},{"y",mutation.y},
                    {"item_id",mutation.operation=="item_place"?mutation.itemId:0},
                    {"quantity",mutation.operation=="item_place"?mutation.quantity:0},
                    {"monster_id",mutation.operation=="monster_move"?mutation.monsterId:0}});
            std::clog<<json::serialize(json::object{{"event","ADMIN_MAP_EDIT"},
                {"administrator",connection.verifiedPrincipal},{"controller",id},
                {"operation",mutation.operation},{"entity_index",logIndex},
                {"monster_id",mutation.monsterId},{"item_id",mutation.itemId},
                {"quantity",mutation.quantity},
                {"before",oldState},{"after",newState}})<<'\n';
            return ok({{"map",adminMapJson(after)}});
        }
        if(request.type=="admin_character") {
            if(!fieldsAre(request,{"controller"}))return fail("InvalidRequest");
            runtime::AdminCharacterDetails details;
            if(!partyStarted_[id]||!participants_[id].activeConnection||!party_->adminDetails(id,details))return fail("CharacterUnavailable");
            return ok({{"character",adminDetailsJson(id,details)}});
        }
        if(request.type=="admin_mutate") {
            if(!fieldsAre(request,{"controller","operation","value","slot","item_id","enhancement","properties","quantity"}))return fail("InvalidRequest");
            runtime::AdminMutation mutation;
            if(!textField(request,"operation",16,mutation.operation))return fail("InvalidRequest");
            uint64_t value=0,slot=0,itemId=0,enhancement=0,properties=0,quantity=0;
            if(!adminNumber(request,"value",UINT32_MAX,value)||!adminNumber(request,"slot",UINT8_MAX,slot)||
               !adminNumber(request,"item_id",UINT8_MAX,itemId)||!adminNumber(request,"enhancement",5,enhancement)||
               !adminNumber(request,"properties",UINT8_MAX,properties)||!adminNumber(request,"quantity",UINT8_MAX,quantity))return fail("InvalidValue");
            mutation.value=static_cast<uint32_t>(value);mutation.slot=static_cast<uint8_t>(slot);
            mutation.itemId=static_cast<uint8_t>(itemId);mutation.enhancement=static_cast<int8_t>(enhancement);
            mutation.properties=static_cast<uint8_t>(properties);mutation.quantity=static_cast<uint8_t>(quantity);
            runtime::AdminCharacterDetails before,after;
            if(!partyStarted_[id]||!participants_[id].activeConnection||!party_->adminDetails(id,before))return fail("CharacterUnavailable");
            std::string reason;
            if(!party_->adminMutate(id,mutation,reason))return fail(reason.empty()?"InvalidRequest":reason);
            if(!party_->adminDetails(id,after))return fail("InternalError");
            std::clog<<json::serialize(json::object{{"event","ADMIN_CHARACTER_EDIT"},
                {"administrator",connection.verifiedPrincipal},{"controller",id},{"character",before.character.name},
                {"operation",mutation.operation},{"before",adminMutationValue(before,mutation)},
                {"after",adminMutationValue(after,mutation)}})<<'\n';
            return ok({{"character",adminDetailsJson(id,after)}});
        }
        if(!fieldsAre(request,{"controller","field","value"}))return fail("InvalidRequest");
        std::string field;
        if(!textField(request,"field",4,field)||(field!="hp"&&field!="mp"&&field!="gold"))return fail("InvalidRequest");
        const auto* requested=request.fields.if_contains("value");uint64_t amount=0;
        if(requested&&requested->is_uint64())amount=requested->as_uint64();
        else if(requested&&requested->is_int64()&&requested->as_int64()>=0)amount=static_cast<uint64_t>(requested->as_int64());
        else return fail("InvalidValue");
        if(amount>UINT32_MAX)return fail("InvalidValue");
        runtime::BrowserCharacterView before,after;PartySnapshot party;
        if(!partyStarted_[id]||!participants_[id].activeConnection||!party_->adminInspect(id,before,party))return fail("CharacterUnavailable");
        if(!party_->adminSet(id,field,static_cast<uint32_t>(amount)))return fail("InvalidValue");
        if(!party_->adminInspect(id,after,party))return fail("InternalError");
        runtime::AdminCharacterDetails details;
        if(!party_->adminDetails(id,details))return fail("InternalError");
        const uint32_t old=field=="hp"?static_cast<uint32_t>(before.hp):field=="mp"?static_cast<uint32_t>(before.mp):before.gold;
        std::clog<<json::serialize(json::object{{"event","ADMIN_CHARACTER_EDIT"},{"administrator",connection.verifiedPrincipal},
            {"controller",id},{"character",before.name},{"field",field},{"before",old},{"after",amount}})<<'\n';
        return ok({{"character",adminDetailsJson(id,details)}});
    }
#include "playable_service.inc"
    if((partyMode_ || runtime::isValidController(playOwner_)) && (request.type=="move" || request.type=="map" || request.type=="events"))
        return fail("RuntimeMode");
#endif
    if (request.type == "join")
    {
        if (runtime::isValidController(connection.player)) return fail("AlreadyBound");
        std::string name;
        if (!fieldsAre(request, {"name"}) || !textField(request, "name", NETWORK_PLAYER_NAME_SIZE - 1, name))
            return fail("InvalidRequest");
        if(serveMode_)for(const auto& p:participants_)
            if(p.occupied&&p.ownerPrincipal==connection.verifiedPrincipal)return fail("ResumeRequired");
        const std::string token = randomCredential();
        SecretDigest proof{};
        if (!credentialDigest(token, proof)) return fail("InternalError");
        PlayerHandle handle;
        const auto result = game_.join(name.c_str(), handle);
        if (result != SessionError::Ok) return fail(game_.banks()>1&&result==SessionError::Full?"ServerFull":sessionErrorName(result));
        SessionPlayer player;
        game_.player(handle, player);
        auto& participant = participants_[player.id];
        participant.occupied = true;
        participant.activeConnection = connection.serial;
        participant.handle = handle;
        participant.proof = proof;
        if(serveMode_)participant.ownerPrincipal=connection.verifiedPrincipal;
        connection.player = player.id;lifecycle("CHARACTER_BOUND",connection);
        if(serveMode_)return ok({{"player",playerJson(player)},{"ownership","verified-identity"}});
        return ok({{"player", playerJson(player)}, {"reconnect_token", token}});
    }
    if (request.type == "reconnect")
    {
        if (runtime::isValidController(connection.player)) return fail("AlreadyBound");
        if(serveMode_) {
            if(!fieldsAre(request,{}))return fail("OwnershipRequired");
            for(PlayerID id=0;id<runtime::NATIVE_CONTROLLER_CAPACITY;++id) {
                auto& p=participants_[id];if(!p.occupied||p.ownerPrincipal!=connection.verifiedPrincipal)continue;
                if(p.activeConnection){
#ifdef PFME_HAS_PLAYABLE
                    if(partyMode_&&partyStarted_[id])party_->detach(p.handle,p.activeConnection);
#endif
                    game_.disconnect(p.handle);p.activeConnection=0;
                }
                lifecycle("RECONNECTING",connection);
                const auto error=game_.reconnect(p.handle);if(error!=SessionError::Ok)return fail(sessionErrorName(error));
                p.activeConnection=connection.serial;connection.player=id;lifecycle("RECONNECTED",connection);
                SessionPlayer player;game_.player(p.handle,player);return ok({{"player",playerJson(player)}});
            }
            return fail("NoCharacter");
        }
        std::string token;
        SecretDigest proof{};
        if (!fieldsAre(request, {"token"}) || !textField(request, "token", 64, token) ||
            !credentialDigest(token, proof)) return fail("OwnershipRequired");
        PlayerID found = INVALID_PLAYER_ID;
        for (PlayerID i = 0; i < runtime::NATIVE_CONTROLLER_CAPACITY; ++i)
        {
            const bool match = sameDigest(participants_[i].proof, proof);
            if (match && participants_[i].occupied) found = i;
        }
        if (!runtime::isValidController(found)) return fail("OwnershipRequired");
        auto& participant = participants_[found];
        if (participant.activeConnection != 0) return fail("AlreadyConnected");
        const auto result = game_.reconnect(participant.handle);
        if (result != SessionError::Ok) return fail(sessionErrorName(result));
        participant.activeConnection = connection.serial;
        connection.player = found;
        SessionPlayer player;
        game_.player(participant.handle, player);
        return ok({{"player", playerJson(player)}});
    }
    if (request.type == "move" || request.type == "disconnect" || request.type == "leave")
    {
        if (!fieldsAre(request, request.type == "move" ?
                       std::initializer_list<std::string_view>{"direction"} : std::initializer_list<std::string_view>{}))
            return fail("InvalidRequest");
        if (!runtime::isValidController(connection.player)) return fail("NotBound");
        auto& participant = participants_[connection.player];
        if (participant.activeConnection != connection.serial) return fail("OwnershipRequired");
        if (request.type == "disconnect") { detach(connection); return ok(); }
        if (request.type == "leave")
        {
#ifdef PFME_HAS_PLAYABLE
            if(partyMode_ && partyStarted_[connection.player]) {
                if(!party_->leave(participant.handle,connection.serial))return fail("AdventureBusy");
                partyStarted_[connection.player]=false;partyScreen(connection.player).reset();
            } else
#endif
            {
                const auto result=game_.leave(participant.handle);
                if(result!=SessionError::Ok)return fail(sessionErrorName(result));
            }
#ifdef PFME_HAS_PLAYABLE
            if(connection.player==playOwner_) { runtime::releaseInputs(); playRetired_=true; }
#endif
            participant = Participant{};
            connection.player = INVALID_PLAYER_ID;
            return ok();
        }
        std::string direction;
        if (!textField(request, "direction", 5, direction)) return fail("InvalidDirection");
        Direction d;
        if (direction == "north") d = DIR_NORTH;
        else if (direction == "east") d = DIR_EAST;
        else if (direction == "south") d = DIR_SOUTH;
        else if (direction == "west") d = DIR_WEST;
        else return fail("InvalidDirection");
        const auto result = game_.move(participant.handle, d);
        if (result != SessionError::Ok) return fail(sessionErrorName(result));
        SessionPlayer player;
        game_.player(participant.handle, player);
        return ok({{"player", playerJson(player)}});
    }
    if (request.type == "players")
    {
        if (!fieldsAre(request, {})) return fail("InvalidRequest");
        json::array players;
#ifdef PFME_HAS_PLAYABLE
        if(partyMode_){
            if(!runtime::isValidController(connection.player))return fail("NotBound");
            PartySnapshot party;
            if(partyStarted_[connection.player]&&party_->status(participants_[connection.player].handle,connection.serial,party)){
                for(const auto& member:party.members)if(member.occupied)players.push_back(json::object{{"player_id",member.player},{"name",member.profile.displayName},{"connected",member.connected}});
            }else{SessionPlayer own;if(game_.player(participants_[connection.player].handle,own)==SessionError::Ok)players.push_back(playerJson(own));}
            return ok({{"players",std::move(players)}});
        }
#endif
        for (PlayerID i = 0; i < runtime::NATIVE_CONTROLLER_CAPACITY; ++i)
        { SessionPlayer player; if (game_.player(i, player) == SessionError::Ok) players.push_back(playerJson(player)); }
        return ok({{"players", std::move(players)}, {"event_cursor", std::to_string(game_.latestSequence())}});
    }
    if (request.type == "map")
    {
        if (!fieldsAre(request, {})) return fail("InvalidRequest");
        json::array rooms;
        const auto& topology = game_.dungeon();
        for (uint8_t i = 0; i < topology.roomCount; ++i)
        {
            const auto& room = topology.rooms[i];
            rooms.push_back(json::object{{"room", i}, {"north", roomJson(room.north)},
                {"east", roomJson(room.east)}, {"south", roomJson(room.south)}, {"west", roomJson(room.west)}});
        }
        return ok({{"navigation", "topology-only"}, {"rooms", std::move(rooms)}});
    }
    if (request.type == "events")
    {
        uint64_t cursor;
        if (!fieldsAre(request, {"since"}) || !cursorField(request, cursor)) return fail("InvalidRequest");
        SessionEvents events;
        const auto result = game_.eventsSince(cursor, events);
        if (result != SessionError::Ok && result != SessionError::HistoryGap) return fail(sessionErrorName(result));
        json::array items;
        for (std::size_t i = 0; i < events.count; ++i)
        {
            const auto& e = events.events[i];
            items.push_back(json::object{{"sequence", std::to_string(e.sequence)},
                {"type", sessionEventName(e.type)},
                {"player_id", runtime::isValidController(e.player) ? json::value(e.player) : json::value(nullptr)},
                {"from", roomJson(e.fromRoom)}, {"room", roomJson(e.room)}, {"text", e.text}});
        }
        auto reply = ok({{"oldest", std::to_string(events.oldest)}, {"newest", std::to_string(events.newest)},
            {"gap", events.gap}, {"events", std::move(items)}});
        if (events.gap) { reply["ok"] = false; reply["error"] = json::object{{"code", "HistoryGap"}}; }
        return reply;
    }
    if (request.type == "ping") return fieldsAre(request, {}) ? ok() : fail("InvalidRequest");
    return fail("UnknownCommand");
}
void Service::lifecycle(const char* event,const ConnectionState& c,const char* reason){
 json::object out{{"event",event},{"connection",c.serial},{"reason",reason}};
 if(!c.verifiedPrincipal.empty())out["account"]=std::to_string(std::hash<std::string>{}(c.verifiedPrincipal));
 if(runtime::isValidController(c.player))out["controller"]=c.player;
 std::clog<<json::serialize(out)<<'\n';
}
json::object Service::describe(ConnectionState& c){
 json::object out{{"connection",c.serial}};
 if(!c.verifiedPrincipal.empty())out["account"]=std::to_string(std::hash<std::string>{}(c.verifiedPrincipal));
 if(runtime::isValidController(c.player)){
  out["controller"]=c.player;
#ifdef PFME_HAS_PLAYABLE
  PartySnapshot p;if(partyMode_&&partyStarted_[c.player]&&party_->status(participants_[c.player].handle,c.serial,p)){
   out["party"]=std::to_string(p.id.high)+":"+std::to_string(p.id.low);out["player_id"]=runtime::nativePartyPlayerID(c.player);
  }
#endif
 }
 return out;
}
json::object Service::metrics()const{return {{"requests",requests_},{"reconnects",reconnects_},{"reconnect_expired",expirations_},{"server_full",full_},{"auth_failures",authFailures_},{"frames_requested",frames_},{"unchanged_frames",unchanged_},{"reply_bytes",bytes_},{"reserved_accounts",leases_.size()}};}
void Service::expireReservations(){
 const auto now=now_();for(auto& lease:leases_.entries)if(leases_.expired(lease,now)){
  bool safe=true;
  for(unsigned id=0;id<runtime::NATIVE_CONTROLLER_CAPACITY;++id){auto& p=participants_[id];if(!p.occupied||p.ownerPrincipal!=lease.principal)continue;
   if(p.activeConnection){safe=false;break;}
#ifdef PFME_HAS_PLAYABLE
   if(partyMode_&&partyStarted_[id]){if(!party_->expire(p.handle)){safe=false;break;}partyStarted_[id]=false;partyScreen(id).reset();}
   else
#endif
   if(game_.leave(p.handle)!=SessionError::Ok){safe=false;break;}
   ConnectionState expired;expired.player=id;expired.verifiedPrincipal=p.ownerPrincipal;lifecycle("RECONNECT_EXPIRED",expired);++expirations_;p=Participant{};
  }
  if(safe){principalBudgets_.erase(lease.principal);lease=AccountLeases::Entry{};}
 }
 for(auto it=principalBudgets_.begin();it!=principalBudgets_.end();)if(!leases_.find(it->first)&&now-it->second.window>=std::chrono::seconds(1))it=principalBudgets_.erase(it);else ++it;
}

}
