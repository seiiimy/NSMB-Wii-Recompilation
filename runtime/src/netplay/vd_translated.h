#pragma once
#include "vd_os_return.h"
#include "isa/ppc_isa_context.h"
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>
#include <stdexcept>

// Process-local. Never decode frames received from another machine.
namespace VDTranslated {
struct Link {
    uint32_t function=0,site=0,target=0;
    CpuContext before{};
    std::vector<unsigned char> locals;
};
struct Snapshot {
    std::vector<Link> path;
    CpuContext after{};
};
struct Execution {
    std::vector<Link> live;
    const Snapshot* resume=nullptr;
    size_t cursor=0;
    OsReturn tail{};
    OsReturn::RestoreIrq restoreIrq=nullptr;
    bool complete() const noexcept {return !resume || cursor==resume->path.size();}
};
inline thread_local Execution* current=nullptr;
struct Scope {
    Execution* previous;
    explicit Scope(Execution& e):previous(current) {current=&e;}
    ~Scope(){current=previous;}
    Scope(const Scope&)=delete;
};
inline void require(bool ok) {
    if(!ok)throw std::logic_error("VD translated continuation mismatch");
}
// Called only at an explicitly completed, replay-safe HLE seam. The call has
// already produced its result. A resume must not perform its side effects again.
inline Snapshot checkpoint(uint32_t completedTarget,const CpuContext& cpu) {
    require(current && current->complete() && !current->live.empty());
    const auto& live=current->live;
    for(size_t i=0;i<live.size();++i) {
        require(live[i].site && live[i].target==(i+1<live.size()?live[i+1].function:completedTarget));
    }
    return {live,cpu};
}
class Frame {
    Execution* e=current;
    size_t depth=0;
    const Link* pending=nullptr;
    template<class T> static void put(unsigned char*& ptr,T value) {
        static_assert(std::is_arithmetic_v<T> || std::is_same_v<T,PPC_FPR>);
        std::memcpy(ptr,&value,sizeof value); ptr+=sizeof value;
    }
    template<class T> static void get(const unsigned char*& ptr,T& dst) {
        std::remove_cv_t<T> value{};
        std::memcpy(&value,ptr,sizeof value);ptr+=sizeof value;dst=value;
    }
public:
    explicit Frame(uint32_t fn) {
        if(!e)return;
        depth=e->live.size();
        if(!e->complete()) {
            pending=&e->resume->path.at(e->cursor);
            require(pending->function==fn && depth==e->cursor && pending->site);
        }
        e->live.emplace_back().function=fn;
    }
    Frame(const Frame&)=delete;
    ~Frame(){if(e)e->live.pop_back();}
    uint32_t site() const noexcept {return pending?pending->site:0;}
    template<class... T> bool call(uint32_t id,uint32_t target,CpuContext* cpu,T&... locals) {
        if(!e)return true;
        auto& link=e->live.at(depth);
        constexpr size_t bytes=(size_t{0}+...+sizeof(T));
        if(pending) {
            require(id==pending->site && target==pending->target && pending->locals.size()==bytes);
            link=*pending;
            const unsigned char* ptr=link.locals.data();
            (get(ptr,locals),...);
            pending=nullptr;
            ++e->cursor;
            if(e->complete()) {
                *cpu=e->resume->after;
                MkwApplyHostNiMode(cpu->fpscr);
                if(e->tail.site!=OsReturn::None){
                    require(uint32_t(e->tail.site)==target && e->tail.valid(e->restoreIrq));
                    e->tail.finish(*cpu,e->restoreIrq);
                    e->tail={};
                }
                return false;
            }
            require(e->resume->path.at(e->cursor).function==target);
            *cpu=link.before;
            MkwApplyHostNiMode(cpu->fpscr);
            return true;
        }
        link.site=id;link.target=target;link.before=*cpu;
        link.locals.resize(bytes);
        unsigned char* ptr=link.locals.data();
        (put(ptr,locals),...);
        return true;
    }
    template<class GetTarget,class Dispatch,class... T>
    void indirect(uint32_t id,CpuContext* cpu,GetTarget getTarget,Dispatch dispatch,T&... locals) {
        const auto target=pending ? pending->target : getTarget();
        if(call(id,target,cpu,locals...))dispatch(target);
        returned();
    }
    void returned(){if(e)e->live.at(depth).site=0;}
};
}
