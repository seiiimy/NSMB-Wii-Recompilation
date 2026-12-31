#pragma once
// Only for deterministic tasks with explicit I/O. The replay loop is private to the
// task. Never reissue external effects (network, audio, storage, GPU) during replay.
#include "host_context.h"
#include <array>
#include <memory>
#include <thread>
#include <type_traits>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace VDReplay {
// A checkpoint denotes an exchange at which the worker is parked. Reconstruct
// the entire call path by invoking Program on a clean worker stack and replaying the
// ordered, bounded transcript. Handles, stack bytes and pointers never travel.
template<class Program, size_t Capacity>
class NativeJournal {
public:
    using In=typename Program::In;
    using Out=typename Program::Out;
    static_assert(std::is_trivially_copyable_v<In> && std::is_trivially_copyable_v<Out>);
    static_assert(Capacity>0);
private:
    struct Worker {
        HostContext::Handle caller=nullptr, self=nullptr;
        const In* input=nullptr;
        Out output{};
        bool ready=false,done=false,stop=false;
        static void entry(void* ptr) noexcept {
            auto& w=*static_cast<Worker*>(ptr);
            for (;;) {
                Program::execute(w);
                w.done=true;
                HostContext::Switch(w.caller);
                // A parked worker is unrolled completely before it can be reused.
                w.done=false;
                w.stop=false;
            }
        }
        bool exchange(const Out& value,In& next) noexcept {
            output=value;
            ready=true;
            HostContext::Switch(caller);
            if(stop) return false;
            next=*input;
            return true;
        }
        bool resume(HostContext::Handle parent,const In* command) {
            if(done || !self) return false;
            caller=parent;input=command;ready=false;
            HostContext::Switch(self);
            input=nullptr;
            return ready && !done;
        }
        void park(HostContext::Handle parent) {
            if(!self) return;
            if(!done) {
                caller=parent;stop=true;
                HostContext::Switch(self); // unwind ordinary task-local C++ objects
                if(!done) std::terminate();
            }
        }
        bool restart(HostContext::Handle parent) {
            park(parent);
            caller=parent;input=nullptr;ready=false;
            HostContext::Switch(self);
            return ready && !done;
        }
        void dispose(HostContext::Handle parent) {
            if(!self)return;
            park(parent);
            HostContext::Destroy(self); self=nullptr;
        }
    };
    struct Record { In command{}; Out expected{}; };
    std::array<Record,Capacity> log{};
    size_t count=0;
    std::unique_ptr<Worker> active,spare;
    std::thread::id owner{};
    Out initial{};
    HostContext::Handle parent() const {
#ifdef _WIN32
        if(owner!=std::this_thread::get_id() || !IsThreadAFiber()) return nullptr;
        return GetCurrentFiber();
#else
        return nullptr;
#endif
    }
    static std::unique_ptr<Worker> spawn(HostContext::Handle parent) {
        auto w=std::make_unique<Worker>();
        w->self=HostContext::Create(256u*1024u,Worker::entry,w.get());
        if(!w->resume(parent,nullptr)) { w->dispose(parent);return {}; }
        return w;
    }
public:
    NativeJournal()=default;
    NativeJournal(const NativeJournal&)=delete;
    NativeJournal& operator=(const NativeJournal&)=delete;
    ~NativeJournal() { if(active && !close()) std::terminate(); }
    bool open() {
        if(active) return false;
        owner=std::this_thread::get_id();
        auto p=parent();if(!p)return false;
        active=spawn(p);if(!active)return false;
        initial=active->output;count=0;return true;
    }
    bool close() {
        if(!active) return true;
        auto p=parent();if(!p || p==active->self)return false;
        if(spare){spare->dispose(p);spare.reset();}
        active->dispose(p);active.reset();count=0;return true;
    }
    size_t position() const {return count;}
    const Out* output() const {return active && !active->done ? &active->output : nullptr;}
    bool push(const In& cmd) {
        auto p=parent();
        if(!p || !active || p==active->self || count>=Capacity)return false;
        if(!active->resume(p,&cmd)) return false;
        log[count++]={cmd,active->output};return true;
    }
    bool rewind(size_t target) {
        auto p=parent();
        if(!p || !active || p==active->self || target>count)return false;
        // Keep the old fiber intact until every yield and result agrees.
        if(!spare)spare=spawn(p);
        else if(!spare->restart(p))return false;
        if(!spare)return false;
        bool match=spare->output==initial;
        for(size_t i=0;match && i<target;++i)
            match=spare->resume(p,&log[i].command) && spare->output==log[i].expected;
        if(!match) {spare->park(p);return false;}
        active.swap(spare);count=target;
        spare->park(p);return true;
    }
};
}
