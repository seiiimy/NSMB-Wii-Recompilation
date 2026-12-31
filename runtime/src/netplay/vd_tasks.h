#include "vd_os_return.h"
#pragma once
#include "host_context.h"
#include "vd_translated.h"
#include "vd_effects.h"
#include "vd_switch.h"
#include <optional>
#include <functional>
#include <algorithm>
#include <thread>
#include <memory>
#include <cfenv>
namespace VDTranslated {
// Cooperative translated entries only. The caller owns guest RAM and device state.
// No native stack, pointer to a suspended C++ local or host fiber is retained.
class Tasks {
public:
    using Entry=void(*)(CpuContext*);
    enum class State {Ready,Waiting,Exited};
    struct Thread {
        uint32_t id,priority,queue=0;
        Entry entry;
        CpuContext cpu;
        Snapshot stack;
        State state=State::Ready;
        uint64_t order;
        std::optional<VDReplay::SwitchReturn> pending;
        OsReturn tail{};
    };
private:
    struct Park {uint32_t queue; Snapshot stack; bool switching=false;uint32_t next=0;OsReturn tail{};};
    struct Job {
        HostContext::Handle parent;
        Thread* t;
        OsReturn::RestoreIrq irq;
        uint32_t next=0;
        bool ok=false;
    };
    inline static thread_local Job* runningJob=nullptr;
    static void invoke(void* param) noexcept {
        auto& job=*static_cast<Job*>(param);
        auto& t=*job.t;
        {
            Execution ex;
            if(!t.stack.path.empty())ex.resume=&t.stack;
            Scope scope(ex);
            runningJob=&job;
            try {
                MkwApplyHostNiMode(t.cpu.fpscr);
                if(t.tail.site!=OsReturn::None){
                    require(ex.resume&&t.tail.valid(job.irq));
                    ex.tail=t.tail;ex.restoreIrq=job.irq;
                    t.tail={};
                }
                t.entry(&t.cpu);
                require(ex.complete());
                t.state=State::Exited;
                t.stack={};
                job.ok=true;
            }catch(Park& p){
                job.next=p.next;t.tail=p.tail;
                t.stack=std::move(p.stack);
                if(p.switching){
                    t.pending.emplace(&t.cpu);
                    t.pending->previous=t.id;
                }
                t.queue=p.queue;
                t.state=t.queue?State::Waiting:State::Ready;
                job.ok=true;
            }catch(...){}
        }
        runningJob=nullptr;
        HostContext::Switch(job.parent);
        std::terminate();
    }
    HostContext::Handle parent;
    const std::thread::id owner=std::this_thread::get_id();
    const std::shared_ptr<int> token=std::make_shared<int>();
    std::vector<Thread> threads;
    uint64_t order=0;
    uint32_t selectedId=0;
    bool busy=false,fault=false;
    bool idle()const {return owner==std::this_thread::get_id() && !busy && HostContext::IsCurrent(parent);}
    static bool earlier(const Thread& a,const Thread& b){
        return a.priority!=b.priority?a.priority<b.priority:a.order<b.order;
    }
public:
    // Only owned CPU-side device values are valid across translated steps.
    // Host effects and native parked callbacks retain their separate guards.
    class Devices {
        friend class Tasks;
        struct Part {std::function<bool()> valid;std::function<void()> restore;};
        std::vector<Part> parts;
        bool usable=true;
        bool valid()const{
            if(!usable||parts.empty())return false;
            for(const auto& p:parts)if(!p.valid())return false;
            return true;
        }
    public:
        void reject(){usable=false;}
        template<class Check,class Restore> void add(Check check,Restore restore){
            static_assert(std::is_nothrow_invocable_v<Restore&>);
            parts.push_back({std::move(check),std::move(restore)});
        }
        template<class T> void remember(T& value){
            static_assert(std::is_trivially_copyable_v<T>);
            add([]{return true;},[&value,saved=value]() noexcept {value=saved;});
        }
    };
    class Image {
        std::shared_ptr<Devices> devices;
        friend class Tasks;
        VDReplay::EffectStamp effects;
        std::shared_ptr<int> token;
        std::vector<Thread> threads;
        uint64_t order=0;
        uint32_t selectedId=0;
    };
    const OsReturn::RestoreIrq restoreIrq;
    const OsReturn::WakeCheck ready;
    explicit Tasks(HostContext::Handle h,OsReturn::RestoreIrq irq=nullptr,OsReturn::WakeCheck check=nullptr)
        :parent(h),restoreIrq(irq),ready(check){}
    static bool managed(){return runningJob!=nullptr;}
    // The Wii scheduler already selected and unlinked the next thread. Do not
    // run the selection again on resume, or skip over a nested native caller.
    static void handoff(uint32_t from,uint32_t to,const CpuContext& cpu,OsReturn tail){
        require(runningJob && runningJob->t->id==from && to && tail.site!=OsReturn::None &&
                tail.valid(runningJob->irq));
        if(from==to)return;
        throw Park{0,checkpoint(uint32_t(tail.site),cpu),true,to,tail};
    }
    uint32_t selected()const{return idle()?selectedId:0;}
    Tasks(const Tasks&)=delete;
    // Only after a completed HLE operation that permits C++ unwinding.
    [[noreturn]] static void park(uint32_t target,const CpuContext& cpu,uint32_t queue=0){
        throw Park{queue,checkpoint(target,cpu)};
    }
    // A switch whose only remaining native work is selecting the saved context.
    [[noreturn]] static void parkSwitch(uint32_t target,const CpuContext& cpu,uint32_t queue){
        throw Park{queue,checkpoint(target,cpu),true};
    }
    bool reap(){
        if(!idle()||fault)return false;
        threads.erase(std::remove_if(threads.begin(),threads.end(),[](auto& t){return t.state==State::Exited;}),threads.end());
        return true;
    }
    bool add(uint32_t id,uint32_t priority,Entry fn,const CpuContext& cpu){
        if(!idle()||fault||!id||!fn||priority>31)return false;
        for(auto& t:threads)if(t.id==id)return false;
        threads.push_back({id,priority,0,fn,cpu,{},State::Ready,order++});
        return true;
    }
    bool save(Image& out)const {
        if(!idle()||fault)return false;
        Image copy;
        copy.selectedId=selectedId;copy.token=token;copy.threads=threads;copy.order=order;
        if(!copy.effects.valid())return false;
        out=std::move(copy);
        return true;
    }
    template<class Capture> bool saveWithDevices(Image& out,Capture capture)const {
        Image saved;
        if(!save(saved))return false;
        saved.devices=std::make_shared<Devices>();
        capture(*saved.devices);
        if(!saved.devices->valid()||!saved.effects.valid())return false;
        out=std::move(saved);
        return true;
    }
    template<class Restore> bool restore(const Image& image,Restore restoreGuest){
        if(!idle()||image.token!=token||!image.effects.valid())return false;
        auto copy=image.threads;
        if(image.devices&&!image.devices->valid())return false;
        if(!image.effects.valid()||!restoreGuest())return false;
        if(image.devices){
            image.devices->usable=false; // swaps consume the prepared copy
            for(auto& p:image.devices->parts)p.restore();
        }
        threads.swap(copy);selectedId=image.selectedId;order=image.order;fault=false;
        return true;
    }
    uint32_t wake(uint32_t queue){
        if(!idle()||fault||!queue)return 0;
        Thread* next=nullptr;
        for(auto& t:threads)if(t.state==State::Waiting&&t.queue==queue&&(!next||earlier(t,*next)))next=&t;
        if(!next)return 0;
        next->state=State::Ready;next->queue=0;next->order=order++;
        return next->id;
    }
    uint32_t step(){return dispatch(0,0,nullptr);}
    uint32_t stepAfterSwitch(uint32_t running,uint32_t currentWord,const CpuContext& selected){
        return dispatch(running,currentWord,&selected);
    }
private:
    uint32_t dispatch(uint32_t running,uint32_t currentWord,const CpuContext* selected){
        if(!idle()||fault||current)return 0;
        Thread* next=nullptr;
        for(auto& t:threads)if(t.state==State::Ready&&(!selectedId||selectedId==t.id)&&(!next||earlier(t,*next)))next=&t;
        if(!next)return 0;
        if(next->pending){
            if(!selected || !next->pending->resumed(running,currentWord))return 0;
            if(next->tail.waiting() && (next->tail.sleeper!=running||!ready||!ready(next->tail)))return 0;
        }else if(selected)return 0;
        std::fenv_t saved;
        if(std::fegetenv(&saved)){fault=true;return 0;}
        Job job{parent,next,restoreIrq};
        auto h=HostContext::Create(1024*1024,invoke,&job);
        if(!h){fault=true;return 0;}
        if(next->pending){
            next->pending->apply(&next->stack.after,selected);
            next->pending.reset();
        }
        busy=true;
        HostContext::Switch(h);
        HostContext::Destroy(h);
        busy=false;
        if(std::fesetenv(&saved)||!job.ok){fault=true;return 0;}
        selectedId=job.next;
        if(selectedId && std::none_of(threads.begin(),threads.end(),[this](const Thread& t){
            return t.id==selectedId && t.state==State::Ready;
        })){fault=true;return 0;}
        next->order=order++;
        return next->id;
    }
public:
    const Thread* find(uint32_t id)const {
        if(!idle()||fault)return nullptr;
        for(auto& t:threads)if(t.id==id)return &t;
        return nullptr;
    }
};
}
