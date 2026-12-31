#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <vector>
namespace VDReplay {
template<class Image>
void captureInterrupts(Image& image,std::atomic<bool>& enabled,std::atomic<uint32_t>& mask){
    const bool wasEnabled=enabled.load();
    const auto wasMask=mask.load();
    image.add([]{return true;},[&enabled,&mask,wasEnabled,wasMask]() noexcept {
        mask.store(wasMask);
        enabled.store(wasEnabled);
    });
}
// The guest thread is parked. No files or host handles may be open across this boundary.
template<class Image,class Item,class Idle>
void captureCallbacks(Image& image,std::mutex& lock,std::deque<Item>& pending,Idle idle){
    static_assert(std::is_trivially_copyable_v<Item>);
    if(!idle()){image.reject();return;}
    std::lock_guard guard(lock);
    if(pending.size()>4096){image.reject();return;}
    auto copy=std::make_shared<std::deque<Item>>(pending);
    image.add(idle,[&lock,&pending,copy]() noexcept {
        std::lock_guard g(lock);
        pending.swap(*copy);
    });
}
// Only bytes still owned by the producer. Epoch changes as soon as the
// producer submits, clears or reinitializes a command stream.
template<class Image>
void captureProducer(Image& image,uint8_t*& data,uint32_t& size,uint32_t& capacity,
                     const bool& recording,const uint64_t& epoch,const std::atomic<uint32_t>& jobs){
    if(recording || jobs.load() || !data || size>capacity || size>(8u<<20)){
        image.reject();return;
    }
    auto bytes=std::make_shared<std::vector<uint8_t>>(data,data+size);
    image.add([&data,&size,&capacity,&recording,&epoch,&jobs,at=epoch,bytes]{
        return !recording && !jobs.load() && data && epoch==at && size<=capacity && bytes->size()<=capacity;
    },[&data,&size,bytes]() noexcept {
        if(!bytes->empty())std::memcpy(data,bytes->data(),bytes->size());
        size=uint32_t(bytes->size());
    });
}
}
