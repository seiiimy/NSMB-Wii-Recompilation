#pragma once
#include <algorithm>
#include <cstdint>
#include <deque>
#include <span>
#include <vector>
namespace VDTranslated {
// Output bytes are owned by the local simulation. No GPU handles, external paths,
// live pointers or network-provided code are retained. A committed frame is final.
class Outputs {
public:
    enum Kind { Pixels, Samples, Write };
    struct Item {
        Kind kind;
        uint32_t resource,offset;
        std::vector<uint8_t> bytes;
        bool operator==(const Item&) const=default;
    };
private:
    struct FrameData { int64_t id;std::vector<Item> items;size_t charge=0; };
    std::deque<FrameData> queue;
    int64_t first=0;
    bool failed=false;
    size_t used=0,budget;
public:
    explicit Outputs(size_t limit=32u<<20):budget(limit){}
    bool begin(int64_t frame){
        if(failed || queue.size()>=21 || frame!=first+int64_t(queue.size()))return false;
        queue.push_back({frame,{}});return true;
    }
    bool push(Kind kind,uint32_t resource,uint32_t offset,std::span<const uint8_t> bytes){
        if(failed || queue.empty() || bytes.empty() || bytes.size()>UINT32_MAX-offset ||
           bytes.size()>budget-used || sizeof(Item)>budget-used-bytes.size())return false;
        auto& frame=queue.back();
        frame.items.push_back({kind,resource,offset,{bytes.begin(),bytes.end()}});
        used+=sizeof(Item)+bytes.size();
        frame.charge+=sizeof(Item)+bytes.size();
        return true;
    }
    // Overlay pending changes on data read from a confirmed local resource.
    void overlay(uint32_t resource,uint32_t offset,std::span<uint8_t> dst) const {
        for(auto& f:queue)for(auto& it:f.items){
            if(it.kind!=Write || it.resource!=resource)continue;
            size_t lo=std::max(it.offset,offset);
            size_t hi=std::min(it.offset+it.bytes.size(),offset+dst.size());
            if(hi>lo)std::copy_n(it.bytes.data()+(lo-it.offset),hi-lo,dst.data()+(lo-offset));
        }
    }
    bool canRewind(int64_t frame) const noexcept {
        return !failed && frame>=first && frame<=first+int64_t(queue.size());
    }
    bool rewind(int64_t frame){
        if(!canRewind(frame))return false;
        while(!queue.empty() && queue.back().id>=frame){
            used-=queue.back().charge;queue.pop_back();
        }
        return true;
    }
    // Sink failure is terminal: a partial disk write cannot safely be retried here.
    template<class Sink> bool confirm(int64_t through,Sink&& sink){
        if(failed || through>=first+int64_t(queue.size()))return false;
        while(!queue.empty() && queue.front().id<=through){
            auto& frame=queue.front();
            failed=true;
            for(const auto& item:frame.items){
                if(!sink(frame.id,item))return false;
            }
            failed=false;
            used-=frame.charge;queue.pop_front();++first;
        }
        return true;
    }
    size_t pending()const{return queue.size();}
};
}
