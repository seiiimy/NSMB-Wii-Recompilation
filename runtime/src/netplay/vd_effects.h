#pragma once
#include <atomic>
#include <cstdint>
namespace VDReplay {
// High 16 bits counts active sinks. Low 48 bits changes at completion. The scheduler
// must still join workers before applying a snapshot. Never wait on a callback.
inline std::atomic<uint64_t> effectClock{0};
struct ExternalEffect {
    static constexpr uint64_t unit=uint64_t{1}<<48;
    ExternalEffect() noexcept {effectClock.fetch_add(unit);}
    ~ExternalEffect() {
        auto old=effectClock.load();
        while(!effectClock.compare_exchange_weak(old,((old-unit)&0xffff000000000000ULL)|((old+1)&0xffffffffffffULL))) {}
    }
    ExternalEffect(const ExternalEffect&)=delete;
};
class EffectStamp {
    uint64_t value=effectClock.load();
public:
    bool valid() const noexcept {return value<ExternalEffect::unit && value==effectClock.load();}
};
}
