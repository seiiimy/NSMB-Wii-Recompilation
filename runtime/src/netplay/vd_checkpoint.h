#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <deque>
#include <vector>
#include <type_traits>

// Local history, one full image and a bounded deque of reverse page deltas.
// Metadata is owned by the emulator. Never accept remote images or overwrite
// the live memory while the scheduler has native threads in flight.
namespace VDReplay {
template<class State> class History {
    static_assert(std::is_trivially_copyable_v<State>);
    static constexpr size_t page = 4096;
    struct Delta {
        uint64_t frame;
        State state;
        std::vector<size_t> offsets;
        std::vector<uint8_t> bytes;
        size_t storage() const { return offsets.size()*sizeof(size_t)+bytes.size(); }
    };
    std::vector<uint8_t> image;
    std::deque<Delta> undo;
    size_t depth, budget, cost=0;
    uint64_t current=0;
    State latest{};
public:
    explicit History(size_t steps=8, size_t bytes=64u<<20):depth(steps),budget(bytes) {}
    size_t count() const { return image.empty()?0:undo.size()+1; }
    bool save(uint64_t frame,const State& state,const uint8_t* a,size_t na,const uint8_t* b,size_t nb) {
        if(!a || !b || !na || !nb || na%page || nb%page || na>SIZE_MAX-nb) return false;
        if(!image.empty() && (frame!=current+1 || image.size()!=na+nb)) return false;
        if(image.empty()) {
            image.resize(na+nb);
            std::memcpy(image.data(),a,na);
            std::memcpy(image.data()+na,b,nb);
        } else {
            Delta d{current,latest,{},{}};
            bool over=false;
            for(size_t i=0;i<image.size();i+=page) {
                const auto* src=i<na?a+i:b+(i-na);
                auto* dst=image.data()+i;
                if(!std::memcmp(src,dst,page)) continue;
                if(!over && d.storage()+page+sizeof(size_t)<=budget) {
                    d.offsets.push_back(i);
                    d.bytes.insert(d.bytes.end(),dst,dst+page);
                } else over=true;
                std::memcpy(dst,src,page);
            }
            if(over || !depth){undo.clear(); cost=0;}
            else {
                while(!undo.empty() && (undo.size()>=depth || cost>budget-d.storage())) {
                    cost-=undo.front().storage();
                    undo.pop_front();
                }
                cost+=d.storage();
                undo.push_back(std::move(d));
            }
        }
        current=frame;
        latest=state;
        return true;
    }
    bool read(uint64_t frame, State& out, std::vector<uint8_t>& ram) const {
        if(image.empty() || frame>current || current-frame>undo.size()) return false;
        ram=image;
        out=latest;
        for(auto it=undo.rbegin();it!=undo.rend() && it->frame>=frame;++it){
            out=it->state;
            for(size_t k=0;k<it->offsets.size();++k)
                std::memcpy(ram.data()+it->offsets[k],it->bytes.data()+k*page,page);
        }
        return true;
    }
    // Restore a checkpoint into caller-owned buffers without a second full image.
    bool restore(uint64_t frame,State& out,uint8_t* a,size_t na,uint8_t* b,size_t nb) {
        if(!a || !b || !na || !nb || na%page || nb%page || na>SIZE_MAX-nb ||
           na+nb!=image.size() || frame>current || current-frame>undo.size()) return false;
        // Also restore writes made since the most recent save, including pages absent
        // from the historical deltas. The caller must freeze its own machine first.
        if(!rewind(frame)) return false;
        for(size_t i=0;i<image.size();i+=page){
            auto* dst=i<na?a+i:b+(i-na);
            const auto* src=image.data()+i;
            if(std::memcmp(src,dst,page)) std::memcpy(dst,src,page);
        }
        out=latest;
        return true;
    }
    bool rewind(uint64_t frame) {
        if(image.empty() || frame>current || current-frame>undo.size()) return false;
        while(current!=frame){
            auto& d=undo.back();
            for(size_t k=0;k<d.offsets.size();++k)
                std::memcpy(image.data()+d.offsets[k],d.bytes.data()+k*page,page);
            current=d.frame;
            latest=d.state;
            cost-=d.storage();
            undo.pop_back();
        }
        return true;
    }
};
}
