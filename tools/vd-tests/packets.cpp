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
#include <thread>
#include <atomic>
struct Nested {
    using In=uint32_t;
    struct Out {uint32_t total,depth;bool operator==(const Out&)const=default;};
    static inline unsigned active=0;
    static inline bool diverge=false;
    struct Guard { Guard(){++active;} ~Guard(){--active;} };
    template<class Job> __attribute__((noinline)) static bool descend(Job& job,unsigned depth,uint32_t& sum) {
        Guard guard;
        const uint32_t local=sum+depth;
        uint32_t next;
        if(!job.exchange({sum+(diverge && depth==2?1u:0u),depth},next))return false;
        sum+=next;
        if(depth && !descend(job,depth-1,sum))return false;
        sum+=local;
        return true;
    }
    template<class Job> static void execute(Job& job) noexcept{
        uint32_t sum=1;
        while(descend(job,3,sum)){}
    }
};
static void testStacks(){
    VDReplay::NativeJournal<Nested,16> reference,late;
    assert(reference.open() && late.open());
    for(unsigned n=0;n<12;n++) {
        assert(reference.push(n+1));assert(late.push(n<2?n+1:7));
    }
    auto old=*late.output();
    assert(!late.rewind(13)); Nested::diverge=true;
    assert(!late.rewind(2) && *late.output()==old && late.position()==12);
    Nested::diverge=false;
    std::thread other([&]{assert(!late.rewind(2));});other.join();
    assert(late.rewind(2));
    for(unsigned n=2;n<12;n++)assert(late.push(n+1));
    assert(*late.output()==*reference.output());
    for(unsigned n=12;n<16;n++){assert(late.push(n+1)&&reference.push(n+1));assert(*late.output()==*reference.output());}
    assert(!late.push(1));
    assert(reference.close()&&late.close()&&Nested::active==0);
    std::cout<<"OK nested native stacks: 10 corrections, branch replay, divergent candidate discarded, destructors and thread guard\n";
}
// Timeline integration: signed-off commands and late edits cross real Windows
// yields. The fixture uses a deterministic nested routine, not translated game code.
struct NativeFixture final : VDReplay::Game {
    VDReplay::NativeJournal<Nested,16> fiber;
    NativeFixture(){assert(fiber.open());}
    void save(VDReplay::Step k) override {assert(fiber.position()==size_t(k));}
    bool load(VDReplay::Step k) override {return fiber.rewind(size_t(k));}
    void forget_before(VDReplay::Step) override {}
    void run(VDReplay::Step k,const VDReplay::Input* in,bool) override {
        assert(size_t(k)==fiber.position());
        assert(fiber.push(in[1].sample.hold));
    }
    uint32_t checksum() override {return fiber.output()->total;}
};
static void testTimelineNative(){
    VDReplay::Timeline t;
    t.begin(2,0);
    NativeFixture ref,late;
    VDReplay::Plan p;
    VDReplay::Input confirmed[4]{};
    confirmed[1].connected=true;
    for(int i=0;i<12;++i){
        if(i==3||i==8)confirmed[1].sample.hold+=5;
        ref.run(i,confirmed,false);
        if(i<3)assert(t.put(1,i,confirmed[1]));
    }
    assert(t.plan(11,&p));t.run(late,&p);t.done(p);
    assert(!p.failed&&ref.checksum()!=late.checksum());
    for(int i=3;i<12;++i){
        confirmed[1].sample.hold=i>=8?10:5;
        assert(t.put(1,i,confirmed[1]));
    }
    assert(t.plan(11,&p)&&p.back&&p.from==3);
    t.run(late,&p);t.done(p);
    assert(!p.failed && t.stats.again==9 && *late.fiber.output()==*ref.fiber.output());
    assert(t.sum(11)==ref.checksum());
    std::cout<<"OK Vanilla timeline: rewind step 11 to 3, 9 native task steps replayed, reference checksum matched\n";
}

