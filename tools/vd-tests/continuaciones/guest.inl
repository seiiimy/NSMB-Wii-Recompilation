#include <cstdint>
#include "ppc_runtime.h"
#include "abi_bridge.h"
#include "memory.h"
#include "recomp_mod_loader.h"

#include "netplay/vd_translated.h"
extern "C" void inner(CpuContext* MKW_RESTRICT ctx)
{
    uint32_t saved_0 = 0;

    VDTranslated::Frame vd_frame(0x80006000u);
    switch (vd_frame.site()) {
    case 0: break;
    case 1u: goto vd_resume_1;
    case 2u: goto vd_resume_2;
    case 3u: goto vd_resume_3;
    default: VDTranslated::require(false);
    }
    goto loc_entry;

loc_entry:
{
    saved_0 = ctx->gpr[4];
vd_resume_1: ;
    if (vd_frame.call(1u, 0x80007000u, ctx, saved_0))
        InvokeDirectCpu<0x80007000u>(ctx);
    vd_frame.returned();
vd_resume_2: ;
    if (vd_frame.call(2u, 0x80007040u, ctx, saved_0))
        InvokeDirectCpu<0x80007040u>(ctx);
    vd_frame.returned();
    ctx->gpr[5] = (saved_0 + ctx->gpr[3]);
vd_resume_3: ;
    if (vd_frame.call(3u, 0x80007010u, ctx, saved_0))
        InvokeDirectCpu<0x80007010u>(ctx);
    vd_frame.returned();
    return;
}

}

extern "C" void func_80006000(CpuContext* MKW_RESTRICT ctx)
{
    inner(ctx);
}

// RECOMP_GUEST_ABI gpr_read=0x00000018 gpr_write=0x00000020 gpr_return=0x00000000 fpr_read=0x00000000 fpr_write=0x00000000 fpr_return=0x00000000 cr_read=0x00 cr_write=0x00 xer_read=0 xer_write=0 fence=0
// RECOMP_REGISTRATION base 0x80006000 inner preserves=true fpr_mask=0x00000000

#include <cstdint>
#include "ppc_runtime.h"
#include "abi_bridge.h"
#include "memory.h"
#include "recomp_mod_loader.h"

#include "netplay/vd_translated.h"
extern "C" void middle(CpuContext* MKW_RESTRICT ctx)
{
    VDTranslated::Frame vd_frame(0x80005800u);
    switch (vd_frame.site()) {
    case 0: break;
    case 1u: goto vd_resume_1;
    default: VDTranslated::require(false);
    }
    goto loc_entry;

loc_entry:
{
    ctx->ctr = 2147508224;
vd_resume_1: ;
    vd_frame.indirect(1u, ctx, [&]() -> uint32_t {return ctx->ctr;},
        [&](uint32_t vd_target) {InvokeIndirectJump(vd_target, ctx);});
    return;
    return;
}

}

extern "C" void func_80005800(CpuContext* MKW_RESTRICT ctx)
{
    middle(ctx);
}

// RECOMP_GUEST_ABI gpr_read=0xFFFFFFFF gpr_write=0x00000000 gpr_return=0x00000000 fpr_read=0xFFFFFFFF fpr_write=0x00000000 fpr_return=0x00000000 cr_read=0xFF cr_write=0x00 xer_read=1 xer_write=0 fence=1
// RECOMP_REGISTRATION base 0x80005800 middle preserves=true fpr_mask=0x00000000

#include <cstdint>
#include "ppc_runtime.h"
#include "abi_bridge.h"
#include "memory.h"
#include "recomp_mod_loader.h"

#include "netplay/vd_translated.h"
extern "C" void outer(CpuContext* MKW_RESTRICT ctx)
{
    uint32_t saved_0 = 0;

    VDTranslated::Frame vd_frame(0x80005000u);
    switch (vd_frame.site()) {
    case 0: break;
    case 1u: goto vd_resume_1;
    case 2u: goto vd_resume_2;
    case 3u: goto vd_resume_3;
    default: VDTranslated::require(false);
    }
    goto loc_entry;

loc_entry:
{
    saved_0 = ctx->gpr[3];
vd_resume_1: ;
    if (vd_frame.call(1u, 0x80007020u, ctx, saved_0))
        InvokeDirectCpu<0x80007020u>(ctx);
    vd_frame.returned();
    ctx->ctr = 2147506176;
vd_resume_2: ;
    vd_frame.indirect(2u, ctx, [&]() -> uint32_t {return ctx->ctr;},
        [&](uint32_t vd_target) {InvokeIndirectCpu(vd_target, ctx);}, saved_0);
    ctx->gpr[6] = (saved_0 + ctx->gpr[5]);
vd_resume_3: ;
    if (vd_frame.call(3u, 0x80007030u, ctx, saved_0))
        InvokeDirectCpu<0x80007030u>(ctx);
    vd_frame.returned();
    return;
}

}

extern "C" void func_80005000(CpuContext* MKW_RESTRICT ctx)
{
    outer(ctx);
}

// RECOMP_GUEST_ABI gpr_read=0xFFFFFFFF gpr_write=0xFFFFFFFF gpr_return=0x00000018 fpr_read=0xFFFFFFFF fpr_write=0xFFFFFFFF fpr_return=0x00000002 cr_read=0xFF cr_write=0xFF xer_read=1 xer_write=1 fence=1
// RECOMP_REGISTRATION base 0x80005000 outer preserves=true fpr_mask=0x00000000
