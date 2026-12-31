#include "netplay/vd_io.h"
#include "netplay/vd_audio.h"
#include "netplay/vd_boundary.h"
#include <cassert>
#include <iostream>
struct Backend {
    int init=0,be=0,le=0;
    bool Init(uint32_t rate,int channels){++init;return channels==2&&rate==32000;}
    bool PushWiiAiSamplesBE16(const uint8_t* p,size_t n){++be;return n==4&&p[1]==7;}
    bool PushSamplesLE16(const int16_t* p,size_t n){++le;return n==2&&p[0]==19&&p[1]==-28;}
};
int main(){
    using namespace VDReplay;
    using namespace VDTranslated;
    Backend backend;
    Outputs outputs;
    uint8_t samples[]={0,99,0,0};
    int16_t stereo[]={19,-28};
    assert(outputs.begin(0));
    {AudioFrame scope(outputs);assert(AudioFrame::stage(AudioFrame::WiiBE,32000,samples,4));}
    assert(outputs.rewind(0)&&outputs.begin(0));
    samples[1]=7;
    {
        AudioFrame scope(outputs);
        assert(AudioFrame::stage(AudioFrame::WiiBE,32000,samples,4));
        assert(AudioFrame::stage(AudioFrame::StereoLE,32000,stereo,4));
    }
    samples[1]=0;stereo[0]=0;
    auto sink=[&](auto,const Outputs::Item& x){return AudioFrame::publish(x,backend);};
    assert(!backend.init&&outputs.confirm(0,sink)&&outputs.confirm(0,sink));
    assert(backend.init==2&&backend.be==1&&backend.le==1);
    Outputs small(2);assert(small.begin(0));
    {AudioFrame scope(small);assert(!AudioFrame::stage(AudioFrame::WiiBE,32000,samples,4)&&!scope.good());}
    uint8_t first[16]={9,3,5},second[32]={};
    auto* data=first;
    uint32_t used=3,capacity=sizeof(first);
    uint64_t epoch=2;
    bool recording=false,open=false;
    std::atomic<uint32_t> jobs{0},mask{16};
    std::atomic<bool> enabled{false};
    std::mutex lock;
    std::deque<uint32_t> callbacks{20,21};
    auto take=[&](WiiBoundary& b){
        captureProducer(b,data,used,capacity,recording,epoch,jobs);
        captureInterrupts(b,enabled,mask);
        captureCallbacks(b,lock,callbacks,[&]{return !open;});
    };
    WiiBoundary b;take(b);
    data=second;used=13;capacity=sizeof(second);enabled=true;mask=0;callbacks.clear();
    int writes=0;
    auto restore=[&]{++writes;return true;};
    jobs=1;assert(!b.commit(restore));jobs=0;
    open=true;assert(!b.commit(restore));open=false;
    recording=true;assert(!b.commit(restore));recording=false;
    assert(!writes&&b.commit(restore)&&writes==1);
    assert(used==3&&second[0]==9&&second[2]==5&&!enabled&&mask==16&&callbacks.at(1)==21);
    WiiBoundary stale;take(stale);++epoch;assert(!stale.commit(restore)&&writes==1);
    std::cout<<"OK confirmed PCM, canceled audio, budget; GX producer relocation, submission barrier, interrupts and callbacks\n";
}