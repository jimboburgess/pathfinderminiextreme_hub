#pragma once
#include <chrono>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
namespace pfme::server {
using ServeClock=std::chrono::steady_clock;
struct ServeOptions {std::string socket,origin,policy;bool cloudflare=false;uint32_t peerUid=0,peerGid=0;};
struct ServeSnapshot {
    uint64_t revision=0;
    std::map<std::string,std::string> users;
    // Internal per-login authorization generation, not a browser credential.
    std::map<std::string,uint64_t> authorizationRevisions;
};
struct ServeLease {
    std::string login,principal;uint64_t revision=0;
    ServeClock::time_point expires{};
};
bool parseServePolicy(std::string_view,ServeSnapshot&);
void retainUnchangedServeAuthorizations(const ServeSnapshot& previous,ServeSnapshot& next);
bool serveLeaseValid(const ServeSnapshot&,const ServeLease&,ServeClock::time_point);
// Renew only an unexpired, still-authorized lease; keep its authorization generation.
bool renewServeLease(const ServeSnapshot&,ServeLease&,ServeClock::time_point,std::chrono::seconds);
bool validServeOrigin(std::string_view);
bool validCloudflareOrigin(std::string_view);
class ServePolicy {
public:
    explicit ServePolicy(std::string path);
    void refresh();
    bool admit(std::string_view login,ServeLease&);
    bool valid(const ServeLease&) const;
    bool renew(ServeLease&);
private:
    std::string path_,lastText_;ServeSnapshot snapshot_;
    ServeClock::time_point nextRead_{};bool healthy_=false;
};
}
