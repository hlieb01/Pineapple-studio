#include "webgpu_renderer.h"
#include "gpu_preview.h"
#include "paint.h"
#include "textures/image.h"
#include "shader_resources.h"
#include "shaders/source.h"
#include "textio.h"
#include "resource.h"
#include <wincodec.h>
#include <imgui.h>
#include <imgui_impl_wgpu.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <sstream>
#include <utility>

namespace {
WGPUStringView Str(const char* s) { return {s,WGPU_STRLEN}; }
std::string Message(WGPUStringView s) {
    if(!s.data) return {};
    return s.length==WGPU_STRLEN ? std::string(s.data) : std::string(s.data,s.length);
}
template<class T> struct Request {
    T handle=nullptr;
    bool done=false;
    std::string error;
};
using AdapterRequest=Request<WGPUAdapter>;
using DeviceRequest=Request<WGPUDevice>;
void AdapterReady(WGPURequestAdapterStatus status,WGPUAdapter adapter,WGPUStringView msg,void* data,void*) {
    auto* r=(AdapterRequest*)data;
    if(status==WGPURequestAdapterStatus_Success) r->handle=adapter;
    else r->error=Message(msg);
    r->done=true;
}
void DeviceReady(WGPURequestDeviceStatus status,WGPUDevice device,WGPUStringView msg,void* data,void*) {
    auto* r=(DeviceRequest*)data;
    if(status==WGPURequestDeviceStatus_Success) r->handle=device;
    else r->error=Message(msg);
    r->done=true;
}
struct ScopeResult { bool done=false,ok=false; std::string error; };
void ScopeReady(WGPUPopErrorScopeStatus status,WGPUErrorType type,WGPUStringView msg,void* data,void*) {
    auto* r=(ScopeResult*)data;
    r->ok=status==WGPUPopErrorScopeStatus_Success && type==WGPUErrorType_NoError;
    r->error=Message(msg); r->done=true;
}
std::string SolidShader(double r,double g,double b) {
    std::ostringstream s;
    s << "@vertex fn vs_main(@location(0) p: vec3<f32>) -> @builtin(position) vec4<f32> { return vec4<f32>(p,1.0); }\n"
      << "@fragment fn fs_main() -> @location(0) vec4<f32> { return vec4<f32>(" << r << "," << g << "," << b << ",1.0); }\n";
    return s.str();
}
const char* ImageShader() {
    return R"WGSL(
struct Vertex { @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32> };
@vertex fn vs_main(@location(0) p: vec3<f32>, @location(2) uv: vec2<f32>) -> Vertex {
    var v: Vertex; v.pos=vec4<f32>(p,1.0); v.uv=uv; return v;
}
@group(0) @binding(0) var image: texture_2d<f32>;
@group(0) @binding(1) var imageSampler: sampler;
@fragment fn fs_main(v: Vertex) -> @location(0) vec4<f32> { return textureSample(image,imageSampler,v.uv); }
)WGSL";
}
Vec3 World(const SceneObject& o,Vec3 v) {
    return SceneTransform(o,v);
}
}

