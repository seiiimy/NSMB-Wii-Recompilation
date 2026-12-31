#include "netplay/vd_checkpoint.h"
#include "netplay/vd_replay.h"
#include "isa/ppc_isa_context.h"
#include <cassert>
#include <iostream>
using namespace VDReplay;
struct State { CpuContext cpu{}; uint64_t ticks=0; FrameInput::Frame pads{}; };
struct Machine final : Game {
    State s{};
    History<State> history{8};
    std::vector<uint8_t> ram=std::vector<uint8_t>(152u<<20);
    void save(Step frame) override {
        assert(history.save(frame,s,ram.data(),24u<<20,ram.data()+(24u<<20),128u<<20));
    }
    bool load(Step frame) override {
        return history.restore(frame,s,ram.data(),24u<<20,ram.data()+(24u<<20),128u<<20);
    }
    void forget_before(Step) override {}
    void run(Step frame,const Input in[],bool) override {
        s.pads[1].sample=in[1].sample;
        s.cpu.gpr[3]+=s.pads[1].sample.hold;
        s.cpu.lr=frame*4;
        s.cpu.fpr[7].d+=in[1].sample.stick[0];
        s.ticks+=100;
        ram[(frame*4096)%ram.size()]=uint8_t(s.cpu.gpr[3]);
        ram[ram.size()-1-frame]=uint8_t(s.cpu.gpr[3]+frame);
    }
    uint32_t checksum() override {return s.cpu.gpr[3];}
};
int main(){
    Machine speculative;
    Timeline t;
    t.begin(2,0);
    Input in[4]{};
    in[1].connected=true;
    assert(t.put(1,0,in[1]));
    Plan p;
    assert(t.plan(7,&p));
    Timeline::run(speculative,&p); t.done(p);
    assert(!p.failed && speculative.s.cpu.gpr[3]==0);
    Machine control;
    for(int j=0;j<=7;j++){
        if(j==2 || j==6) {in[1].sample.hold+=3; in[1].sample.stick[0]+=0.25f;}
        assert(t.put(1,j,in[1]));
        control.run(j,in,false);
    }
    assert(t.plan(7,&p) && p.back && p.from==2);
    speculative.ram[304*4096]=87; // unsaved write to a different page
    Timeline::run(speculative,&p); t.done(p);
    assert(!p.failed && speculative.ram==control.ram);
    assert(speculative.s.ticks==control.s.ticks && speculative.s.cpu.gpr[3]==control.s.cpu.gpr[3]);
    assert(speculative.s.cpu.fpr[7].d==control.s.cpu.fpr[7].d);
    assert(t.stats.again==6);
    uint8_t a[4096]{},b[4096]{};
    History<State> h(2,5000);
    assert(h.save(11,control.s,a,sizeof a,b,sizeof b));
    assert(!h.save(13,control.s,a,sizeof a,b,sizeof b));
    a[0]=1; b[0]=2;
    assert(h.save(12,control.s,a,sizeof a,b,sizeof b));
    assert(!h.rewind(11) && h.count()==1);
    for(int i=13;i<=16;i++) assert(h.save(i,control.s,a,sizeof a,b,sizeof b));
    assert(!h.rewind(13) && h.rewind(14) && !h.rewind(15));
    std::cout<<"OK: 152 MiB, 6 steps corrected, same CPU/RAM as control, overflow and depth checked\n";
}
