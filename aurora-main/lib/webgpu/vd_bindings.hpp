#pragma once
#include <algorithm>
#include <utility>
namespace aurora::webgpu {
// Keep references to the original targets, even if GX unbinds them or
// reuses the same guest address for a different texture on the next step.
// Guest-address keys remain local to the same mapping.
template<class State> class DynamicBindings {
    decltype(State::copyTextures) direct;
    decltype(State::copyTextureCache) cache;
    decltype(State::textures) slots;
    decltype(State::displayCopyTexture) display;
    decltype(State::displayCopyBindGroup) group;
    decltype(State::displayCopyWidth) width;
    decltype(State::displayCopyHeight) height;
public:
    explicit DynamicBindings(const State& state)
        :direct(state.copyTextures),cache(state.copyTextureCache),slots(state.textures),
         display(state.displayCopyTexture),group(state.displayCopyBindGroup),
         width(state.displayCopyWidth),height(state.displayCopyHeight){}
    template<class Target> static bool owns(const State& state,const Target& t){
        if(!t)return false;
        if(state.displayCopyTexture==t)return true;
        for(const auto& slot:state.textures)if(slot.ref==t)return true;
        for(const auto& pair:state.copyTextures)if(pair.second.handle==t)return true;
        for(const auto& pair:state.copyTextureCache)if(pair.second.handle==t)return true;
        return false;
    }
    // Single-use. The old bindings are released along with this snapshot.
    void restore(State& state)noexcept{
        using std::swap;
        direct.swap(state.copyTextures);cache.swap(state.copyTextureCache);
        slots.swap(state.textures);
        swap(display,state.displayCopyTexture);swap(group,state.displayCopyBindGroup);
        swap(width,state.displayCopyWidth);swap(height,state.displayCopyHeight);
        state.stateDirty=true;
    }
};
}
