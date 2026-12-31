#pragma once
#include "vd_effects.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>
#include "isa/ppc_isa_context.h"

namespace VDReplay {
// HostContext handles and native C++ stacks are never copied, serialized or sent.
// A continuation is valid only while its scheduler is parked at the same call.
inline thread_local uint64_t nativeRevision=0;
inline void invalidateContinuation() noexcept { ++nativeRevision; }
struct BoundaryScope {
    BoundaryScope() noexcept { invalidateContinuation(); }
    ~BoundaryScope() { invalidateContinuation(); }
    BoundaryScope(const BoundaryScope&)=delete;
    BoundaryScope& operator=(const BoundaryScope&)=delete;
};
class WiiBoundary {
    struct Part { std::function<bool()> valid; std::function<void()> restore; };
    std::vector<Part> parts;
    const std::thread::id owner=std::this_thread::get_id();
    uint64_t revision=nativeRevision;
    EffectStamp effects;
    bool usable=true;
public:
    WiiBoundary()=default;
    WiiBoundary(const WiiBoundary&)=delete;
    WiiBoundary& operator=(const WiiBoundary&)=delete;
    void reject() noexcept { usable=false; }
    template<class Check,class Restore> void add(Check check,Restore restore) {
        static_assert(std::is_nothrow_invocable_v<Restore&>);
        parts.push_back({std::move(check),std::move(restore)});
    }
    template<class T> void remember(T& value) {
        static_assert(std::is_trivially_copyable_v<T>);
        add([] {return true;},[&value,saved=value]() noexcept {value=saved;});
    }
    template<class T> void rememberAtomic(std::atomic<T>& value) {
        add([] {return true;},[&value,saved=value.load()]() noexcept {value.store(saved);});
    }
    bool valid() const {
        if (!usable || !effects.valid() || owner!=std::this_thread::get_id() || revision!=nativeRevision || parts.empty()) return false;
        for (const auto& p:parts) if (!p.valid()) return false;
        return true;
    }
    // Single use, local scheduler only, after joining workers. Check all components
    // before touching any state, including the caller's RAM restoration.
    template<class RestoreRam> bool commit(RestoreRam restoreRam) {
        if (!valid() || !restoreRam()) return false;
        usable=false;
        for(auto& p:parts) p.restore();
        invalidateContinuation();
        return true;
    }
};
void CaptureClock(WiiBoundary&);
void CaptureFrameInput(WiiBoundary&);
void CaptureKpad(WiiBoundary&);
void CaptureWpad(WiiBoundary&);
void CaptureDma(WiiBoundary&);
void CaptureSleep(WiiBoundary&);
void CaptureAlarm(WiiBoundary&);
void CaptureVi(WiiBoundary&);
}
