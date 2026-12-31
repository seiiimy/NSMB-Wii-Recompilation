#pragma once
#include "netplay/vd_journal.h"
#include "netplay/vd_replay.h"
#include <array>
#include <algorithm>

namespace VDReplay {
// Controller preparation is side-effect free. A network thread can keep accepting
// packets while this program is suspended. No handles or guest RAM in the log.
struct PadProgram {
    struct In {
        std::array<Input,4> pads{};
        uint8_t received=0,players=0;
    };
    struct Out {
        std::array<Input,4> pads{};
        std::array<uint32_t,4> pressed{},released{};
        uint32_t sequence=0;
        bool operator==(const Out&) const =default;
    };
    template<class Worker>
    static void execute(Worker& worker) noexcept {
        Out result{};
        In command{};
        std::array<Input,4> held{};
        while(worker.exchange(result,command)) {
            ++result.sequence;
            for(unsigned i=0;i<command.players && i<4;++i) {
                if(command.received & (1u<<i)) held[i]=command.pads[i];
                Input current=held[i];
                if(i && held[0].kind==3) {
                    current={};current.connected=true;current.sample.acc[1]=-1.0f;
                }
                const uint32_t before=result.pads[i].sample.hold;
                result.pressed[i]=current.sample.hold & ~before;
                result.released[i]=before & ~current.sample.hold;
                result.pads[i]=current;
            }
        }
    }
};

// Work on one prediction horizon at a time. The first command always supplies
// all channels, including the last known remote samples. No unbounded session log.
class PadWindow {
public:
    static constexpr size_t depth=8;
    using Command=PadProgram::In;
    using Result=PadProgram::Out;
private:
    NativeJournal<PadProgram,depth+1> journal;
    std::array<Command,depth+1> commands{};
    std::array<Result,depth+1> results{};
    uint32_t first=0;
    size_t length=0;
public:
    uint64_t rebuilt=0,replayed=0;
    bool begin(uint32_t frame,const Command& seed) {
        if(journal.output() ? !journal.rewind(0) : !journal.open())return false;
        first=frame;length=0;
        if(!journal.push(seed)) {journal.close();return false;}
        return true;
    }
    bool covers(uint32_t frame) const {return frame>=first && frame-first<depth;}
    template<class Fetch> bool submitRange(uint32_t frame,size_t count,Fetch fetch) {
        if(!covers(frame) || !count || count>depth-(frame-first))return false;
        const size_t pos=frame-first;
        if(pos>length)return false;
        // Validate before changing the journal. Merge all reports received since
        // the last latch and rebuild the affected suffix only once.
        std::array<Command,depth> incoming;
        size_t start=pos+count;
        for(size_t j=0;j<count;++j){
            auto& cmd=incoming[j];
            cmd=fetch(frame+uint32_t(j));
            if(cmd.players<2 || cmd.players>4)return false;
            const size_t i=pos+j;
            if(i>=length || commands[i].received!=cmd.received ||
               commands[i].players!=cmd.players || commands[i].pads!=cmd.pads)
                start=std::min(start,i);
        }
        if(start==pos+count)return true;
        if(start<length){
            if(!journal.rewind(start+1))return false;
            ++rebuilt;
            replayed+=length-start;
        }
        length=std::max(length,pos+count);
        for(size_t j=0;j<count;++j)commands[pos+j]=incoming[j];
        for(size_t i=start;i<length;++i){
            if(!journal.push(commands[i]))return false;
            results[i]=*journal.output();
        }
        return true;
    }
    bool submit(uint32_t frame,const Command& cmd) {
        return submitRange(frame,1,[&](uint32_t){return cmd;});
    }
    const Result* get(uint32_t frame) const {
        return covers(frame) && frame-first<length ? &results[frame-first] : nullptr;
    }
    bool finish(){length=0;return journal.close();}
};
}