struct EditorWebGpuRenderer::Impl {
    WGPUInstance instance=nullptr;
    WGPUSurface surface=nullptr;
    WGPUAdapter adapter=nullptr;
    WGPUDevice device=nullptr;
    WGPUQueue queue=nullptr;
    WGPUTexture depth=nullptr;
    WGPUTextureView depthView=nullptr;
    WGPUTexture avatar=nullptr;
    WGPUTextureView avatarView=nullptr;
    WGPUBuffer buffer=nullptr;
    WGPUSampler imageSampler=nullptr;
    struct ImageBinding {
        std::filesystem::file_time_type modified;
        WGPUTexture texture=nullptr;
        WGPUTextureView view=nullptr;
        WGPUBindGroup group=nullptr;
        void Release() {
            if(group) wgpuBindGroupRelease(group);
            if(view) wgpuTextureViewRelease(view);
            if(texture) wgpuTextureRelease(texture);
            group=nullptr; view=nullptr; texture=nullptr;
        }
    };
    std::map<std::filesystem::path,ImageBinding> images;
    size_t capacity=0;
    unsigned width=0,height=0;
    WGPUTextureFormat format=WGPUTextureFormat_Undefined;
    std::filesystem::path root;
    std::map<std::pair<bool,std::string>,WGPURenderPipeline> pipelines;
    std::map<std::pair<bool,std::string>,std::string> errors;
    std::map<WGPURenderPipeline,ShaderUniform> uniforms;
    std::string lastError;
    ~Impl() {
        for(auto& u:uniforms) u.second.Release();
        for(auto& image:images) image.second.Release();
        if(imageSampler) wgpuSamplerRelease(imageSampler);
        for(auto& p:pipelines) if(p.second) wgpuRenderPipelineRelease(p.second);
        if(buffer) wgpuBufferRelease(buffer);
        if(avatarView) wgpuTextureViewRelease(avatarView);
        if(avatar) wgpuTextureRelease(avatar);
        if(depthView) wgpuTextureViewRelease(depthView);
        if(depth) wgpuTextureRelease(depth);
        if(surface) { wgpuSurfaceUnconfigure(surface); wgpuSurfaceRelease(surface); }
        if(queue) wgpuQueueRelease(queue);
        if(device) wgpuDeviceRelease(device);
        if(adapter) wgpuAdapterRelease(adapter);
        if(instance) wgpuInstanceRelease(instance);
    }
    void LoadAvatar() {
        HRSRC res=FindResourceW(nullptr,MAKEINTRESOURCEW(IDR_APP_AVATAR),RT_RCDATA);
        if(!res) return;
        auto bytes=(BYTE*)LockResource(LoadResource(nullptr,res));
        DWORD size=SizeofResource(nullptr,res);
        if(!bytes || !size) return;
        IWICImagingFactory* factory=nullptr; IWICStream* stream=nullptr;
        IWICBitmapDecoder* decoder=nullptr; IWICBitmapFrameDecode* frame=nullptr;
        IWICFormatConverter* converter=nullptr;
        if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) &&
           SUCCEEDED(factory->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromMemory(bytes,size)) &&
           SUCCEEDED(factory->CreateDecoderFromStream(stream,nullptr,WICDecodeMetadataCacheOnLoad,&decoder)) &&
           SUCCEEDED(decoder->GetFrame(0,&frame)) && SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
           SUCCEEDED(converter->Initialize(frame,GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))) {
            UINT w=0,h=0;
            if(SUCCEEDED(converter->GetSize(&w,&h)) && w && h && w<=4096 && h<=4096) {
                std::vector<BYTE> pixels((size_t)w*h*4);
                if(SUCCEEDED(converter->CopyPixels(nullptr,w*4,(UINT)pixels.size(),pixels.data()))) {
                    WGPUTextureDescriptor td=WGPU_TEXTURE_DESCRIPTOR_INIT;
                    td.size={w,h,1}; td.format=WGPUTextureFormat_RGBA8Unorm;
                    td.usage=WGPUTextureUsage_TextureBinding|WGPUTextureUsage_CopyDst;
                    avatar=wgpuDeviceCreateTexture(device,&td);
                    if(avatar) {
                        WGPUTexelCopyTextureInfo dst=WGPU_TEXEL_COPY_TEXTURE_INFO_INIT; dst.texture=avatar;
                        WGPUTexelCopyBufferLayout layout=WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
                        layout.bytesPerRow=w*4; layout.rowsPerImage=h;
                        WGPUExtent3D extent={w,h,1};
                        wgpuQueueWriteTexture(queue,&dst,pixels.data(),pixels.size(),&layout,&extent);
                        avatarView=wgpuTextureCreateView(avatar,nullptr);
                    }
                }
            }
        }
        if(converter) converter->Release();
        if(frame) frame->Release();
        if(decoder) decoder->Release();
        if(stream) stream->Release();
        if(factory) factory->Release();
    }
    // AllowProcessEvents callbacks execute on this thread while we pump the instance.
    template<class T> void Wait(T& r) {
        while(!r.done) { wgpuInstanceProcessEvents(instance); if(!r.done) Sleep(1); }
    }
    void Resize(unsigned w,unsigned h) {
        if(!surface || !device || !w || !h || (w==width && h==height)) return;
        width=w; height=h;
        if(depthView) { wgpuTextureViewRelease(depthView); depthView=nullptr; }
        if(depth) { wgpuTextureRelease(depth); depth=nullptr; }
        WGPUSurfaceConfiguration cfg=WGPU_SURFACE_CONFIGURATION_INIT;
        cfg.device=device; cfg.format=format; cfg.usage=WGPUTextureUsage_RenderAttachment;
        cfg.width=w; cfg.height=h; cfg.presentMode=WGPUPresentMode_Fifo;
        wgpuSurfaceConfigure(surface,&cfg);
        WGPUTextureDescriptor td=WGPU_TEXTURE_DESCRIPTOR_INIT;
        td.size={w,h,1}; td.format=WGPUTextureFormat_Depth24Plus; td.usage=WGPUTextureUsage_RenderAttachment;
        depth=wgpuDeviceCreateTexture(device,&td);
        if(depth) depthView=wgpuTextureCreateView(depth,nullptr);
    }
    WGPURenderPipeline Pipeline(bool lines,const std::string& code,bool textured=false) {
        auto key=std::make_pair(lines,code);
        auto found=pipelines.find(key);
        if(found!=pipelines.end()) return found->second;
        if(errors.count(key)) { lastError=errors[key]; return nullptr; }
        if(!SupportedShaderResources(code,textured,lastError)) { errors[key]=lastError; return nullptr; }
        bool fullscreen=FullscreenShader(code), needsUniform=!textured && UniformShader(code);
        wgpuDevicePushErrorScope(device,WGPUErrorFilter_Validation);
        WGPUShaderSourceWGSL wgsl=WGPU_SHADER_SOURCE_WGSL_INIT;
        wgsl.code={code.c_str(),code.size()};
        WGPUShaderModuleDescriptor sm=WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
        sm.nextInChain=&wgsl.chain;
        WGPUShaderModule module=wgpuDeviceCreateShaderModule(device,&sm);
        WGPURenderPipeline pipeline=nullptr;
        ShaderUniform uniform;
        if(module) {
            WGPUVertexAttribute attrs[3]={WGPU_VERTEX_ATTRIBUTE_INIT,WGPU_VERTEX_ATTRIBUTE_INIT,WGPU_VERTEX_ATTRIBUTE_INIT};
            attrs[0].format=WGPUVertexFormat_Float32x3; attrs[0].shaderLocation=0; attrs[0].offset=0;
            attrs[1].format=WGPUVertexFormat_Float32x3; attrs[1].shaderLocation=1; attrs[1].offset=3*sizeof(float);
            attrs[2].format=WGPUVertexFormat_Float32x2; attrs[2].shaderLocation=2; attrs[2].offset=6*sizeof(float);
            WGPUVertexBufferLayout layout=WGPU_VERTEX_BUFFER_LAYOUT_INIT;
            layout.arrayStride=8*sizeof(float); layout.stepMode=WGPUVertexStepMode_Vertex;
            layout.attributeCount=3; layout.attributes=attrs;
            WGPUColorTargetState color=WGPU_COLOR_TARGET_STATE_INIT; color.format=format;
            WGPUFragmentState fragment=WGPU_FRAGMENT_STATE_INIT;
            fragment.module=module; fragment.entryPoint=Str("fs_main"); fragment.targetCount=1; fragment.targets=&color;
            WGPUDepthStencilState ds=WGPU_DEPTH_STENCIL_STATE_INIT;
            ds.format=WGPUTextureFormat_Depth24Plus;
            ds.depthWriteEnabled=lines?WGPUOptionalBool_False:WGPUOptionalBool_True;
            ds.depthCompare=lines?WGPUCompareFunction_Always:WGPUCompareFunction_LessEqual;
            WGPURenderPipelineDescriptor pd=WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
            pd.vertex.module=module; pd.vertex.entryPoint=Str("vs_main");
            pd.vertex.bufferCount=fullscreen?0:1; pd.vertex.buffers=fullscreen?nullptr:&layout;
            pd.primitive.topology=lines?WGPUPrimitiveTopology_LineList:WGPUPrimitiveTopology_TriangleList;
            pd.primitive.cullMode=WGPUCullMode_None; pd.depthStencil=&ds; pd.fragment=&fragment;
            pipeline=wgpuDeviceCreateRenderPipeline(device,&pd);
            if(pipeline && needsUniform) uniform.Create(device,pipeline,fullscreen);
            wgpuShaderModuleRelease(module);
        }
        ScopeResult result;
        WGPUPopErrorScopeCallbackInfo cb=WGPU_POP_ERROR_SCOPE_CALLBACK_INFO_INIT;
        cb.mode=WGPUCallbackMode_AllowProcessEvents; cb.callback=ScopeReady; cb.userdata1=&result;
        wgpuDevicePopErrorScope(device,cb); Wait(result);
        if(!result.ok || !pipeline) {
            uniform.Release();
            if(pipeline) wgpuRenderPipelineRelease(pipeline);
            lastError=result.error.empty()?"Cannot create shader pipeline":result.error;
            errors.emplace(std::move(key),lastError); return nullptr;
        }
        if(needsUniform) {
            if(!uniform.group) { uniform.Release(); wgpuRenderPipelineRelease(pipeline); lastError="Cannot bind shader uniform"; errors[key]=lastError; return nullptr; }
            uniforms.emplace(pipeline,uniform);
        }
        pipelines.emplace(std::move(key),pipeline); return pipeline;
    }
    WGPUBindGroup UniformGroup(WGPURenderPipeline pipeline,float w,float h,const std::array<float,16>& matrix) {
        auto it=uniforms.find(pipeline); if(it==uniforms.end()) return nullptr;
        it->second.Update(queue,w,h,ShaderTime(),matrix); return it->second.group;
    }
    WGPUBindGroup ImageGroup(const std::filesystem::path& file,WGPURenderPipeline pipeline) {
        std::error_code ec;
        auto modified=std::filesystem::last_write_time(file,ec);
        if(ec) return nullptr;
        auto found=images.find(file);
        if(found!=images.end() && found->second.modified==modified) return found->second.group;
        PaintImage bitmap;
        if(!ReadTexture(file,bitmap.width,bitmap.height,bitmap.pixels)) return nullptr;
        if(found!=images.end()) { found->second.Release(); images.erase(found); }
        ImageBinding image{}; image.modified=modified;
        std::vector<uint32_t> pixels=bitmap.pixels;
        for(auto& p:pixels) p|=0xff000000u;
        WGPUTextureDescriptor td=WGPU_TEXTURE_DESCRIPTOR_INIT;
        td.size={(uint32_t)bitmap.width,(uint32_t)bitmap.height,1};
        td.format=WGPUTextureFormat_BGRA8Unorm; td.usage=WGPUTextureUsage_TextureBinding|WGPUTextureUsage_CopyDst;
        image.texture=wgpuDeviceCreateTexture(device,&td);
        if(image.texture) {
            WGPUTexelCopyTextureInfo dst=WGPU_TEXEL_COPY_TEXTURE_INFO_INIT; dst.texture=image.texture;
            WGPUTexelCopyBufferLayout layout=WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
            layout.bytesPerRow=bitmap.width*4; layout.rowsPerImage=bitmap.height;
            wgpuQueueWriteTexture(queue,&dst,pixels.data(),pixels.size()*4,&layout,&td.size);
            image.view=wgpuTextureCreateView(image.texture,nullptr);
        }
        if(!imageSampler) {
            WGPUSamplerDescriptor sd=WGPU_SAMPLER_DESCRIPTOR_INIT;
            sd.magFilter=WGPUFilterMode_Nearest; sd.minFilter=WGPUFilterMode_Nearest;
            imageSampler=wgpuDeviceCreateSampler(device,&sd);
        }
        if(image.view && imageSampler) {
            WGPUBindGroupLayout layout=wgpuRenderPipelineGetBindGroupLayout(pipeline,0);
            WGPUBindGroupEntry entries[2]={WGPU_BIND_GROUP_ENTRY_INIT,WGPU_BIND_GROUP_ENTRY_INIT};
            entries[0].binding=0; entries[0].textureView=image.view;
            entries[1].binding=1; entries[1].sampler=imageSampler;
            WGPUBindGroupDescriptor gd=WGPU_BIND_GROUP_DESCRIPTOR_INIT;
            gd.layout=layout; gd.entryCount=2; gd.entries=entries;
            image.group=wgpuDeviceCreateBindGroup(device,&gd); wgpuBindGroupLayoutRelease(layout);
        }
        if(!image.group) { image.Release(); return nullptr; }
        return images.emplace(file,image).first->second.group;
    }
};

