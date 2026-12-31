#include "vd_surface.hpp"
#include "vd_bindings.hpp"
#include <array>
#include <map>
struct Slots {
    using Handle=std::shared_ptr<wgpu::Texture>;
    struct Copy {Handle handle;};
    struct Tex {Handle ref;};
    std::map<unsigned,Copy> copyTextures,copyTextureCache;
    std::array<Tex,8> textures{};
    Handle displayCopyTexture;
    wgpu::BindGroup displayCopyBindGroup;
    unsigned displayCopyWidth=0,displayCopyHeight=0;
    bool stateDirty=false;
};
#include "vd_surface.hpp"
#include <iostream>
#include <vector>
#include <cstring>
#include <cassert>
using namespace wgpu;
int main(){
    constexpr unsigned w=1280,h=720,bytes=w*h*4;
    InstanceFeatureName timed=InstanceFeatureName::TimedWaitAny;
    InstanceDescriptor info{.requiredFeatureCount=1,.requiredFeatures=&timed};
    auto instance=CreateInstance(&info);
    if(!instance)return 2;
    Adapter adapter;
    RequestAdapterOptions options{};
    options.powerPreference=PowerPreference::LowPower;
    options.backendType=BackendType::D3D12;
    auto got=instance.RequestAdapter(&options,CallbackMode::WaitAnyOnly,
        [&](RequestAdapterStatus status,Adapter a,StringView msg){
            if(status==RequestAdapterStatus::Success)adapter=std::move(a);
            else std::cerr<<std::string_view(msg)<<"\n";
        });
    if(instance.WaitAny(got,5000000000)!=WaitStatus::Success||!adapter)return 3;
    Device dev;
    auto ready=adapter.RequestDevice(nullptr,CallbackMode::WaitAnyOnly,
        [&](RequestDeviceStatus status,Device d,StringView msg){
            if(status==RequestDeviceStatus::Success)dev=std::move(d);
            else std::cerr<<std::string_view(msg)<<"\n";
        });
    if(instance.WaitAny(ready,5000000000)!=WaitStatus::Success||!dev)return 4;
    auto make=[&](TextureFormat format,unsigned width=w){
        TextureDescriptor desc{.usage=TextureUsage::RenderAttachment|TextureUsage::CopySrc|TextureUsage::CopyDst,
            .dimension=TextureDimension::e2D,.size={width,h,1},.format=format};
        return dev.CreateTexture(&desc);
    };
    auto c=make(TextureFormat::BGRA8Unorm);
    auto z=make(TextureFormat::Depth32Float);
    auto extra=make(TextureFormat::RGBA8Unorm);
    BufferDescriptor bd{.usage=BufferUsage::CopyDst|BufferUsage::MapRead,.size=3*bytes};
    auto buffer=dev.CreateBuffer(&bd);
    auto clear=[&](double r,float depth){
        RenderPassColorAttachment ca{.view=c.CreateView(),.loadOp=LoadOp::Clear,.storeOp=StoreOp::Store,.clearValue={r,0.5,0.0,1.0}};
        RenderPassDepthStencilAttachment da{.view=z.CreateView(),.depthLoadOp=LoadOp::Clear,.depthStoreOp=StoreOp::Store,.depthClearValue=depth};
        RenderPassDescriptor pass{.colorAttachmentCount=1,.colorAttachments=&ca,.depthStencilAttachment=&da};
        auto e=dev.CreateCommandEncoder();auto p=e.BeginRenderPass(&pass);p.End();
        ca.view=extra.CreateView();ca.clearValue={0.0,r,1.0,1.0};
        pass.depthStencilAttachment=nullptr;
        auto second=e.BeginRenderPass(&pass);second.End();
        auto cmd=e.Finish();
        dev.GetQueue().Submit(1,&cmd);
    };
    auto read=[&]{
        auto e=dev.CreateCommandEncoder();
        Extent3D dims{w,h,1};
        TexelCopyTextureInfo color{.texture=c},depth{.texture=z,.aspect=TextureAspect::DepthOnly};
        TexelCopyBufferInfo target{.layout={.offset=0,.bytesPerRow=4*w,.rowsPerImage=h},.buffer=buffer};
        e.CopyTextureToBuffer(&color,&target,&dims);
        target.layout.offset=bytes;e.CopyTextureToBuffer(&depth,&target,&dims);
        TexelCopyTextureInfo aux{.texture=extra};
        target.layout.offset=2*bytes;e.CopyTextureToBuffer(&aux,&target,&dims);
        auto cb=e.Finish();dev.GetQueue().Submit(1,&cb);
        bool success=false;
        auto mapped=buffer.MapAsync(MapMode::Read,0,3*bytes,CallbackMode::WaitAnyOnly,
            [&](MapAsyncStatus s,StringView msg){success=s==MapAsyncStatus::Success;if(!success)std::cerr<<std::string_view(msg)<<"\n";});
        assert(instance.WaitAny(mapped,5000000000)==WaitStatus::Success&&success);
        auto* p=static_cast<const uint8_t*>(buffer.GetConstMappedRange(0,3*bytes));
        std::vector<uint8_t> out(p,p+3*bytes);buffer.Unmap();return out;
    };
    clear(1.0,0.25f);auto first=read();
    using aurora::webgpu::SurfaceBackup;
    assert(!SurfaceBackup::save(dev,c,z,std::vector<Texture>(10,extra)));
    auto saved=SurfaceBackup::save(dev,c,z,{extra});assert(saved);
    using Binding=aurora::webgpu::DynamicBindings<Slots>;
    Slots live;
    live.copyTextures[9].handle=std::make_shared<Texture>(extra);
    live.copyTextureCache[5]=live.copyTextures[9];
    live.textures[3].ref=live.copyTextures[9].handle;
    live.displayCopyTexture=live.textures[3].ref;
    live.displayCopyWidth=w;live.displayCopyHeight=h;
    Binding original(live);
    std::weak_ptr<Texture> old=live.displayCopyTexture;
    clear(0.0,0.75f);auto changed=read();
    assert(std::memcmp(first.data(),changed.data(),bytes)!=0);
    assert(std::memcmp(first.data()+bytes,changed.data()+bytes,bytes)!=0);
    assert(std::memcmp(first.data()+2*bytes,changed.data()+2*bytes,bytes)!=0);
    live={};extra={};
    assert(!old.expired());
    live.copyTextures[9].handle=std::make_shared<Texture>(make(TextureFormat::RGBA8Unorm));
    live.copyTextures[10]=live.copyTextures[9];
    assert(Binding::owns(live,live.copyTextures[9].handle));
    assert(!Binding::owns(live,old.lock()));
    original.restore(live);
    assert(live.copyTextures.count(10)==0&&live.copyTextures.at(9).handle==old.lock());
    assert(live.displayCopyTexture==old.lock()&&live.copyTextureCache.at(5).handle==old.lock());
    assert(live.textures[3].ref==old.lock()&&live.displayCopyWidth==w&&live.displayCopyHeight==h&&live.stateDirty);
    extra=*live.displayCopyTexture;
    std::cout<<"OK retained and reattached released target, same-address replacement and extra slot discarded\n";
    auto resized=make(TextureFormat::BGRA8Unorm,w/2);
    assert(!saved->restore(dev,resized,z)&&!SurfaceBackup::save(dev,resized,z));
    assert(saved->restore(dev,c,z)&&!saved->restore(dev,c,z));
    auto result=read();assert(first==result);
    std::cout<<"OK WebGPU 1280x720 BGRA8 + Depth32Float + RGBA8: "<<result.size()<<" bytes restored, resize and reuse rejected\n";
}