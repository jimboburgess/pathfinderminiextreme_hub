#pragma once
#include "session/game_session.h"
#include "session/party_registry.h"
#include "audio_stream.h"
#include <memory>
#include <string>
namespace pfme { namespace runtime {
struct BrowserPresentation;
struct BrowserCharacterView;
struct AdminCharacterDetails;
struct AdminMutation;
struct AdminMapView;
struct AdminMapMutation;
struct AdminMonsterMutation;
struct AdminMonsterResult;
struct AdminCombatView;
struct AdminAiView;
// Authentication and capability validation stay in Service/GameSession. This
// adapter leases production controllers to already verified capabilities.
class SessionBank;
class PartyRuntime {
public:
    PartyRuntime(GameSession&,uint32_t seed);
    PartyRuntime(SessionBank&,uint32_t seed);
    ~PartyRuntime();
    bool start(const PlayerHandle&,uint64_t serial,const std::string& verifiedPrincipal="");
    bool input(const PlayerHandle&,uint64_t serial,const std::string&,bool);
    const uint16_t* pixels(const PlayerHandle&,uint64_t serial);
    bool audio(const PlayerHandle&,uint64_t serial,uint64_t since,bool fresh,AudioBatch&);
    void detach(const PlayerHandle&,uint64_t serial);
    bool leave(const PlayerHandle&,uint64_t serial);
    bool emergencyExit(const PlayerHandle&,uint64_t serial);
    bool expire(const PlayerHandle&);
    void tick(uint32_t milliseconds);
    bool status(const PlayerHandle&,uint64_t serial,PartySnapshot&);
    bool presentation(const PlayerHandle&,uint64_t serial,uint64_t messageCursor,BrowserPresentation&);
    bool adminInspect(PlayerID,BrowserCharacterView&,PartySnapshot&);
    bool adminSet(PlayerID,const std::string& field,uint32_t value);
    bool adminDetails(PlayerID,AdminCharacterDetails&);
    bool adminMutate(PlayerID,const AdminMutation&,std::string& error);
    bool adminMap(PlayerID,uint8_t room,AdminMapView&,std::string& error);
    bool adminMapAction(PlayerID,const AdminMapMutation&,std::string& error);
    bool adminMonsterAction(PlayerID,const AdminMonsterMutation&,AdminMonsterResult&,std::string& error);
    bool adminCombat(PlayerID,AdminCombatView&,std::string& error);
    bool adminCombatMonster(PlayerID,const std::string&,AdminAiView&,std::string& error);
    bool adminCombatAction(PlayerID,const std::string&,uint32_t encounter,uint32_t turn,
                           const std::string& actorId,bool confirmed,AdminCombatView&,std::string& error);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}}
