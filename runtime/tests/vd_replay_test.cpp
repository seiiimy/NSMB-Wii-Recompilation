#include "netplay/vd_replay.h"
#include <cassert>
#include <iostream>
using namespace VDReplay;
struct World final : Game {
    uint32_t pos=0, saved[32]{};
    bool missing=false;
    void save(Step s) override { saved[s]=pos; }
    bool load(Step s) override { if(missing) return false; pos=saved[s]; return true; }
    void forget_before(Step) override {}
    void run(Step, const Input* input, bool) override { pos+=input[1].sample.hold; }
    uint32_t checksum() override {return pos;}
};
int main() {
    Timeline t;
    t.begin(2,0);
    World w;
    Input remote;
    remote.connected=true;
    Plan p;
    assert(t.put(1,0,remote));
    assert(t.plan(5,&p));
    t.run(w,&p); t.done(p);
    assert(!w.pos);
    remote.sample.hold=1;
    assert(t.put(1,1,remote));
    assert(t.plan(5,&p) && p.back && p.from==1 && p.count()==5);
    t.run(w,&p); t.done(p);
    assert(w.pos==5 && t.stats.again==5 && t.sum(5)==5);
    remote.sample.stick[0]=0.5f;
    assert(t.put(1,2,remote) && t.plan(5,&p) && p.from==2);
    w.missing=true;
    t.run(w,&p); t.done(p);
    assert(p.failed && w.pos==5);
    assert(t.redo_wanted() && !t.put(4,0,remote));
    w.missing=false;
    assert(t.plan(5,&p) && p.back && p.from==2);
    t.run(w,&p); t.done(p);
    assert(!p.failed && !t.redo_wanted() && w.pos==5);
    assert(!t.plan(100,&p));
    std::cout<<"OK: Wii inputs, 5 frames replayed, analog mismatch, unavailable snapshot, prediction cap\n";
}
