#include "netplay/vd_io.h"
#include "hle/audio/ax_replay.h"
#include "hle/gx/gx_replay.h"
#include "netplay/vd_tasks.h"
#include <cassert>
#include <iostream>
namespace AxDspHle {
uint32_t g_axTaskPtr=123;
std::atomic<uint32_t> g_aramWindowGeneration{1};
}
std::atomic_bool g_auroraFrameActive{true},g_auroraFrameHadWork{false};
int g_gxFrameCount=12;
int32_t g_scissorLeft=2,g_scissorTop=3,g_scissorWidth=1280,g_scissorHeight=720;
float g_viewportState[6]{},g_projectionVector[7]{};
GxDisplayListState g_dlRecordState{};
HleGxState g_hleGxState{};
TexCopyState g_texCopyState{};
bool g_alphaCompareValid=false;
std::array<BoundTexInfo,8> g_boundTexMaps{};
static int invalidations=0;
static void invalidate() noexcept {++invalidations;}
#ifdef VD_DEVICE_TIMELINE
static AxDspHle::AxReplayState mixer;
static std::atomic<bool> irq{true};
static std::atomic<uint32_t> mask{0},jobs{0};
static std::deque<uint32_t> pending;
static std::mutex queueLock;
static uint8_t commands[256]{};
static uint8_t* cursor=commands;
static uint32_t written=0,capacity=256;
static uint64_t epoch=0;
static bool recording=false;
static std::mutex frontLock,workerLock;
static bool activeMix=false,queued=false,shuttingDown=false,workerEnabled=true;
#ifdef VD_GPU_TIMELINE
void captureTestGpu(VDTranslated::Tasks::Devices&);
void drawTestGpu(unsigned,unsigned);
#endif
void captureDevices(VDTranslated::Tasks::Devices& d){
#ifdef VD_GPU_TIMELINE
    captureTestGpu(d);
#endif
    AxDspHle::captureMixer(d,mixer,{frontLock,workerLock,activeMix,queued,shuttingDown,workerEnabled});
    VDReplay::captureGxMirrors(d,invalidate);
    VDReplay::captureInterrupts(d,irq,mask);
    VDReplay::captureCallbacks(d,queueLock,pending,[]{return true;});
    VDReplay::captureProducer(d,cursor,written,capacity,recording,epoch,jobs);
}
void resetDevices(){
    mixer.m_cpuMails.clear();mixer.m_bus[0][0]=0;
    g_hleGxState.fifoBytes.fill(0);g_hleGxState.fifoByteCount=0;
    g_dlRecordState.count=0;irq=true;mask=0;pending.clear();written=0;
}
void tickDevices(unsigned n,unsigned input){
#ifdef VD_GPU_TIMELINE
    drawTestGpu(n,input);
#endif
    assert(mixer.m_cpuMails.size()==n && g_hleGxState.fifoByteCount==n);
    assert(written==n&&pending.size()==n);
    commands[written++]=uint8_t(input+1);
    pending.push_back(n+input);
    mask=mask.load()*3+input+1;
    if(input)irq=!irq.load();
    mixer.m_cpuMails.push_back(input);
    mixer.m_bus[0][0]+=int(input+1);
    g_hleGxState.fifoBytes[g_hleGxState.fifoByteCount++]=uint8_t(input);
    g_dlRecordState.count+=input+1;
}
uint64_t deviceResult(){
    assert(g_hleGxState.fifoByteCount==12 && mixer.m_cpuMails.size()==12);
    uint64_t sum=uint32_t(mixer.m_bus[0][0])+g_dlRecordState.count;
    for(int i=0;i<12;++i){
        sum=sum*31+mixer.m_cpuMails.at(i);
        sum=sum*31+g_hleGxState.fifoBytes[i];
    }
    for(int i=0;i<12;++i)sum=sum*31+commands[i]+pending.at(i);
    return sum+mask.load()+irq.load();
}
#else
int main(){
    using namespace AxDspHle;
    using namespace VDReplay;
    std::mutex control,mix;
    bool busy=false,pending=false,stop=false,enabled=true;
    AxReplayGate gate{control,mix,busy,pending,stop,enabled};
    AxReplayState ax;
    auto take=[&](auto& b){captureMixer(b,ax,gate);captureGxMirrors(b,invalidate);};
    ax.m_cpuMails={3,5,8};ax.m_bus[0][6]=55;ax.m_cmdList[511]=17;
    ax.m_speakerFrames[2].speaker[17]=92;ax.m_auxOut[2].data[5]=-888;
    g_hleGxState.fifoBytes[7]=37;g_hleGxState.fifoByteCount=8;
    g_hleGxState.rawPacket={4,1,2};g_projectionVector[6]=2;
    g_boundTexMaps[3].objAddr=42;g_dlRecordState.count=14;
    WiiBoundary b;take(b);assert(b.valid());
    ax.m_cpuMails.clear();ax.m_bus[0][6]=0;ax.m_cmdList[511]=0;
    ax.m_speakerFrames[2].speaker[17]=0;ax.m_auxOut[2].data[5]=0;
    g_hleGxState.fifoBytes[7]=0;g_hleGxState.rawPacket.clear();
    g_projectionVector[6]=0;g_boundTexMaps[3].objAddr=0;g_dlRecordState.count=0;
    g_axTaskPtr=0;g_scissorHeight=0;
    int writes=0;
    auto restore=[&]{++writes;return true;};
    assert(!b.commit([]{return false;})&&ax.m_cpuMails.empty()&&!invalidations);
    busy=true;assert(!b.commit(restore));busy=false;
    pending=true;assert(!b.commit(restore));pending=false;
    g_auroraFrameHadWork=true;assert(!b.commit(restore));g_auroraFrameHadWork=false;
    g_hleGxState.inBegin=true;assert(!b.commit(restore));g_hleGxState.inBegin=false;
    assert(writes==0&&b.commit(restore)&&!b.commit(restore));
    assert(invalidations==1&&writes==1&&g_axTaskPtr==123&&g_scissorHeight==720);
    assert(ax.m_cpuMails.at(2)==8&&ax.m_bus[0][6]==55&&ax.m_cmdList[511]==17);
    assert(ax.m_speakerFrames[2].speaker[17]==92&&ax.m_auxOut[2].data[5]==-888);
    assert(g_hleGxState.fifoBytes[7]==37&&g_hleGxState.rawPacket.at(2)==2);
    assert(g_projectionVector[6]==2&&g_boundTexMaps[3].objAddr==42&&g_dlRecordState.count==14);
    WiiBoundary stale;take(stale);++g_aramWindowGeneration;assert(!stale.commit(restore));
    assert(writes==1);
    HostContext::Handle host{};
    assert(HostContext::InitializeScheduler(&host));
    {
        VDTranslated::Tasks tasks(host);
        VDTranslated::Tasks::Image snapshot;
        assert(tasks.add(1,2,[](CpuContext* cpu){
            ++cpu->gpr[4];g_hleGxState.fifoBytes[7]=88;g_axTaskPtr=19;
        },CpuContext{}));
        assert(tasks.saveWithDevices(snapshot,take));
        assert(tasks.step()==1&&tasks.find(1)->cpu.gpr[4]==1);
        ax.m_cpuMails.clear();
        pending=true;
        assert(!tasks.restore(snapshot,restore)&&writes==1&&g_axTaskPtr==19);
        pending=false;
        assert(tasks.restore(snapshot,restore)&&writes==2&&g_axTaskPtr==123);
        assert(ax.m_cpuMails.at(2)==8&&g_hleGxState.fifoBytes[7]==37);
        assert(tasks.find(1)->cpu.gpr[4]==0&&!tasks.restore(snapshot,restore));
        assert(tasks.saveWithDevices(snapshot,take)&&tasks.step()==1);
        {ExternalEffect sent;}
        assert(!tasks.restore(snapshot,restore)&&writes==2);
    }
    HostContext::ShutdownScheduler(host);
    std::cout<<"OK combined thread, GX and AX rollback through a fresh native fiber; external effect rejected\n";
    std::cout<<"OK AX mail, DSP commands, buses, speaker, aux, GX FIFO, vertex bytes, scissor, projection, display list and texture metadata; busy/unsafe restore rejected\n";
}
#endif
