#pragma once
#include <cstdint>
#include "isa/ppc_isa_context.h"
namespace VDTranslated {
// SMNE Rev 2 entry addresses. No function pointers from a packet or guest save.
struct OsReturn {
    enum Site:uint32_t {None=0,Select=0x801b4ea0,Cancel=0x801b5490,Resume=0x801b5860,
                        Suspend=0x801b5b00,Wake=0x801b5d80,Sleep=0x801b5c90,Retrace=0x801bccf0};
    Site site=None;
    int32_t interrupts=0;
    uint32_t previousCount=0;
    uint32_t sleeper=0,queue=0,retrace=0;
    int32_t outerIrq=0;
    bool waiting()const{return site==Sleep||site==Retrace;}
    using WakeCheck=bool(*)(const OsReturn&);
    using RestoreIrq=int32_t(*)(int32_t);
    bool valid(RestoreIrq irq)const{
        switch(site){
            case None:case Select:return true;
            case Cancel:case Resume:case Suspend:case Wake:return irq&&(interrupts==0||interrupts==1);
            case Sleep:case Retrace:
                return irq&&sleeper&&queue&&(interrupts==0||interrupts==1)&&
                       (site!=Retrace||(outerIrq==0||outerIrq==1));
            default:return false;
        }
    }
    void finish(CpuContext& cpu,RestoreIrq irq)const {
        if(site==Suspend||site==Resume)cpu.gpr[3]=previousCount;
        if(site!=None&&site!=Select)irq(interrupts);
        if(site==Retrace){irq(outerIrq);cpu.gpr[3]=0;}
    }
};
bool canResumeWait(const OsReturn&);
void sleepWithReturn(CpuContext*,OsReturn);
void selectWithReturn(CpuContext*,OsReturn);
}
