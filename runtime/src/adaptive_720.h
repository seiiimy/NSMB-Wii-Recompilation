#pragma once
#include <atomic>
#include <cmath>
// Independent of guest time. Changes only framebuffer height at a safe frame boundary.
namespace DisplaySettings {
// A stalled input latch is not a graphics benchmark. Consume the flag on the
// render boundary even if the adaptive mode is off or the guest thread changes.
inline std::atomic<bool> networkWait{false};
inline void NoteNetworkWait() noexcept {networkWait.store(true,std::memory_order_relaxed);}
inline bool TakeNetworkWait() noexcept {return networkWait.exchange(false,std::memory_order_relaxed);}
class Adaptive720 {
    int sustained=0;
    int frames=0, slow=0, badWindows=0, goodWindows=0, cooldown=120;
    double elapsed=0;
    float scale=1.5f;
public:
    float current() const { return scale; }
    bool sample(double ms,bool stalled=false) {
        if (stalled)return false;
        if (!std::isfinite(ms) || ms<=0 || ms>90) {
            sustained=frames=slow=badWindows=goodWindows=0; elapsed=0;
            return false; // long pause, minimized or loading
        }
        if (cooldown>0) { --cooldown; return false; }
        elapsed+=ms;
        slow+=ms>19.0;
        sustained+=ms>17.25;
        if (++frames<90) return false;
        const bool pressure=(elapsed>90*18.0 && slow>=9) || (elapsed>90*17.4 && sustained>=72);
        const bool stable=elapsed<90*16.95 && slow<=2;
        sustained=frames=slow=0; elapsed=0;
        badWindows=pressure ? badWindows+1 : 0;
        goodWindows=stable ? goodWindows+1 : 0;
        if (badWindows>=2 && scale>0.75f) scale-=0.25f;
        else if (goodWindows>=8 && scale<1.5f) scale+=0.25f;
        else {
            if (scale==1.5f) goodWindows=0;
            if (scale==0.75f) badWindows=0;
            return false;
        }
        badWindows=goodWindows=0;
        cooldown=180;
        return true;
    }
};
}
