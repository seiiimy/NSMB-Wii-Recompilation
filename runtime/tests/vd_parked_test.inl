using namespace VDReplay;
using Manager=Fiber::GuestFiberManager;
using namespace OsHleInternal;
static int visits=0;
static void yieldTwice(void* scheduler) {
    int local=40;
    for(;;) {
        visits=++local;
        HostContext::Switch(scheduler);
    }
}
static void latch(uint32_t n,FrameInput::Frame& f){ f[0].connected=true;f[0].sample.hold=n; }
static void captureAll(WiiBoundary& b) {
    Manager::CaptureParked(b);
    CaptureAlarm(b);CaptureSleep(b);CaptureDma(b);CaptureVi(b);
    CaptureClock(b);CaptureKpad(b);CaptureWpad(b);CaptureFrameInput(b);
}

// Exercise the production timeline and the captured HLE state inside ONE
// suspended native continuation. No translated code runs between these substeps.
#include "netplay/vd_replay.h"
struct Segment final: Game {
    History<CpuContext> history{8};
    std::array<std::unique_ptr<WiiBoundary>,8> frames{};
    uint8_t a[4096]{},b[4096]{};
    CpuContext cpu{};
    void save(Step k) override {
        frames[k]=std::make_unique<WiiBoundary>();
        captureAll(*frames[k]);
        assert(frames[k]->valid());
        assert(history.save(k,cpu,a,sizeof a,b,sizeof b));
    }
    bool load(Step k) override {
        return frames[k]->commit([&]{return history.restore(k,cpu,a,sizeof a,b,sizeof b);});
    }
    void forget_before(Step) override {}
    uint32_t checksum() override {return cpu.gpr[3];}
    void run(Step k,const Input* in,bool again) override {
        const uint32_t value=in[1].sample.hold;
        cpu.gpr[3]+=value;
        Manager::GetFiber(100)->cpuContext.gpr[5]+=value+1;
        g_channels[2].prevHold+=value+1;
        g_vi.nextFrameBuffer+=value+1;
        g_ai.bytesLeft+=value+1;
        DetClock::AdvanceTo(DetClock::Now()+100+value);
        FrameInput::Latch(cpu.gpr[3]);
        a[k]=uint8_t(value);
        b[4095-k]=uint8_t(cpu.gpr[3]);
        if(again)assert(k>=2);
    }
};
static void lateInputs() {
    Timeline t;
    t.begin(2,0);
    Segment segment;
    const auto before=DetClock::Now();
    const auto bytes=g_ai.bytesLeft,fb=g_vi.nextFrameBuffer;
    Input remote{};
    remote.connected=true;
    assert(t.put(1,0,remote));
    Plan p;
    assert(t.plan(7,&p));Timeline::run(segment,&p);t.done(p);
    assert(!p.failed && segment.checksum()==0);
    for(int k=1;k<=7;++k) {
        if(k==2 || k==6) remote.sample.hold+=3;
        assert(t.put(1,k,remote));
    }
    assert(t.plan(7,&p) && p.back && p.from==2);
    Timeline::run(segment,&p);t.done(p);
    assert(!p.failed && t.stats.again==6 && segment.checksum()==24);
    assert(g_ai.bytesLeft==bytes+32 && g_vi.nextFrameBuffer==fb+32);
    assert(Manager::GetFiber(100)->cpuContext.gpr[5]==32);
    assert(g_channels[2].prevHold==32 && FrameInput::Get(0).sample.hold==24);
    assert(DetClock::Now()==before+824 && segment.a[6]==6 && segment.b[4095-7]==24);
    std::cout<<"OK: six substeps corrected inside one parked continuation with CPU, memory, clock, controllers, VI and DMA\n";
}

