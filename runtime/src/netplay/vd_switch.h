#pragma once
#include "isa/ppc_isa_context.h"
#include <cstdint>
namespace VDReplay {
// The two guest OS words may disagree when control returned to the scheduler.
struct SwitchReturn {
    uint32_t previous=0;
    CpuContext caller{};
    bool hasCaller=false;
    explicit SwitchReturn(const CpuContext* cpu) :hasCaller(cpu!=nullptr) {
        if(cpu)caller=*cpu;
    }
    bool resumed(uint32_t running,uint32_t current) const noexcept {
        return previous && previous==running && previous==current;
    }
    void apply(CpuContext* out,const CpuContext* selected) const noexcept {
        if(!out || (!selected&&!hasCaller))return;
        *out=selected?*selected:caller;
        MkwApplyHostNiMode(out->fpscr);
    }
};
}