EditorWebGpuRenderer::EditorWebGpuRenderer():impl(std::make_unique<Impl>()) {}
EditorWebGpuRenderer::~EditorWebGpuRenderer()=default;
WGPUDevice EditorWebGpuRenderer::Device() const { return impl->device; }
WGPUTextureFormat EditorWebGpuRenderer::Format() const { return impl->format; }
WGPUTextureView EditorWebGpuRenderer::Avatar() const { return impl->avatarView; }
bool EditorWebGpuRenderer::Open(HWND window,const std::filesystem::path& root,std::string& error) {
    auto& r=*impl; r.root=root;
    r.instance=wgpuCreateInstance(nullptr);
    if(!r.instance) { error="Cannot create WebGPU instance"; return false; }
    WGPUSurfaceSourceWindowsHWND source=WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
    source.hinstance=GetModuleHandleW(nullptr); source.hwnd=window;
    WGPUSurfaceDescriptor sd=WGPU_SURFACE_DESCRIPTOR_INIT; sd.nextInChain=&source.chain;
    r.surface=wgpuInstanceCreateSurface(r.instance,&sd);
    if(!r.surface) { error="Cannot create WebGPU surface"; return false; }
    WGPURequestAdapterOptions options=WGPU_REQUEST_ADAPTER_OPTIONS_INIT; options.compatibleSurface=r.surface;
    AdapterRequest ar;
    WGPURequestAdapterCallbackInfo ac=WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    ac.mode=WGPUCallbackMode_AllowProcessEvents; ac.callback=AdapterReady; ac.userdata1=&ar;
    wgpuInstanceRequestAdapter(r.instance,&options,ac); r.Wait(ar); r.adapter=ar.handle;
    if(!r.adapter) { error=ar.error.empty()?"No WebGPU adapter":ar.error; return false; }
    DeviceRequest dr;
    WGPURequestDeviceCallbackInfo dc=WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dc.mode=WGPUCallbackMode_AllowProcessEvents; dc.callback=DeviceReady; dc.userdata1=&dr;
    wgpuAdapterRequestDevice(r.adapter,nullptr,dc); r.Wait(dr); r.device=dr.handle;
    if(!r.device) { error=dr.error.empty()?"Cannot create WebGPU device":dr.error; return false; }
    r.queue=wgpuDeviceGetQueue(r.device);
    r.LoadAvatar();
    WGPUSurfaceCapabilities caps=WGPU_SURFACE_CAPABILITIES_INIT;
    if(wgpuSurfaceGetCapabilities(r.surface,r.adapter,&caps)!=WGPUStatus_Success || !caps.formatCount) {
        wgpuSurfaceCapabilitiesFreeMembers(caps); error="No surface formats"; return false;
    }
    r.format=caps.formats[0];
    for(size_t i=0;i<caps.formatCount;++i)
        if(caps.formats[i]==WGPUTextureFormat_BGRA8Unorm || caps.formats[i]==WGPUTextureFormat_RGBA8Unorm) { r.format=caps.formats[i]; break; }
    wgpuSurfaceCapabilitiesFreeMembers(caps);
    RECT rect{}; GetClientRect(window,&rect);
    r.Resize(std::max(1L,rect.right),std::max(1L,rect.bottom));
    return r.depthView!=nullptr;
}
void EditorWebGpuRenderer::Resize(unsigned w,unsigned h) { impl->Resize(w,h); }
const std::string& EditorWebGpuRenderer::Error() const { return impl->lastError; }

