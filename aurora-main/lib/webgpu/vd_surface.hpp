#pragma once
#include <webgpu/webgpu_cpp.h>
#include <cstdint>
#include <memory>
#include <vector>
#include <cstdlib>
namespace aurora::webgpu {
// A local, single-use backup of two complete, non-multisampled attachments.
// Every copy is ordered on the device queue. Nothing is sent to another peer.
inline bool surfaceDiagnostics(){
    static const bool enabled=std::getenv("NSMBW_VD_TEST_HISTORY")!=nullptr;
    return enabled;
}
class SurfaceBackup {
    struct Extra {wgpu::Texture source,backup;};
    std::vector<Extra> extra;
    using Submit=void(*)(const wgpu::CommandBuffer&);
    Submit submit=nullptr;
    void send(const wgpu::CommandBuffer& cmd)const {
        if(submit)submit(cmd);else device.GetQueue().Submit(1,&cmd);
    }
    wgpu::Device device;
    wgpu::Texture color,depth,savedColor,savedDepth;
    wgpu::Extent3D size{};
    wgpu::CommandBuffer restoreCommands;
    bool consumed=false;

    static bool supported(const wgpu::Texture& t){
        if(!t || t.GetSampleCount()!=1 || t.GetDimension()!=wgpu::TextureDimension::e2D ||
           t.GetDepthOrArrayLayers()!=1 || t.GetMipLevelCount()!=1)return false;
        return (t.GetUsage()&wgpu::TextureUsage::CopySrc) && (t.GetUsage()&wgpu::TextureUsage::CopyDst);
    }
    wgpu::Texture allocate(wgpu::TextureFormat fmt,wgpu::Extent3D dims)const {
        const wgpu::TextureDescriptor desc{
            .label="VD frame backup",
            .usage=wgpu::TextureUsage::CopySrc|wgpu::TextureUsage::CopyDst,
            .dimension=wgpu::TextureDimension::e2D,.size=dims,.format=fmt,
            .mipLevelCount=1,.sampleCount=1};
        return device.CreateTexture(&desc);
    }
    wgpu::CommandBuffer encode(bool reverse)const {
        auto encoder=device.CreateCommandEncoder();
        if(!encoder)return {};
        auto copy=[&](const wgpu::Texture& live,const wgpu::Texture& backup){
            const wgpu::TexelCopyTextureInfo from{.texture=reverse?backup:live};
            const wgpu::TexelCopyTextureInfo to{.texture=reverse?live:backup};
            const wgpu::Extent3D dims{live.GetWidth(),live.GetHeight(),1};
            encoder.CopyTextureToTexture(&from,&to,&dims);
        };
        copy(color,savedColor);copy(depth,savedDepth);
        for(const auto& t:extra)copy(t.source,t.backup);
        return encoder.Finish();
    }
    SurfaceBackup()=default;
public:
    SurfaceBackup(const SurfaceBackup&)=delete;
    static std::shared_ptr<SurfaceBackup> save(const wgpu::Device& dev,const wgpu::Texture& c,const wgpu::Texture& z,
        const std::vector<wgpu::Texture>& targets={},Submit submit=nullptr){
        if(!dev || !supported(c)||!supported(z)||z.GetFormat()!=wgpu::TextureFormat::Depth32Float ||
           c.GetWidth()!=z.GetWidth()||c.GetHeight()!=z.GetHeight())return {};
        switch(c.GetFormat()){
            case wgpu::TextureFormat::RGBA8Unorm:case wgpu::TextureFormat::BGRA8Unorm:
            case wgpu::TextureFormat::RGBA8UnormSrgb:case wgpu::TextureFormat::BGRA8UnormSrgb:break;
            default:return {};
        }
        if(uint64_t(c.GetWidth())*c.GetHeight()>2048ull*2048)return {};
        std::shared_ptr<SurfaceBackup> s(new SurfaceBackup);
        s->device=dev;s->color=c;s->depth=z;
        s->size={c.GetWidth(),c.GetHeight(),1};
        uint64_t cost=uint64_t(c.GetWidth())*c.GetHeight()*8;
        if(targets.size()>256)return {};
        for(const auto& t:targets){
            if(!supported(t))return {};
            switch(t.GetFormat()){
                case wgpu::TextureFormat::R8Unorm:case wgpu::TextureFormat::RG8Unorm:
                case wgpu::TextureFormat::R16Sint:case wgpu::TextureFormat::R32Float:
                case wgpu::TextureFormat::RGBA8Unorm:case wgpu::TextureFormat::BGRA8Unorm:
                case wgpu::TextureFormat::RGBA8UnormSrgb:case wgpu::TextureFormat::BGRA8UnormSrgb:break;
                default:return {};
            }
            cost+=uint64_t(t.GetWidth())*t.GetHeight()*4;
            if(cost>(32u<<20))return {};
        }
        s->submit=submit;
        for(const auto& t:targets){
            auto backup=s->allocate(t.GetFormat(),{t.GetWidth(),t.GetHeight(),1});
            if(!backup)return {};
            s->extra.push_back({t,std::move(backup)});
        }
        s->savedColor=s->allocate(c.GetFormat(),s->size);s->savedDepth=s->allocate(z.GetFormat(),s->size);
        if(!s->savedColor||!s->savedDepth)return {};
        auto commands=s->encode(false);
        s->restoreCommands=s->encode(true);
        if(!commands||!s->restoreCommands)return {};
        s->send(commands);
        return s;
    }
    bool valid(const wgpu::Device& dev,const wgpu::Texture& c,const wgpu::Texture& z)const noexcept{
        return !consumed && device.Get()==dev.Get() && color.Get()==c.Get() && depth.Get()==z.Get();
    }
    bool restore(const wgpu::Device& dev,const wgpu::Texture& c,const wgpu::Texture& z)noexcept{
        if(!valid(dev,c,z))return false;
        consumed=true;
        send(restoreCommands);
        return true;
    }
};
}
