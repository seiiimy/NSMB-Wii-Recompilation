#include "netplay/vd_tasks.h"
#include <cassert>
#include <iostream>
using namespace VDTranslated;
static int count=0,irqCalls=0,irq=-1;
static int32_t restore(int32_t v){++irqCalls;irq=v;return 0;}
static OsReturn first;
static bool awake=false;
static bool wake(const OsReturn& t){return awake&&t.queue==16&&t.sleeper==1&&t.retrace==9;}
static void entryA(CpuContext* cpu){
    Frame frame(0x80003000);
    if(frame.call(1,uint32_t(first.site),cpu)){
        ++count;
        Tasks::handoff(1,2,*cpu,first);
    }
    frame.returned();
    cpu->gpr[6]=cpu->gpr[3];
}
static void entryB(CpuContext* cpu){
    Frame frame(0x80004000);
    if(frame.call(1,uint32_t(OsReturn::Wake),cpu)){
        Tasks::handoff(2,1,*cpu,{OsReturn::Wake,0});
    }
    frame.returned();
    cpu->gpr[6]=cpu->gpr[3];
}
int main(){
    HostContext::Handle host{};
    assert(HostContext::InitializeScheduler(&host));
    for(auto site:{OsReturn::Suspend,OsReturn::Resume,OsReturn::Wake,OsReturn::Cancel,OsReturn::Select,OsReturn::Sleep,OsReturn::Retrace}){
        first={site,1,12,1,16,9,0};
        count=irqCalls=0;irq=-1;
        Tasks tasks(host,restore,wake);
        assert(tasks.add(1,0,entryA,CpuContext{}));
        assert(tasks.add(2,25,entryB,CpuContext{}));
        assert(tasks.step()==1&&tasks.selected()==2&&count==1);
        Tasks::Image snap;
        assert(tasks.save(snap));
        for(int attempt=0;attempt<2;++attempt){
            if(attempt)assert(tasks.restore(snap,[]{irq=-1;irqCalls=0;return true;}));
            assert(tasks.selected()==2&&tasks.step()==2&&tasks.selected()==1);
            CpuContext selected{};selected.gpr[3]=99;
            assert(!tasks.stepAfterSwitch(1,2,selected)&&irqCalls==0);
            awake=false;
            if(first.waiting())assert(!tasks.stepAfterSwitch(1,1,selected)&&irqCalls==0);
            awake=true;
            assert(tasks.stepAfterSwitch(1,1,selected)==1);
            assert(tasks.find(1)->cpu.gpr[6]==((site==OsReturn::Resume||site==OsReturn::Suspend)?12:(site==OsReturn::Retrace?0:99)));
            assert(irqCalls==(site==OsReturn::Select?0:(site==OsReturn::Retrace?2:1))&&count==1);
            assert(tasks.stepAfterSwitch(2,2,selected)==2&&irq==0);
            assert(irqCalls==(site==OsReturn::Select?1:(site==OsReturn::Retrace?3:2))&&tasks.find(2)->cpu.gpr[6]==99);
        }
    }
    Tasks missing(host,restore);
    assert(missing.add(1,0,entryA,CpuContext{})&&!missing.step());
    Tasks::Image bad;assert(!missing.save(bad));
    HostContext::ShutdownScheduler(host);
    std::cout<<"OK 7 OS returns, exact successor, r3 and IRQ, repeated rewind, invalid successor blocked\n";
}