int main() {
    Manager::Initialize();
    DetClock::Enable();
    CpuContext live{};live.gpr[4]=15;live.pc=0x80001000u;
    assert(Manager::RegisterMainThreadAsFiber(100,&live));
    auto* guest=Manager::GetFiber(100);
    assert(guest && guest->isSchedulerFiber);
    auto scheduler=guest->fiber;
    auto task=HostContext::Create(256*1024,yieldTwice,scheduler);
    assert(task);
    HostContext::Switch(task);
    assert(visits==41);
    DetClock::AdvanceTo(1000);
    FrameInput::SetSource(latch);FrameInput::Latch(7);
    g_vi.retraceCount=7;g_vi.nextFrameBuffer=12;g_vi.flushArmed=true;
    g_ai.enabled=true;g_ai.detBlockDueTicks=1003;g_ai.bytesLeft=320;
    g_channels[1].prevHold=27;g_channels[1].prevAcc[1]=0.75f;
    g_state.contract.Initialize();g_speakers[1].muted=true;
    gSleepTimers.push_back({100,DetClock::NowTimePoint()});
    gOutstandingParks.insert(100);strandScanDueAt.store(55);
    strandFirstSeen.emplace(100,DetClock::NowTimePoint());
    Fiber::g_viRetracePendingCount.store(3);
    uint8_t lo[4096]{},hi[4096]{};
    History<CpuContext> h;
    assert(h.save(7,live,lo,sizeof lo,hi,sizeof hi));
    WiiBoundary saved;
    captureAll(saved);assert(saved.valid());
    live.gpr[4]=19;guest->cpuContext.pc=0;guest->state=Fiber::ThreadState::WAITING;
    lo[1]=10;hi[30]=11;FrameInput::Latch(12);
    DetClock::AdvanceTo(1300);
    gSleepTimers.clear();gOutstandingParks.clear();strandFirstSeen.clear();strandScanDueAt=0;
    g_ai.detBlockDueTicks=0;g_ai.bytesLeft=0;g_state={};g_speakers[1].muted=false;
    g_channels[1]={};g_vi.nextFrameBuffer=0;g_vi.flushArmed=false;
    Fiber::g_viRetracePendingCount=0;
    auto restore=[&] {return h.restore(7,live,lo,sizeof lo,hi,sizeof hi);};
    g_ai.tickActive=true;assert(!saved.commit(restore) && lo[1]==10 && guest->cpuContext.pc==0);
    g_ai.tickActive=false;g_alarmProcessDepth=1;assert(!saved.commit(restore));g_alarmProcessDepth=0;
    assert(!saved.commit([]{return false;}) && DetClock::Now()==1300);
    bool foreignAccepted=false;
    std::thread other([&]{foreignAccepted=saved.valid();});other.join();assert(!foreignAccepted);
    assert(saved.commit(restore));assert(!saved.commit(restore));
    assert(guest->cpuContext.pc==0x80001000u && guest->state==Fiber::ThreadState::RUNNING);
    assert(!lo[1] && !hi[30] && live.gpr[4]==15 && DetClock::Now()==1000);
    assert(g_channels[1].prevHold==27 && g_channels[1].prevAcc[1]==0.75f);
    assert(g_state.contract.IsInitialized() && g_speakers[1].muted && FrameInput::Get(0).sample.hold==7);
    assert(gSleepTimers.size()==1 && gOutstandingParks.count(100) && strandFirstSeen.count(100));
    assert(strandScanDueAt==55 && g_vi.nextFrameBuffer==12 && g_vi.flushArmed);
    assert(g_ai.bytesLeft==320 && g_ai.detBlockDueTicks==1003 && Fiber::g_viRetracePendingCount==3);
    lateInputs();
    WiiBoundary past;
    captureAll(past);
    HostContext::Switch(task);
    assert(visits==42 && !past.valid());
    assert(!past.commit([]{std::abort();return true;}));
    WiiBoundary next;
    captureAll(next);g_vi.retraceCount++;assert(!next.valid());
    HostContext::Destroy(task);
    Manager::Shutdown();
    std::cout<<"OK parked CPU/RAM, timers, sleep queues, VI, AI DMA, WPAD, KPAD, clock, 2 native fiber yields; stale and partial restores refused\n";
}
