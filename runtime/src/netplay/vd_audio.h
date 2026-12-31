#pragma once
#include "vd_outputs.h"
#include <cstring>
namespace VDTranslated {
// Bind only on the simulating thread. A speculative DMA block owns its sample
// data until the corresponding frame is confirmed or discarded.
class AudioFrame {
    inline static thread_local AudioFrame* active=nullptr;
    AudioFrame* previous=active;
    Outputs& out;
    bool ok=true;
public:
    explicit AudioFrame(Outputs& output):out(output){active=this;}
    ~AudioFrame(){active=previous;}
    AudioFrame(const AudioFrame&)=delete;
    bool good()const{return ok;}
    static bool deferred(){return active!=nullptr;}
    enum Format : uint32_t { WiiBE=1,StereoLE=2 };
    static bool stage(Format format,uint32_t rate,const void* data,size_t length){
        if(!active || !active->ok)return false;
        if(!data || !rate || length%4 || !length || (format!=WiiBE&&format!=StereoLE)){
            active->ok=false;return false;
        }
        active->ok=active->out.push(Outputs::Samples,format,rate,
            {static_cast<const uint8_t*>(data),length});
        return active->ok;
    }
    template<class Backend> static bool publish(const Outputs::Item& item,Backend& backend){
        if(active||item.kind!=Outputs::Samples||!item.offset||item.bytes.empty()||item.bytes.size()%4||
           (item.resource!=WiiBE&&item.resource!=StereoLE))return false;
        if(!backend.Init(item.offset,2))return false;
        if(item.resource==WiiBE)return backend.PushWiiAiSamplesBE16(item.bytes.data(),item.bytes.size());
        std::vector<int16_t> aligned(item.bytes.size()/sizeof(int16_t));
        std::memcpy(aligned.data(),item.bytes.data(),item.bytes.size());
        return backend.PushSamplesLE16(aligned.data(),aligned.size());
    }
};
bool PublishAudio(const Outputs::Item&);
}
