#include "netplay/vd_tasks.h"
#include "netplay/vd_checkpoint.h"
#include "netplay/vd_boundary.h"
#include "netplay/vd_outputs.h"
#include "netplay/vd_audio.h"
#include "netplay/vd_replay.h"
#include "host_context.h"
#include <cassert>
#include <array>
#include <iostream>
#include <memory>
#include <optional>
using namespace VDTranslated;
struct Run {
    CpuContext cpu{};
    Snapshot snapshot;
    bool grouped=false,resume=false,paused=false,failed=false;
    unsigned prefix=0,tail=0;
    uint32_t sample=0;
    HostContext::Handle scheduler=nullptr;
    Outputs* effects=nullptr;
};
static thread_local Run* task=nullptr;
static HostContext::Handle scheduler;
struct Pause {};
extern "C" void inner(CpuContext*);
template<uint32_t target> void InvokeDirectCpu(CpuContext* cpu) {
    auto& r=*task;
    if constexpr(target==0x80006000)inner(cpu);
    else if constexpr(target==0x80007020){
        ++r.prefix;
        cpu->gpr[3]=0;
    }else if constexpr(target==0x80007000) {
        cpu->gpr[4]=999; // the generated caller must recover its own saved value
        if(r.grouped)Tasks::parkSwitch(target,*cpu,16);
        r.snapshot=checkpoint(target,*cpu);
        throw Pause{};
    }else if constexpr(target==0x80007040){
        cpu->gpr[3]=r.sample;
    }else if constexpr(target==0x80007010) {
        uint8_t v=uint8_t(cpu->gpr[5]);
        const uint8_t pixels[]={v,0,0,255,0,v,0,255};
        const uint8_t samples[]={0,v,0,v};
        assert(r.effects->push(Outputs::Pixels,0,0,pixels));
        assert(AudioFrame::stage(AudioFrame::WiiBE,32000,samples,sizeof(samples)));
    }else if constexpr(target==0x80007030) {
        ++r.tail;
        const uint8_t save[]={uint8_t(cpu->gpr[6]),uint8_t(cpu->gpr[5])};
        assert(r.effects->push(Outputs::Write,1,1,save));
    }else static_assert(target==0);
}
extern "C" void middle(CpuContext*);
void InvokeIndirectJump(uint32_t target,CpuContext* cpu){assert(target==0x80006000);inner(cpu);}
void InvokeIndirectCpu(uint32_t target,CpuContext* cpu) {assert(target==0x80005800);middle(cpu);}
#define MKW_RESTRICT __restrict
#include "guest.inl"
static void entry(void* ptr) noexcept {
    auto& r=*static_cast<Run*>(ptr);
    {
        Execution e;
        if(r.resume)e.resume=&r.snapshot;
        Scope scope(e);
        task=&r;
        try {
            outer(&r.cpu);
            if(!e.complete())r.failed=true;
        }catch(const Pause&){r.paused=true;}
        catch(...){r.failed=true;}
        task=nullptr;
        assert(e.live.empty());
    }
    HostContext::Switch(r.scheduler);
    std::terminate();
}
static void dispatch(Run& r){
    r.scheduler=scheduler;
    auto handle=HostContext::Create(256*1024,entry,&r);
    assert(handle);HostContext::Switch(handle);HostContext::Destroy(handle);
}
#ifdef VD_DEVICE_TIMELINE
void captureDevices(Tasks::Devices&);
void resetDevices();
void tickDevices(unsigned,unsigned);
uint64_t deviceResult();
#endif
struct Machine:VDReplay::Game {
    struct Saved {Tasks::Image stack;};
    VDReplay::History<CpuContext> ram{12,128*1024};
    std::array<uint8_t,4096> mem1{},mem2{};
    std::array<Saved,16> frames{};
    Tasks group{scheduler};
    int prefixes=0,restored=0;
    CpuContext cpu{};
    Outputs fx;
    unsigned starts=0,ends=0;
    Machine(){cpu.gpr[3]=5;cpu.gpr[4]=2;}
    void save(int n)override{
        assert(group.reap());
        assert(group.add(1,8,outer,cpu));
        assert(group.add(2,4,outer,cpu));
        Run r;r.grouped=true;
        task=&r;
        assert(group.step()==2&&group.step()==1&&!group.step());
        task=nullptr;
        assert(r.prefix==2&&group.find(1)->stack.path.size()==3&&group.find(2)->stack.path.size()==3);
        assert(ram.save(n,cpu,mem1.data(),mem1.size(),mem2.data(),mem2.size()));
#ifdef VD_DEVICE_TIMELINE
        assert(group.saveWithDevices(frames.at(n).stack,captureDevices));
#else
        assert(group.save(frames.at(n).stack));
#endif
        ++prefixes;
    }
    void forget_before(int)override{}
    bool load(int n)override{
        if(!group.restore(frames.at(n).stack,[&]{
            if(!fx.canRewind(n)||!ram.restore(n,cpu,mem1.data(),mem1.size(),mem2.data(),mem2.size()))return false;
            return fx.rewind(n);
        }))return false;
#ifdef VD_DEVICE_TIMELINE
        assert(group.saveWithDevices(frames.at(n).stack,captureDevices));
#endif
        ++restored;return true;
    }
    uint32_t checksum()override{return cpu.gpr[6];}
    void run(int n,const VDReplay::Input* pad,bool)override{
        assert(fx.begin(n));
        Run r;r.sample=pad[1].sample.hold;
        task=&r;
        Outputs shadow;
        assert(shadow.begin(0));r.effects=&shadow;
        assert(!group.wake(17)&&group.wake(16)==2&&!group.step());
        AudioFrame mainSound(fx);
        auto selected=group.find(2)->cpu;
        selected.gpr[22]=0xAA55;
        assert(!group.stepAfterSwitch(2,1,selected)&&!group.stepAfterSwitch(1,2,selected));
        {
            AudioFrame shadowSound(shadow);
            assert(group.stepAfterSwitch(2,2,selected)==2&&shadowSound.good());
        }
        assert(group.find(2)->cpu.gpr[22]==0xAA55);
        r.effects=&fx;
        assert(group.wake(16)==1&&group.stepAfterSwitch(1,1,group.find(1)->cpu)==1&&!group.step());
        assert(group.find(1)->cpu.gpr[22]!=0xAA55&&mainSound.good());
        task=nullptr;
        assert(r.prefix==0&&r.tail==2);
        const auto& a=group.find(1)->cpu;
        const auto& b=group.find(2)->cpu;
        assert(a.gpr[6]==b.gpr[6]&&a.gpr[5]==cpu.gpr[4]+r.sample&&a.gpr[6]==cpu.gpr[3]+a.gpr[5]);
        mem1[n]+=uint8_t(a.gpr[6]);mem2[4095-n]+=uint8_t(a.gpr[5]);
        cpu=a;cpu.gpr[3]=a.gpr[6];cpu.gpr[4]=2;
#ifdef VD_DEVICE_TIMELINE
        tickDevices(n,r.sample);
#endif
        ++starts;++ends;
    }
};
using Results=std::vector<std::pair<int64_t,Outputs::Item>>;
static auto sink(Results& out) {
    return [&out](int64_t i,const Outputs::Item& x){out.emplace_back(i,x);return true;};
}
void feedRemote(VDReplay::Timeline&,VDReplay::Game&);
void predictRemote(VDReplay::Timeline&,VDReplay::Game&);
#ifdef VD_GPU_TIMELINE
int runTimeline(){
#else
int main(){
#endif
    assert(HostContext::InitializeScheduler(&scheduler));
    {
        Machine ref,pred;
        VDReplay::Timeline t;t.begin(2,0);
        VDReplay::Input in[4]{};
        in[1].connected=true;
        Results gold,actual;
        predictRemote(t,pred);
        assert(t.solid()==2&&pred.fx.confirm(t.solid(),sink(actual))&&actual.size()==9);
        assert(!pred.fx.rewind(2));
#ifdef VD_DEVICE_TIMELINE
        const auto incorrect=deviceResult();resetDevices();
#endif
        for(int i=0;i<12;++i){
            if(i==3||i==7)in[1].sample.hold+=8;

            ref.save(i);ref.run(i,in,false);
        }
#ifdef VD_DEVICE_TIMELINE
        const auto expected=deviceResult();assert(expected!=incorrect);
#endif
        feedRemote(t,pred);
        assert(t.stats.back==1);
        assert(t.solid()==11&&t.stats.again==9);
#ifdef VD_DEVICE_TIMELINE
        assert(deviceResult()==expected);
        std::cout<<"OK late input corrected AX bus, mail queue, GX FIFO and display-list count\n";
#endif
        assert(pred.restored==1&&pred.prefixes==20&&ref.prefixes==12);
        assert(pred.mem1==ref.mem1&&pred.mem2==ref.mem2);
        assert(pred.checksum()==ref.checksum()&&pred.starts==21&&pred.ends==21);
        uint8_t readback[4]={10,0,0,13};pred.fx.overlay(1,0,readback);
        assert(readback[0]==10&&readback[1]==uint8_t(ref.checksum())&&readback[3]==13);
        assert(pred.fx.confirm(t.solid(),sink(actual))&&ref.fx.confirm(11,sink(gold)));
        assert(pred.fx.confirm(11,sink(actual))&&actual==gold&&actual.size()==36&&!pred.fx.pending());
        std::cout<<"OK nested generated functions: 66 fresh-fiber resumptions, 9 corrected steps; CPU + 12 pixel buffers, 12 PCM buffers, 12 save writes equal control\n";
        Tasks::Image snap;
        assert(pred.group.save(snap));
        int touched=0;
        auto restore=[&]{++touched;return true;};
        assert(!ref.group.restore(snap,restore));
        std::thread other([&]{assert(!pred.group.restore(snap,restore));});other.join();
        VDReplay::WiiBoundary guard;
        guard.remember(touched);
        assert(guard.valid());
        {
            VDReplay::ExternalEffect sink;
            Tasks::Image unstable;
            assert(!pred.group.save(unstable)&&!guard.valid());
            {VDReplay::ExternalEffect nested;assert(!pred.group.restore(snap,restore));}
            assert(!pred.group.restore(snap,restore));
        }
        assert(!guard.valid()&&!pred.group.restore(snap,restore)&&touched==0);
        assert(pred.group.save(snap)&&pred.group.restore(snap,restore)&&touched==1);
        std::cout<<"OK owner, priority, wait queue, active and completed external effects guarded\n";
        std::optional<VDReplay::ExternalEffect> queued;
        queued.emplace();
        assert(!pred.group.save(snap));
        std::thread audioWorker([&]{queued.reset();});audioWorker.join();
        assert(!pred.group.restore(snap,restore)&&touched==1);
        assert(pred.group.save(snap));
        std::cout<<"OK deferred worker completed on another thread, old capture rejected\n";
        Outputs broken;
        Run bad;bad.effects=&broken;dispatch(bad);bad.resume=true;
        bad.snapshot.path[1].site=81;dispatch(bad);assert(bad.failed&&bad.tail==0);
        uint8_t b[]={7};assert(broken.begin(0)&&broken.push(Outputs::Write,1,0,b));
        int attempts=0;auto fail=[&](auto,auto&){++attempts;return false;};
        assert(!broken.confirm(0,fail)&&!broken.confirm(0,fail)&&attempts==1);
        Outputs tight(1);assert(tight.begin(0)&&!tight.push(Outputs::Pixels,0,0,b));
        std::cout<<"OK wrong resume label, confirmed-frame rewind, output budget and sink failure guarded\n";
    }
    HostContext::ShutdownScheduler(scheduler);
    return 0;
}
