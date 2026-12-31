// In-memory network. No game boot, files, threads or network connections.
#include "harness.h"
#include "netplay/netplay_session.cpp"
#include <cassert>
#include <iostream>
namespace VDOnline {bool Active(){return false;}}
namespace Netplay {
std::vector<uint8_t> packet;
UdpSocket::~UdpSocket()=default;
bool UdpSocket::Open(uint16_t){return false;}
void UdpSocket::Close(){}
bool UdpSocket::SendTo(const Address&,const void* p,size_t n){
    assert(n<=1200);packet.assign((const uint8_t*)p,(const uint8_t*)p+n);return true;
}
int UdpSocket::ReceiveFrom(Address&,void*,size_t,int){return 0;}
std::string ToString(const Address&){return "test";}
bool ResolveAddress(const std::string&,uint16_t,Address&){return false;}
}

static std::unique_ptr<NetplaySession::Session> host,guest;
static Netplay::Address addr{1,123};
void predictRemote(VDReplay::Timeline& t,VDReplay::Game& game) {
    using namespace NetplaySession;
    host=std::make_unique<Session>();guest=std::make_unique<Session>();
    host->config.localSlot=0;guest->config.localSlot=1;
    for(auto s:{guest.get(),host.get()}) {
        s->config.sessionId=73000;s->config.playerCount=2;s->config.inputDelay=3;
        for(auto& slot:s->slots)slot.contiguous=2;
    }
    host->frame=14;
    guest->remotes[0].address=addr;host->remotes[1].address=addr;
    for(int i=0;i<12;++i) {
        auto cmd=Neutral();
        cmd.sample.hold=(i>=3?8:0)+(i>=7?8:0);
        guest->slots[1].Put(i+3,cmd);
        if(i<3)host->slots[1].Put(i+3,cmd);
        if(i<11)host->slots[0].Put(i+3,Neutral());
    }
    guest->remotes[0].acked[1]=5;
    g_session=host.get();g_active.store(true);
    assert(AdvanceReplay(73001,3,14,t,game)==ReplayResult::Invalid);
    assert(AdvanceReplay(73000,3,14,t,game)==ReplayResult::Waiting&&t.ran()==-1);
    host->slots[0].Put(14,Neutral());
    assert(AdvanceReplay(73000,3,14,t,game)==ReplayResult::Predicted);
    assert(t.ran()==11&&t.solid()==2);
}
void feedRemote(VDReplay::Timeline& t,VDReplay::Game& game) {
    using namespace NetplaySession;
    SendInputLocked(*guest,0);
    auto delayed=Netplay::packet;
    HandlePacket(*host,addr,delayed.data(),delayed.size()-2);
    assert(host->slots[1].contiguous==5);
    HandlePacket(*host,addr,delayed.data(),delayed.size());
    HandlePacket(*host,addr,delayed.data(),delayed.size());
    assert(host->slots[1].contiguous==14);
    for(int i=3;i<12;++i) {
        const auto& r=host->slots[1].records[i+3];
        assert(r.sample.hold==(i>=7?16:8));

    }
    assert(AdvanceReplay(73000,3,14,t,game)==ReplayResult::Confirmed);
    assert(AdvanceReplay(73000,3,14,t,game)==ReplayResult::Confirmed);
    assert(t.stats.again==9&&t.stats.back==1);
    std::cout<<"OK session: missing local input waited, predicted through 11, delayed UDP corrected 9 steps once\n";
    g_active.store(false);g_session=nullptr;host.reset();guest.reset();
}