void EditorWebGpuRenderer::Render(const EditorViewport& vp,const EditorCamera& cam,
    const std::vector<SceneObject>& objects,int selected,const std::string& preview,ImDrawData* ui) {
    auto& r=*impl;
    if(!r.device || !r.depthView || !r.width || !r.height) return;
    wgpuInstanceProcessEvents(r.instance);
    if(r.pipelines.size()+r.errors.size()>64) {
        for(auto& u:r.uniforms) u.second.Release(); r.uniforms.clear();
        for(auto& image:r.images) image.second.Release();
        r.images.clear();
        for(auto& p:r.pipelines) wgpuRenderPipelineRelease(p.second);
        r.pipelines.clear(); r.errors.clear();
    }
    r.lastError.clear();
    WGPUSurfaceTexture surfaceTexture=WGPU_SURFACE_TEXTURE_INIT;
    wgpuSurfaceGetCurrentTexture(r.surface,&surfaceTexture);
    if(surfaceTexture.status!=WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
       surfaceTexture.status!=WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
        if(surfaceTexture.texture) wgpuTextureRelease(surfaceTexture.texture);
        if(surfaceTexture.status==WGPUSurfaceGetCurrentTextureStatus_Outdated ||
           surfaceTexture.status==WGPUSurfaceGetCurrentTextureStatus_Lost) {
            auto w=r.width,h=r.height; r.width=r.height=0; r.Resize(w,h);
        }
        return;
    }
    WGPUTextureView view=wgpuTextureCreateView(surfaceTexture.texture,nullptr);
    if(!view) { wgpuTextureRelease(surfaceTexture.texture); return; }

    struct Draw { WGPURenderPipeline pipeline; uint32_t first,count; WGPUBindGroup group=nullptr; };
    std::vector<float> vertices;
    std::vector<Draw> draws;
    float vw=std::max(1.f,vp.width), vh=std::max(1.f,vp.height);
    double k=std::min(vw,vh)*.15*cam.zoom;
    auto matrix=cam.layout.enabled?LayoutMatrix(cam.layout,vw/vh):OrbitMatrix(cam.yaw,cam.pitch,cam.zoom,vw,vh);
    auto add=[&](Vec3 p,float u=0,float v=0,Vec3 normal={0,1,0},bool world=false) {
        if(world) {
            vertices.push_back((float)p.x);vertices.push_back((float)p.y);vertices.push_back((float)p.z);
            vertices.push_back((float)normal.x);vertices.push_back((float)normal.y);vertices.push_back((float)normal.z);
            vertices.push_back(u);vertices.push_back(v);return;
        }
        if(cam.layout.enabled) {
            auto q=LayoutProject(cam.layout,p,vw/vh);
            vertices.push_back((float)q.x); vertices.push_back((float)q.y); vertices.push_back((float)q.z);
            vertices.push_back((float)normal.x); vertices.push_back((float)normal.y); vertices.push_back((float)normal.z);
            vertices.push_back(u); vertices.push_back(v); return;
        }
        double x=p.x*std::cos(cam.yaw)-p.z*std::sin(cam.yaw);
        double z=p.x*std::sin(cam.yaw)+p.z*std::cos(cam.yaw);
        double y=p.y*std::cos(cam.pitch)-z*std::sin(cam.pitch);
        double depth=p.y*std::sin(cam.pitch)+z*std::cos(cam.pitch);
        vertices.push_back((float)(2*x*k/vw));
        vertices.push_back((float)(2*y*k/vh));
        vertices.push_back((float)(.5-depth*.025));
        vertices.push_back((float)normal.x); vertices.push_back((float)normal.y); vertices.push_back((float)normal.z);
        vertices.push_back(u); vertices.push_back(v);
    };
    auto first=[&]() { return (uint32_t)(vertices.size()/8); };
    auto finish=[&](WGPURenderPipeline pipeline,uint32_t start,WGPUBindGroup group=nullptr) {
        auto count=first()-start;
        if(pipeline && count) draws.push_back({pipeline,start,count,group});
    };
    if(vp.width>1 && vp.height>1) {
        uint32_t start=first();
        double cx=cam.layout.enabled?std::floor(cam.layout.position.x):0,cz=cam.layout.enabled?std::floor(cam.layout.position.z):0;
        for(int i=-20;i<=20 && (!cam.layout.enabled || cam.layout.grid);++i) {
            add({cx+i,0,cz-20}); add({cx+i,0,cz+20});
            add({cx-20,0,cz+i}); add({cx+20,0,cz+i});
        }
        finish(r.Pipeline(true,SolidShader(.18,.22,.27)),start);
        std::vector<SceneObject> previewObjects;
        const std::vector<SceneObject>* scene=&objects;
        if(!preview.empty()) {
            if(selected>=0 && selected<(int)objects.size()) previewObjects.push_back(objects[selected]);
            else { SceneObject cube; cube.mesh=MakeCube(); previewObjects.push_back(std::move(cube)); }
            scene=&previewObjects;
        }
        for(size_t n=0;n<scene->size();++n) {
            const auto& o=(*scene)[n];
            std::string shader=preview;
            WGPUBindGroup group=nullptr;
            WGPURenderPipeline pipeline=nullptr;
            if(shader.empty() && o.shader.empty() && !o.image.empty()) {
                pipeline=r.Pipeline(false,ImageShader(),true);
                if(pipeline) group=r.ImageGroup(r.root/o.image,pipeline);
                if(!group) pipeline=nullptr;
            }
            if(shader.empty() && !o.shader.empty()) {
                shader=ReadText(r.root/o.shader);
                if(shader.empty()) r.lastError="Cannot read shader: "+ToUtf8(o.shader.wstring());
            }
            if(!shader.empty()) shader=NormalizeWgsl(shader);
            if(shader.empty() && !group) shader=(int)n==selected?SolidShader(.22,.72,.46):SolidShader(.40,.65,.80);
            bool fullscreen=FullscreenShader(shader);
            if(!pipeline) pipeline=r.Pipeline(false,shader);
            if(!pipeline) {
                shader=SolidShader(.40,.65,.80); fullscreen=false;
                pipeline=r.Pipeline(false,shader);
                if(!pipeline) continue;
            }
            bool world=!fullscreen && UniformShader(shader);
            if(!group) group=r.UniformGroup(pipeline,vw,vh,matrix);
            if(fullscreen) { draws.push_back({pipeline,0,3,group}); continue; }
            start=first();
            for(const auto& face:o.mesh.faces) for(size_t i=2;i<face.size();++i) {
                int indices[]={face[0],face[i-1],face[i]};
                bool valid=true;
                for(int index:indices) if(index<0 || index>=(int)o.mesh.vertices.size()) valid=false;
                Vec3 normal{};
                if(valid) {
                    auto a=World(o,o.mesh.vertices[indices[0]]),b=World(o,o.mesh.vertices[indices[1]]),c=World(o,o.mesh.vertices[indices[2]]);
                    normal=LUnit(LCross(LSub(b,a),LSub(c,a)));
                }
                if(valid) for(int corner=0;corner<3;++corner) {
                    int index=indices[corner];
                    constexpr float uv[4][2]={{0,0},{1,0},{1,1},{0,1}};
                    int uvIndex=(corner==0?0:corner==1?(int)i-1:(int)i)%4;
                    add(World(o,o.mesh.vertices[index]),uv[uvIndex][0],uv[uvIndex][1],normal,world);
                }
            }
            finish(pipeline,start,group);
        }
    }
    if(!vertices.empty()) {
        size_t bytes=vertices.size()*sizeof(float);
        if(bytes>r.capacity) {
            if(r.buffer) wgpuBufferRelease(r.buffer);
            r.capacity=std::max(bytes,r.capacity*2);
            WGPUBufferDescriptor bd=WGPU_BUFFER_DESCRIPTOR_INIT;
            bd.size=r.capacity; bd.usage=WGPUBufferUsage_Vertex|WGPUBufferUsage_CopyDst;
            r.buffer=wgpuDeviceCreateBuffer(r.device,&bd);
        }
        if(r.buffer) wgpuQueueWriteBuffer(r.queue,r.buffer,0,vertices.data(),bytes);
    }
    WGPUCommandEncoderDescriptor ed=WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
    WGPUCommandEncoder encoder=wgpuDeviceCreateCommandEncoder(r.device,&ed);
    WGPURenderPassColorAttachment color=WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    color.view=view; color.loadOp=WGPULoadOp_Clear; color.storeOp=WGPUStoreOp_Store;
    color.clearValue={.045,.055,.07,1};
    WGPURenderPassDepthStencilAttachment depth=WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
    depth.view=r.depthView; depth.depthLoadOp=WGPULoadOp_Clear; depth.depthStoreOp=WGPUStoreOp_Store; depth.depthClearValue=1;
    WGPURenderPassDescriptor pd=WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    pd.colorAttachmentCount=1; pd.colorAttachments=&color; pd.depthStencilAttachment=&depth;
    WGPURenderPassEncoder pass=wgpuCommandEncoderBeginRenderPass(encoder,&pd);
    unsigned x=(unsigned)std::clamp(vp.x,0.f,(float)r.width);
    unsigned y=(unsigned)std::clamp(vp.y,0.f,(float)r.height);
    unsigned w=(unsigned)std::clamp(vp.width,0.f,(float)(r.width-x));
    unsigned h=(unsigned)std::clamp(vp.height,0.f,(float)(r.height-y));
    if(w && h) {
        wgpuRenderPassEncoderSetViewport(pass,(float)x,(float)y,(float)w,(float)h,0,1);
        wgpuRenderPassEncoderSetScissorRect(pass,x,y,w,h);
        if(r.buffer && !vertices.empty()) wgpuRenderPassEncoderSetVertexBuffer(pass,0,r.buffer,0,vertices.size()*sizeof(float));
        for(auto d:draws) {
            wgpuRenderPassEncoderSetPipeline(pass,d.pipeline);
            if(d.group) wgpuRenderPassEncoderSetBindGroup(pass,0,d.group,0,nullptr);
            wgpuRenderPassEncoderDraw(pass,d.count,1,d.first,0);
        }
    }
    // The scene and Dear ImGui share this render pass and surface.
    wgpuRenderPassEncoderSetViewport(pass,0,0,(float)r.width,(float)r.height,0,1);
    wgpuRenderPassEncoderSetScissorRect(pass,0,0,r.width,r.height);
    ImGui_ImplWGPU_RenderDrawData(ui,pass);
    wgpuRenderPassEncoderEnd(pass);
    WGPUCommandBufferDescriptor cd=WGPU_COMMAND_BUFFER_DESCRIPTOR_INIT;
    WGPUCommandBuffer commands=wgpuCommandEncoderFinish(encoder,&cd);
    wgpuQueueSubmit(r.queue,1,&commands);
    wgpuSurfacePresent(r.surface);
    wgpuCommandBufferRelease(commands); wgpuRenderPassEncoderRelease(pass);
    wgpuCommandEncoderRelease(encoder); wgpuTextureViewRelease(view); wgpuTextureRelease(surfaceTexture.texture);
    if(surfaceTexture.status==WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
        auto w=r.width,h=r.height; r.width=r.height=0; r.Resize(w,h);
    }
}
