#ifdef _WIN32
#include "netplay/vd_online.h"
#include "../../third_party/vd/room.h"
#include <algorithm>
#include <chrono>
#include <sstream>
#include <thread>
#include <memory>
#include <atomic>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace VDOnline {
namespace {
constexpr char handoff[]="NSMBW_VD_HANDOFF";
constexpr uint32_t virtualIP=0x7f000001;
constexpr int firstPort=52131;
struct Link {
    net::Hub hub;
    net::Room room{hub};
    int local=0;
    net::Micros since=0;
    bool resolved=false;
    std::string invitation;
};
std::mutex guard;
std::unique_ptr<Link> link;
void discover(Link* p) {
    const auto stamp=p->since;
    std::thread([stamp,p] {
        for(auto [server,port] : {std::pair{"stun.l.google.com",19302},std::pair{"stun.nextcloud.com",443}}) {
            net::Address a;
            if(net::Address::find(server,static_cast<uint16_t>(port),false,&a)) {
                std::lock_guard hold(guard);
                if(link.get()!=p || link->since!=stamp) return;
                link->hub.ask_outside(a);
            }
        }
        std::lock_guard hold(guard);
        if(link.get()==p && link->since==stamp) link->resolved=true;
    }).detach();
}
bool readyLocked() {
    if(!link) return false;
    auto now=net::now_us();
    return (link->resolved && link->room.text_ready(now,false)) || now-link->since>12000000;
}
}
bool Open(const std::string& invitation) {
    std::lock_guard hold(guard);
    if(link || invitation.size()>2048) return false;
    auto t=std::make_unique<Link>();
    if(!t->hub.open(0)) return false;
    if(invitation.empty()) t->room.host_direct();
    else if(!t->room.join_invitation(invitation.c_str())) return false;
    t->local=t->room.place();
    t->invitation=invitation;
    t->since=net::now_us();
    link=std::move(t);
#ifdef VD_LOCAL_TEST
    link->since-=13000000;
#else
    discover(link.get());
#endif
    return true;
}
void Close() {
    std::lock_guard hold(guard);
    link.reset();
}
bool Active() {std::lock_guard hold(guard);return !!link;}
bool Ready() {std::lock_guard hold(guard);return readyLocked();}
bool Online() {std::lock_guard hold(guard);return link && link->hub.up(0);}
std::string Card(int place) {
    std::lock_guard hold(guard);
    if(!readyLocked() || place<0 || place>3) return {};
    if(!link->local && !place) return {};
    auto code=link->local?link->room.answer():link->room.invitation(place);
#ifdef VD_LOCAL_TEST
    net::Card c;
    net::Address a;
    net::Address::parse("127.0.0.1:1",&a);
    a.port=link->hub.port();
    if(net::read_card(code,&c)!=net::CardError::None) return {};
    c.home={a}; c.six.clear(); c.outside.clear();
    code=net::write_card(c);
#endif
    return code;
}
bool Accept(const std::string& answer) {
    std::lock_guard hold(guard);
    return link && !link->local && answer.size()<=2048 && link->room.take_answer(answer.c_str());
}
bool Send(Netplay::Address to,const void* data,size_t n) {
    std::lock_guard hold(guard);
    const int peer=int(to.port)-firstPort;
    if(!link || n>net::MAX_PACKET || to.ip!=virtualIP || peer<0 || peer>3 ||
       (link->local ? peer!=0 : peer==0) || !link->hub.up(peer)) return false;
    link->hub.send(peer,static_cast<const uint8_t*>(data),int(n),net::now_us());
    return true;
}
int Receive(Netplay::Address& from,void* data,size_t n,int timeout) {
    auto end=net::now_us()+int64_t(timeout)*1000;
    for(;;) {
        {
            std::lock_guard hold(guard);
            if(!link) return -1;
            link->hub.tick(net::now_us());
            int peer;
            net::Micros at;
            uint8_t discard[net::MAX_PACKET];
            while(link->hub.receive_room(&peer,discard,sizeof discard,&at)>0) {}
            int got;
            while((got=link->hub.receive(&peer,static_cast<uint8_t*>(data),
                       int(std::min<size_t>(n,net::MAX_PACKET)),&at))>0) {
                if(peer<0 || peer>3 || (link->local ? peer!=0 : peer==0)) continue;
                from={virtualIP,static_cast<uint16_t>(firstPort+peer)};
                return got;
            }
        }
        if(net::now_us()>=end) return 0;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

// Pass the room credentials only to the normal game restart, never to session.txt.
// Reopen the same UDP port and initiate fresh handshakes with the known endpoints.
bool Prepare(uint64_t id) {
    std::lock_guard hold(guard);
    if(!link) return true;
    std::ostringstream out;
    net::Card card;
    if(net::read_card(link->local?link->invitation:link->room.invitation(1),&card)!=net::CardError::None) return false;
    out<<id<<' '<<link->local<<' '<<link->hub.port()<<' '<<net::write_card(card);
    for(int i=0;i<=3;i++) {
        if(!link->hub.up(i)) continue;
        for(auto& a:link->hub.addresses(i)) out<<' '<<i<<' '<<a.text();
    }
    return SetEnvironmentVariableA(handoff,out.str().c_str())!=0;
}
bool Resume(uint64_t id,bool host) {
    char buf[16384]{};
    DWORD len=GetEnvironmentVariableA(handoff,buf,sizeof buf);
    SetEnvironmentVariableA(handoff,nullptr);
    if(!len || len>=sizeof buf) return false;
    std::istringstream in(buf);
    auto t=std::make_unique<Link>();
    int port;
    uint64_t saved;
    std::string code;
    net::Card card;
    if(!(in>>saved>>t->local>>port>>code) || saved!=id || port<1 || port>65535 ||
       t->local<0 || t->local>3 || (t->local==0)!=host ||
       net::read_card(code,&card)!=net::CardError::None || card.answer ||
       (!host && t->local!=card.place)) return false;
    for(int tries=0;!t->hub.open(static_cast<uint16_t>(port));tries++) {
        if(tries>=60) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    uint8_t key[32],zero[32]{},root[32];
    net::hash_key(root,zero,"invitation",card.key,sizeof card.key);
    net::hash_key(key,root,"nsmbw-session",&id,sizeof id);
    t->hub.room(key,t->local);
    int peer,count=0;
    std::string address;
    while(in>>peer>>address) {
        net::Address a;
        if(peer<0 || peer>3 || (host?peer==0:peer!=0) || !net::Address::parse(address.c_str(),&a)) return false;
        t->hub.add_address(peer,a);
        ++count;
    }
    if(!count) return false;
    std::lock_guard hold(guard);
    link=std::move(t);
    return true;
}
}
#endif
