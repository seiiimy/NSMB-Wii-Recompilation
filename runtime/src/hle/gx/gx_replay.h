#pragma once
#include "gx_internal.h"
#include "netplay/vd_boundary.h"
namespace VDReplay {
// CPU-side mirrors only. Refuse a partial draw or frame with queued work.
// Never restore ownership of a renderer object or a mapped GPU buffer.
inline bool gxQuiet() noexcept {
    return !g_hleGxState.inBegin && !g_hleGxState.auroraBeginCalled &&
           !g_hleGxState.rawBegin && !g_auroraFrameHadWork.load() &&
           g_hleGxState.fifoByteCount<=g_hleGxState.fifoBytes.size() &&
           g_hleGxState.fifoReadOffset<=g_hleGxState.fifoBytes.size()-g_hleGxState.fifoByteCount;
}
template<class Snapshot> inline void captureGxMirrors(Snapshot& b,void (*invalidate)() noexcept){
    if(!gxQuiet() || !invalidate){b.reject();return;}
    const bool active=g_auroraFrameActive.load();
    auto saved=std::make_shared<HleGxState>(g_hleGxState);
    b.add([active]{return active==g_auroraFrameActive.load() && gxQuiet();},
          [saved,invalidate]() noexcept {
              static_assert(std::is_nothrow_move_assignable_v<HleGxState>);
              g_hleGxState=std::move(*saved);
              g_hleGxState.InvalidateVtxLayoutHash();
              invalidate();
          });
    b.remember(g_dlRecordState);
    b.remember(g_texCopyState);
    b.remember(g_boundTexMaps);
    b.remember(g_alphaCompareValid);
    b.remember(g_gxFrameCount);
    b.remember(g_scissorLeft);b.remember(g_scissorTop);
    b.remember(g_scissorWidth);b.remember(g_scissorHeight);
    for(auto& v:g_viewportState)b.remember(v);
    for(auto& v:g_projectionVector)b.remember(v);
}
}