static void testPads() {
    VDReplay::PadWindow reference,late,batch;
    VDReplay::PadWindow::Command seed{};
    seed.players=4;seed.received=15;
    for(auto& p:seed.pads)p.connected=true;
    for(unsigned base=0;base<1024;base+=8) {
        assert(reference.begin(base,seed)&&late.begin(base,seed)&&batch.begin(base,seed));
        VDReplay::PadWindow::Command cmds[8]{};
        for(int i=0;i<8;++i){
            auto cmd=seed;
            for(int j=0;j<4;++j) {
                cmd.pads[j].sample.hold=(base+i+j*5)%64;
                cmd.pads[j].sample.acc[0]=float(i+j);
            }
            if(base%32==0 && i==4)cmd.pads[0].kind=3;
            cmds[i]=cmd;
            assert(reference.submit(base+i,cmd));
            cmd.received=1;
            assert(late.submit(base+i,cmd)&&batch.submit(base+i,cmd));
        }
        auto read=[&](uint32_t at){return cmds[at-base];};
        assert(!batch.submitRange(base,9,read));
        assert(batch.submitRange(base,8,read)&&batch.submitRange(base,8,read));
        for(int i=0;i<8;++i)assert(*reference.get(base+i)==*batch.get(base+i));
        for(int i:{6,3,7,2,4,5,0,1})assert(late.submit(base+i,cmds[i]));
        for(int i=0;i<8;++i)assert(*reference.get(base+i)==*late.get(base+i));
        assert(!late.submit(base+8,seed));
        seed=cmds[7];
    }
    assert(batch.rebuilt==128&&batch.replayed==1024);
    std::cout<<"OK batched: "<<batch.rebuilt<<" rebuilds, "<<batch.replayed<<" steps\n";
    std::cout<<"OK 1024 controller frames x4: "<<late.rebuilt<<" native reconstructions, "<<late.replayed<<" steps, held/edges/accel/menu equal\n";
}
static void testSession() {
    using namespace NetplaySession;
    auto state=std::make_unique<Session>();
    state->config.playerCount=2;
    state->config.inputDelay=3;
    state->config.localSlot=0;
    state->pads=std::make_unique<VDReplay::PadWindow>();
    for(auto& slot:state->slots)slot.contiguous=2;
    g_session=state.get();g_autopilot={};
    FrameInput::channel=0;
    FrameInput::Frame out{};
    for(int i=0;i<530;++i) {
        FrameInput::frame=i;
        if(i>=3) {
            auto r=Neutral();r.sample.hold=uint32_t(i%13);
            state->slots[1].Put(i,r);
        }
        FrameSource(i,out);
        assert(state->pads);
        if(i>=3)assert(out[1].sample.hold==unsigned(i%13)&&out[0].sample.hold==unsigned(1+(i-3)%2*4));
    }
    assert(state->pads->rebuilt>0);
    std::cout<<"OK session FrameSource: 530 retraces, "<<state->pads->rebuilt<<" controller rebuilds; strict confirmed delivery\n";
    state->pads.reset();g_session=nullptr;
}
int main(){
    HostContext::Handle root{};
    assert(HostContext::InitializeScheduler(&root));
    testStacks();testTimelineNative();testPads();testSession();
    HostContext::ShutdownScheduler(root);
    using namespace NetplaySession;
    using Netplay::packet;
    {
        auto probe=std::make_unique<Session>();
        auto& session=*probe;
        g_session=&session;
        session.config.playerCount=3;session.config.localSlot=0;
        session.frame=60;session.hashFrames[60]=60;session.hashes[60]=222;
        for(int i=0;i<3;++i){
            session.slots[i].contiguous=60;
            session.remotes[i].lastHeard=Clock::now();
        }
        g_active.store(true);
        assert(!HostSaveReady());
        NoteHash(session,60,222,1);
        assert(!HostSaveReady());
        NoteHash(session,60,222,2);
        assert(HostSaveReady());
        session.config.localSlot=1;assert(!HostSaveReady());session.config.localSlot=0;
        session.waitingFor=1;assert(!HostSaveReady());session.waitingFor=-1;
        session.lostSlot=2;assert(!HostSaveReady());session.lostSlot=-1;
        session.remotes[1].matched=38;assert(!HostSaveReady());
        NoteHash(session,60,222,1);
        session.slots[1].contiguous=59;assert(!HostSaveReady());session.slots[1].contiguous=60;
        assert(HostSaveReady());
        NoteHash(session,60,111,2);
        assert(!HostSaveReady());
        g_active.store(false);g_session=nullptr;
        std::cout<<"OK host save gate with 3 players, missing input, stale hash, loss, mismatch and guest blocked\n";
    }

    auto client=std::make_unique<Session>(),host=std::make_unique<Session>();
    for(auto s:{client.get(),host.get()}){
        s->config.sessionId=879;
        s->config.playerCount=4;s->config.inputDelay=2;
        for(auto& t:s->slots)t.contiguous=1;
    }
    client->config.localSlot=1;
    Netplay::Address addr{1,123};
    client->remotes[0].address=host->remotes[1].address=addr;
    for(int slot:{0,2,3})for(unsigned f=2;f<122;++f){
        auto raw=Neutral();raw.kind=2;
        raw.sample.hold=0x10000+f;raw.sample.clHold=f+slot;
        raw.sample.clLStick[0]=float(f)/128.f;
        raw.sample.hasNunchuk=true;
        auto c=CanonicalInput(raw);
        assert(c.sample.hold==f && c.sample.hasClassic && !c.sample.hasNunchuk);
        host->slots[slot].Put(f,c);
    }
    SendInputLocked(*host,1);
    auto lost=packet;
    HandlePacket(*client,addr,lost.data(),lost.size()-1);
    assert(client->slots[0].contiguous==1);
    std::vector<uint8_t> old;
    int rounds=0;
    while(client->slots[0].contiguous<121||client->slots[2].contiguous<121||client->slots[3].contiguous<121){
        assert(++rounds<50);
        SendInputLocked(*host,1);
        if(rounds%4==1)continue;
        HandlePacket(*client,addr,packet.data(),packet.size());
        SendInputLocked(*client,0);
        auto ack=packet;
        HandlePacket(*host,addr,ack.data(),ack.size());
        if(old.empty())old=ack;
        auto high=host->remotes[1].acked;
        HandlePacket(*host,addr,old.data(),old.size());
        assert(high==host->remotes[1].acked);
    }
    for(int slot:{0,2,3})for(int f=2;f<122;++f){
        const auto& rec=client->slots[slot].records[f];
        assert(rec.sample.hold==f && rec.sample.clHold==f+slot && rec.sample.hasClassic);
    }
    assert(!host->desyncFrame && !client->desyncFrame);
    // Simulate a new 2-player session. Only the host sees a menu and issues a pulse.
    auto h=std::make_unique<Session>(),c=std::make_unique<Session>();
    for(auto s:{h.get(),c.get()}){
        s->config.sessionId=991;s->config.playerCount=2;s->config.inputDelay=2;
        for(auto& t:s->slots)t.contiguous=1;
    }
    c->config.localSlot=1;
    h->remotes[1].address=c->remotes[0].address=addr;
    g_session=h.get();g_autopilot={};g_autopilot.active=true;
    FrameInput::Frame out{};
    FrameSource(0,out);
    auto nav=packet;
    HandlePacket(*c,addr,nav.data(),nav.size());
    assert(c->slots[0].records[2].kind==kMenuRemote);
    assert(c->slots[0].records[2].sample.hold==kWpadTwo);
    c->slots[1].Put(2,CanonicalInput(host->slots[2].records[2]));
    g_session=c.get();g_autopilot={};
    FrameSource(2,out);
    assert(out[0].sample.hold==kWpadTwo && out[1].sample.hold==0);
    assert(out[1].kind==WiiRemoteInput::Kind::Remote);
    NoteHash(*client,10,42,0);
    assert(client->remotes[0].pending[10]==10);
    g_session=client.get();
    FrameInput::Frame frame{};
    for(auto& t:client->slots)if(!t.Has(10))t.Put(10,Neutral());
    FrameSource(10,frame);
    assert(client->desyncFrame==10 && client->remotes[0].pending[10]==kNone);
    g_session=nullptr;
    std::cout<<"OK 4 players, 360 Classic samples, "<<rounds<<" rounds, loss/reorder/truncation, host navigation and early hash mismatch detected\n";
}