#include "netplay/vd_tasks.h"
#include <functional>
using DeviceSet=VDTranslated::Tasks::Devices;
extern int runTimeline();
std::function<void(DeviceSet&)> onCapture;
std::function<void(unsigned,unsigned)> onDraw;
void captureTestGpu(DeviceSet& d){onCapture(d);}
void drawTestGpu(unsigned n,unsigned input){onDraw(n,input);}
#include "vd_surface.hpp"
#include <iostream>
#include <vector>
#include <cstring>
#include <cassert>
using namespace wgpu;
int main(){
    constexpr unsigned w=320,h=180,bytes=w*h*4;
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
    using aurora::webgpu::SurfaceBackup;
    unsigned captures=0,draws=0,restores=0,compared=0;
    std::vector<std::vector<uint8_t>> reference(12);
    std::shared_ptr<SurfaceBackup> predicted;
    onCapture=[&](DeviceSet& d){
        auto saved=SurfaceBackup::save(dev,c,z,{extra});
        assert(saved);++captures;
        d.add([&,saved]{return saved->valid(dev,c,z);},[&,saved]()noexcept{
            assert(saved->restore(dev,c,z));++restores;
        });
    };
    onDraw=[&](unsigned n,unsigned input){
        if(draws==24){
            assert(n==3&&restores==1&&read()==reference.at(2));
        }
        clear((n+input)/32.0,(n+input+1)/32.0f);
        if(draws==11){
            predicted=SurfaceBackup::save(dev,c,z,{extra});assert(predicted);
        }
        if(draws>=12&&draws<24){
            reference.at(n)=read();
            if(draws==23){
                assert(predicted->restore(dev,c,z));
                assert(read()!=reference.at(11));
            }
        }else if(draws>=24){
            assert(read()==reference.at(n));++compared;
        }
        ++draws;
    };
    clear(0.0,1.0f);
    int status=runTimeline();
    assert(!status&&draws==33&&restores==1&&compared==9);
    std::cout<<"OK GPU late input: pre-step 3 restored, all 9 corrected frames equal independent reference, 3 surfaces 320x180, "<<captures<<" captures\n";
    onCapture={};onDraw={};
    return status;
}
