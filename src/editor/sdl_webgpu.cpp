#include "sdl_webgpu.h"
#include "gpu_preview.h"
#include "paint.h"
#include "textures/image.h"
#include "shader_resources.h"
#include "shaders/source.h"
#include "textio.h"
#include <imgui_impl_wgpu.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>
#ifdef __APPLE__
#include <SDL3/SDL_metal.h>
#endif

namespace {
WGPUStringView Str(const char* s) { return {s,WGPU_STRLEN}; }
std::string Message(WGPUStringView s) {
    return !s.data?std::string{}:s.length==WGPU_STRLEN?std::string(s.data):std::string(s.data,s.length);
}
struct Request { WGPUAdapter adapter=nullptr; WGPUDevice device=nullptr; bool done=false; std::string error; };
void AdapterReady(WGPURequestAdapterStatus s,WGPUAdapter a,WGPUStringView msg,void* data,void*) {
    auto& r=*(Request*)data; if(s==WGPURequestAdapterStatus_Success) r.adapter=a;
    else r.error=Message(msg); r.done=true;
}
void DeviceReady(WGPURequestDeviceStatus s,WGPUDevice d,WGPUStringView msg,void* data,void*) {
    auto& r=*(Request*)data; if(s==WGPURequestDeviceStatus_Success) r.device=d;
    else r.error=Message(msg); r.done=true;
}
struct Scope { bool done=false,ok=false; std::string error; };
void ScopeReady(WGPUPopErrorScopeStatus s,WGPUErrorType t,WGPUStringView msg,void* data,void*) {
    auto& r=*(Scope*)data; r.ok=s==WGPUPopErrorScopeStatus_Success && t==WGPUErrorType_NoError;
    r.error=Message(msg); r.done=true;
}
std::string Solid(double r,double g,double b) {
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

struct SdlWebGpu::Impl {
    WGPUInstance instance=nullptr; WGPUSurface surface=nullptr; WGPUAdapter adapter=nullptr;
    WGPUDevice device=nullptr; WGPUQueue queue=nullptr; WGPUTexture depth=nullptr;
    WGPUTextureView depthView=nullptr; WGPUBuffer buffer=nullptr;
    WGPUSampler sampler=nullptr;
    struct Image {
        std::filesystem::file_time_type modified;
        WGPUTexture texture=nullptr; WGPUTextureView view=nullptr; WGPUBindGroup group=nullptr;
        void Release() { if(group) wgpuBindGroupRelease(group); if(view) wgpuTextureViewRelease(view); if(texture) wgpuTextureRelease(texture); }
    };
    std::map<std::filesystem::path,Image> images;
    WGPUTextureFormat format=WGPUTextureFormat_Undefined;
    size_t capacity=0; int width=0,height=0;
    std::map<std::pair<bool,std::string>,WGPURenderPipeline> pipelines;
    std::map<std::pair<bool,std::string>,std::string> errors;
    std::map<WGPURenderPipeline,ShaderUniform> uniforms;
    std::string error;
#ifdef __APPLE__
    SDL_MetalView metal=nullptr;
#endif
    ~Impl() {
        for(auto& u:uniforms) u.second.Release();
        for(auto& i:images) i.second.Release();
        if(sampler) wgpuSamplerRelease(sampler);
        for(auto& p:pipelines) if(p.second) wgpuRenderPipelineRelease(p.second);
        if(buffer) wgpuBufferRelease(buffer);
        if(depthView) wgpuTextureViewRelease(depthView);
        if(depth) wgpuTextureRelease(depth);
        if(surface) { if(width && height) wgpuSurfaceUnconfigure(surface); wgpuSurfaceRelease(surface); }
        if(queue) wgpuQueueRelease(queue);
        if(device) wgpuDeviceRelease(device);
        if(adapter) wgpuAdapterRelease(adapter);
        if(instance) wgpuInstanceRelease(instance);
#ifdef __APPLE__
        if(metal) SDL_Metal_DestroyView(metal);
#endif
    }
    template<class T> void Wait(T& r) { while(!r.done) { wgpuInstanceProcessEvents(instance); if(!r.done) SDL_Delay(1); } }
    bool Resize(int w,int h) {
        if(w<=0 || h<=0) return false;
        if(w==width && h==height) return depthView!=nullptr;
        if(depthView) { wgpuTextureViewRelease(depthView); depthView=nullptr; }
        if(depth) { wgpuTextureRelease(depth); depth=nullptr; }
        WGPUSurfaceConfiguration cfg=WGPU_SURFACE_CONFIGURATION_INIT;
        cfg.device=device; cfg.format=format; cfg.usage=WGPUTextureUsage_RenderAttachment;
        cfg.width=w; cfg.height=h; cfg.presentMode=WGPUPresentMode_Fifo;
        wgpuSurfaceConfigure(surface,&cfg); width=w; height=h;
        WGPUTextureDescriptor td=WGPU_TEXTURE_DESCRIPTOR_INIT;
        td.size={(uint32_t)w,(uint32_t)h,1}; td.format=WGPUTextureFormat_Depth24Plus;
        td.usage=WGPUTextureUsage_RenderAttachment;
        depth=wgpuDeviceCreateTexture(device,&td);
        if(depth) depthView=wgpuTextureCreateView(depth,nullptr);
        return depthView!=nullptr;
    }
    WGPURenderPipeline Pipeline(bool lines,const std::string& code,bool textured=false) {
        auto key=std::make_pair(lines,code);
        auto it=pipelines.find(key); if(it!=pipelines.end()) return it->second;
        auto bad=errors.find(key); if(bad!=errors.end()) { error=bad->second; return nullptr; }
        if(!SupportedShaderResources(code,textured,error)) { errors[key]=error; return nullptr; }
        bool fullscreen=FullscreenShader(code),needsUniform=!textured && UniformShader(code);
        wgpuDevicePushErrorScope(device,WGPUErrorFilter_Validation);
        WGPUShaderSourceWGSL wgsl=WGPU_SHADER_SOURCE_WGSL_INIT; wgsl.code={code.c_str(),code.size()};
        WGPUShaderModuleDescriptor sm=WGPU_SHADER_MODULE_DESCRIPTOR_INIT; sm.nextInChain=&wgsl.chain;
        auto module=wgpuDeviceCreateShaderModule(device,&sm);
        WGPURenderPipeline pipeline=nullptr;
        ShaderUniform uniform;
        if(module) {
            WGPUVertexAttribute attrs[3]={WGPU_VERTEX_ATTRIBUTE_INIT,WGPU_VERTEX_ATTRIBUTE_INIT,WGPU_VERTEX_ATTRIBUTE_INIT};
            attrs[0].format=WGPUVertexFormat_Float32x3; attrs[0].shaderLocation=0;
            attrs[1].format=WGPUVertexFormat_Float32x3; attrs[1].shaderLocation=1; attrs[1].offset=3*sizeof(float);
            attrs[2].format=WGPUVertexFormat_Float32x2; attrs[2].shaderLocation=2; attrs[2].offset=6*sizeof(float);
            WGPUVertexBufferLayout layout=WGPU_VERTEX_BUFFER_LAYOUT_INIT;
            layout.arrayStride=8*sizeof(float); layout.stepMode=WGPUVertexStepMode_Vertex;
            layout.attributeCount=3; layout.attributes=attrs;
            WGPUColorTargetState color=WGPU_COLOR_TARGET_STATE_INIT; color.format=format;
            WGPUFragmentState frag=WGPU_FRAGMENT_STATE_INIT;
            frag.module=module; frag.entryPoint=Str("fs_main"); frag.targetCount=1; frag.targets=&color;
            WGPUDepthStencilState ds=WGPU_DEPTH_STENCIL_STATE_INIT; ds.format=WGPUTextureFormat_Depth24Plus;
            ds.depthWriteEnabled=lines?WGPUOptionalBool_False:WGPUOptionalBool_True;
            ds.depthCompare=lines?WGPUCompareFunction_Always:WGPUCompareFunction_LessEqual;
            WGPURenderPipelineDescriptor pd=WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
            pd.vertex.module=module; pd.vertex.entryPoint=Str("vs_main"); pd.vertex.bufferCount=fullscreen?0:1; pd.vertex.buffers=fullscreen?nullptr:&layout;
            pd.primitive.topology=lines?WGPUPrimitiveTopology_LineList:WGPUPrimitiveTopology_TriangleList;
            pd.primitive.cullMode=WGPUCullMode_None; pd.depthStencil=&ds; pd.fragment=&frag;
            pipeline=wgpuDeviceCreateRenderPipeline(device,&pd);
            if(pipeline && needsUniform) uniform.Create(device,pipeline,fullscreen);
            wgpuShaderModuleRelease(module);
        }
        Scope result; WGPUPopErrorScopeCallbackInfo cb=WGPU_POP_ERROR_SCOPE_CALLBACK_INFO_INIT;
        cb.mode=WGPUCallbackMode_AllowProcessEvents; cb.callback=ScopeReady; cb.userdata1=&result;
        wgpuDevicePopErrorScope(device,cb); Wait(result);
        if(!result.ok || !pipeline) {
            uniform.Release();
            if(pipeline) wgpuRenderPipelineRelease(pipeline);
            error=result.error.empty()?"Cannot create shader pipeline":result.error; errors.emplace(key,error); return nullptr;
        }
        if(needsUniform) {
            if(!uniform.group) { uniform.Release();wgpuRenderPipelineRelease(pipeline);error="Cannot bind shader uniform";errors[key]=error;return nullptr; }
            uniforms.emplace(pipeline,uniform);
        }
        pipelines.emplace(key,pipeline); return pipeline;
    }
    WGPUBindGroup UniformGroup(WGPURenderPipeline pipeline,float w,float h,const std::array<float,16>& matrix) {
        auto it=uniforms.find(pipeline); if(it==uniforms.end()) return nullptr;
        it->second.Update(queue,w,h,ShaderTime(),matrix); return it->second.group;
    }
    WGPUBindGroup ImageGroup(const std::filesystem::path& file,WGPURenderPipeline pipeline) {
        std::error_code ec; auto modified=std::filesystem::last_write_time(file,ec); if(ec) return nullptr;
        auto it=images.find(file); if(it!=images.end() && it->second.modified==modified) return it->second.group;
        PaintImage bitmap; if(!ReadTexture(file,bitmap.width,bitmap.height,bitmap.pixels)) return nullptr;
        if(it!=images.end()) { it->second.Release(); images.erase(it); }
        Image image{}; image.modified=modified;
        WGPUTextureDescriptor td=WGPU_TEXTURE_DESCRIPTOR_INIT;
        td.size={(uint32_t)bitmap.width,(uint32_t)bitmap.height,1}; td.format=WGPUTextureFormat_BGRA8Unorm;
        td.usage=WGPUTextureUsage_TextureBinding|WGPUTextureUsage_CopyDst;
        image.texture=wgpuDeviceCreateTexture(device,&td);
        if(image.texture) {
            for(auto& p:bitmap.pixels) p|=0xff000000u;
            WGPUTexelCopyTextureInfo dst=WGPU_TEXEL_COPY_TEXTURE_INFO_INIT; dst.texture=image.texture;
            WGPUTexelCopyBufferLayout layout=WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
            layout.bytesPerRow=bitmap.width*4; layout.rowsPerImage=bitmap.height;
            wgpuQueueWriteTexture(queue,&dst,bitmap.pixels.data(),bitmap.pixels.size()*4,&layout,&td.size);
            image.view=wgpuTextureCreateView(image.texture,nullptr);
        }
        if(!sampler) {
            WGPUSamplerDescriptor sd=WGPU_SAMPLER_DESCRIPTOR_INIT; sd.magFilter=WGPUFilterMode_Nearest; sd.minFilter=WGPUFilterMode_Nearest;
            sampler=wgpuDeviceCreateSampler(device,&sd);
        }
        if(image.view && sampler) {
            auto layout=wgpuRenderPipelineGetBindGroupLayout(pipeline,0);
            WGPUBindGroupEntry entries[2]={WGPU_BIND_GROUP_ENTRY_INIT,WGPU_BIND_GROUP_ENTRY_INIT};
            entries[0].binding=0; entries[0].textureView=image.view; entries[1].binding=1; entries[1].sampler=sampler;
            WGPUBindGroupDescriptor gd=WGPU_BIND_GROUP_DESCRIPTOR_INIT; gd.layout=layout; gd.entryCount=2; gd.entries=entries;
            image.group=wgpuDeviceCreateBindGroup(device,&gd); wgpuBindGroupLayoutRelease(layout);
        }
        if(!image.group) { image.Release(); return nullptr; }
        return images.emplace(file,image).first->second.group;
    }
};
SdlWebGpu::SdlWebGpu():impl(std::make_unique<Impl>()) {}
SdlWebGpu::~SdlWebGpu()=default;
WGPUDevice SdlWebGpu::Device() const { return impl->device; }
WGPUTextureFormat SdlWebGpu::Format() const { return impl->format; }
const std::string& SdlWebGpu::Error() const { return impl->error; }
bool SdlWebGpu::Open(SDL_Window* window,std::string& error) {
    auto& r=*impl; r.instance=wgpuCreateInstance(nullptr);
    if(!r.instance) { error="Cannot create WebGPU instance"; return false; }
    WGPUSurfaceDescriptor sd=WGPU_SURFACE_DESCRIPTOR_INIT;
    auto props=SDL_GetWindowProperties(window);
#ifdef __APPLE__
    r.metal=SDL_Metal_CreateView(window);
    if(!r.metal) { error=SDL_GetError(); return false; }
    WGPUSurfaceSourceMetalLayer source=WGPU_SURFACE_SOURCE_METAL_LAYER_INIT;
    source.layer=SDL_Metal_GetLayer(r.metal); sd.nextInChain=&source.chain;
#else
    WGPUSurfaceSourceXlibWindow x11=WGPU_SURFACE_SOURCE_XLIB_WINDOW_INIT;
    WGPUSurfaceSourceWaylandSurface wayland=WGPU_SURFACE_SOURCE_WAYLAND_SURFACE_INIT;
    if(auto display=SDL_GetPointerProperty(props,SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER,nullptr)) {
        wayland.display=display; wayland.surface=SDL_GetPointerProperty(props,SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER,nullptr);
        sd.nextInChain=&wayland.chain;
    } else {
        x11.display=SDL_GetPointerProperty(props,SDL_PROP_WINDOW_X11_DISPLAY_POINTER,nullptr);
        x11.window=(uint64_t)SDL_GetNumberProperty(props,SDL_PROP_WINDOW_X11_WINDOW_NUMBER,0);
        if(!x11.display || !x11.window) { error="SDL window is neither X11 nor Wayland"; return false; }
        sd.nextInChain=&x11.chain;
    }
#endif
    r.surface=wgpuInstanceCreateSurface(r.instance,&sd);
    if(!r.surface) { error="Cannot create WebGPU surface"; return false; }
    WGPURequestAdapterOptions opts=WGPU_REQUEST_ADAPTER_OPTIONS_INIT; opts.compatibleSurface=r.surface;
    Request ar; WGPURequestAdapterCallbackInfo ac=WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    ac.mode=WGPUCallbackMode_AllowProcessEvents; ac.callback=AdapterReady; ac.userdata1=&ar;
    wgpuInstanceRequestAdapter(r.instance,&opts,ac); r.Wait(ar); r.adapter=ar.adapter;
    if(!r.adapter) { error=ar.error.empty()?"No WebGPU adapter":ar.error; return false; }
    Request dr; WGPURequestDeviceCallbackInfo dc=WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dc.mode=WGPUCallbackMode_AllowProcessEvents; dc.callback=DeviceReady; dc.userdata1=&dr;
    wgpuAdapterRequestDevice(r.adapter,nullptr,dc); r.Wait(dr); r.device=dr.device;
    if(!r.device) { error=dr.error.empty()?"Cannot create WebGPU device":dr.error; return false; }
    r.queue=wgpuDeviceGetQueue(r.device);
    WGPUSurfaceCapabilities caps=WGPU_SURFACE_CAPABILITIES_INIT;
    if(wgpuSurfaceGetCapabilities(r.surface,r.adapter,&caps)!=WGPUStatus_Success || !caps.formatCount) {
        wgpuSurfaceCapabilitiesFreeMembers(caps); error="No WebGPU surface format"; return false;
    }
    r.format=caps.formats[0];
    for(size_t i=0;i<caps.formatCount;++i) if(caps.formats[i]==WGPUTextureFormat_BGRA8Unorm || caps.formats[i]==WGPUTextureFormat_RGBA8Unorm) { r.format=caps.formats[i]; break; }
    wgpuSurfaceCapabilitiesFreeMembers(caps);
    int w=0,h=0; SDL_GetWindowSizeInPixels(window,&w,&h);
    return r.Resize(w,h);
}

void SdlWebGpu::Render(int width,int height,const StudioViewport& vp,const StudioCamera& cam,
    const std::filesystem::path& root,const std::vector<SceneObject>& objects,int selected,
    const std::string& preview,ImDrawData* ui) {
    auto& r=*impl;
    if(!r.device || !r.Resize(width,height)) return;
    wgpuInstanceProcessEvents(r.instance); r.error.clear();
    if(r.pipelines.size()+r.errors.size()>64) {
        for(auto& u:r.uniforms) u.second.Release(); r.uniforms.clear();
        for(auto& i:r.images) i.second.Release();
        r.images.clear();
        for(auto& p:r.pipelines) wgpuRenderPipelineRelease(p.second);
        r.pipelines.clear(); r.errors.clear();
    }
    WGPUSurfaceTexture st=WGPU_SURFACE_TEXTURE_INIT; wgpuSurfaceGetCurrentTexture(r.surface,&st);
    if(st.status!=WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal && st.status!=WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
        if(st.texture) wgpuTextureRelease(st.texture);
        if(st.status==WGPUSurfaceGetCurrentTextureStatus_Outdated || st.status==WGPUSurfaceGetCurrentTextureStatus_Lost) {
            r.width=r.height=0;
        }
        return;
    }
    auto view=wgpuTextureCreateView(st.texture,nullptr);
    if(!view) { wgpuTextureRelease(st.texture); return; }
    struct Draw { WGPURenderPipeline pipeline; uint32_t first,count; WGPUBindGroup group=nullptr; };
    std::vector<Draw> draws; std::vector<float> vertices;
    float vw=std::max(1.f,vp.width),vh=std::max(1.f,vp.height);
    auto matrix=cam.layout.enabled?LayoutMatrix(cam.layout,vw/vh):OrbitMatrix(cam.yaw,cam.pitch,cam.zoom,vw,vh);
    auto first=[&](){ return (uint32_t)(vertices.size()/8); };
    auto add=[&](Vec3 p,float u=0,float v=0,Vec3 normal={0,1,0},bool world=false) {
        if(world) {
            vertices.push_back((float)p.x);vertices.push_back((float)p.y);vertices.push_back((float)p.z);
            vertices.push_back((float)normal.x);vertices.push_back((float)normal.y);vertices.push_back((float)normal.z);
            vertices.push_back(u);vertices.push_back(v);return;
        }
        if(cam.layout.enabled) {
            auto q=LayoutProject(cam.layout,p,std::max(1.f,vp.width)/std::max(1.f,vp.height));
            vertices.push_back((float)q.x); vertices.push_back((float)q.y); vertices.push_back((float)q.z);
            vertices.push_back((float)normal.x);vertices.push_back((float)normal.y);vertices.push_back((float)normal.z);
            vertices.push_back(u); vertices.push_back(v); return;
        }
        double x=p.x*std::cos(cam.yaw)-p.z*std::sin(cam.yaw);
        double z=p.x*std::sin(cam.yaw)+p.z*std::cos(cam.yaw);
        double y=p.y*std::cos(cam.pitch)-z*std::sin(cam.pitch);
        double d=p.y*std::sin(cam.pitch)+z*std::cos(cam.pitch);
        double k=std::min(vp.width,vp.height)*.15*cam.zoom;
        vertices.push_back((float)(2*x*k/std::max(1.f,vp.width)));
        vertices.push_back((float)(2*y*k/std::max(1.f,vp.height)));
        vertices.push_back((float)std::clamp(.5-d*.025,.001,.999));
        vertices.push_back((float)normal.x);vertices.push_back((float)normal.y);vertices.push_back((float)normal.z);
        vertices.push_back(u); vertices.push_back(v);
    };
    auto finish=[&](WGPURenderPipeline p,uint32_t start,WGPUBindGroup group=nullptr) { if(p && first()>start) draws.push_back({p,start,first()-start,group}); };
    if(vp.width>1 && vp.height>1) {
        auto start=first();
        double cx=cam.layout.enabled?std::floor(cam.layout.position.x):0,cz=cam.layout.enabled?std::floor(cam.layout.position.z):0;
        for(int i=-20;i<=20 && (!cam.layout.enabled || cam.layout.grid);++i) {
            add({cx+i,0,cz-20}); add({cx+i,0,cz+20}); add({cx-20,0,cz+i}); add({cx+20,0,cz+i});
        }
        finish(r.Pipeline(true,Solid(.18,.22,.27)),start);
        std::vector<SceneObject> sample;
        const auto* scene=&objects;
        if(!preview.empty()) {
            if(selected>=0 && selected<(int)objects.size()) sample.push_back(objects[selected]);
            else { SceneObject cube; cube.mesh=MakeCube(); sample.push_back(std::move(cube)); }
            scene=&sample;
        }
        for(size_t n=0;n<scene->size();++n) {
            const auto& o=(*scene)[n]; std::string shader=preview;
            WGPURenderPipeline p=nullptr; WGPUBindGroup group=nullptr;
            if(shader.empty() && o.shader.empty() && !o.image.empty()) {
                p=r.Pipeline(false,ImageShader(),true);
                if(p) group=r.ImageGroup(root/o.image,p);
                if(!group) p=nullptr;
            }
            if(shader.empty() && !o.shader.empty()) shader=ReadText(root/o.shader);
            if(!shader.empty()) shader=NormalizeWgsl(shader);
            if(shader.empty() && !group) shader=(int)n==selected?Solid(.22,.72,.46):Solid(.40,.65,.80);
            if(!p) p=r.Pipeline(false,shader);
            if(!p) { shader=Solid(.40,.65,.80);p=r.Pipeline(false,shader);if(!p) continue; }
            bool world=!FullscreenShader(shader) && UniformShader(shader);
            if(!group) group=r.UniformGroup(p,vw,vh,matrix);
            if(FullscreenShader(shader)) { draws.push_back({p,0,3,group}); continue; }
            start=first();
            for(const auto& face:o.mesh.faces) for(size_t i=2;i<face.size();++i) {
                int indices[]={face[0],face[i-1],face[i]}; bool valid=true;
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
            finish(p,start,group);
        }
    }
    size_t bytes=vertices.size()*sizeof(float);
    if(bytes>r.capacity) {
        if(r.buffer) wgpuBufferRelease(r.buffer);
        r.capacity=std::max(bytes,r.capacity*2);
        WGPUBufferDescriptor bd=WGPU_BUFFER_DESCRIPTOR_INIT; bd.size=r.capacity;
        bd.usage=WGPUBufferUsage_Vertex|WGPUBufferUsage_CopyDst; r.buffer=wgpuDeviceCreateBuffer(r.device,&bd);
    }
    if(bytes && r.buffer) wgpuQueueWriteBuffer(r.queue,r.buffer,0,vertices.data(),bytes);
    WGPUCommandEncoderDescriptor ed=WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
    auto encoder=wgpuDeviceCreateCommandEncoder(r.device,&ed);
    WGPURenderPassColorAttachment color=WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    color.view=view; color.loadOp=WGPULoadOp_Clear; color.storeOp=WGPUStoreOp_Store; color.clearValue={.045,.055,.07,1};
    WGPURenderPassDepthStencilAttachment depth=WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
    depth.view=r.depthView; depth.depthLoadOp=WGPULoadOp_Clear; depth.depthStoreOp=WGPUStoreOp_Store; depth.depthClearValue=1;
    WGPURenderPassDescriptor pd=WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    pd.colorAttachmentCount=1; pd.colorAttachments=&color; pd.depthStencilAttachment=&depth;
    auto pass=wgpuCommandEncoderBeginRenderPass(encoder,&pd);
    uint32_t x=(uint32_t)std::clamp(vp.x,0.f,(float)width),y=(uint32_t)std::clamp(vp.y,0.f,(float)height);
    uint32_t w=(uint32_t)std::clamp(vp.width,0.f,(float)(width-x)),h=(uint32_t)std::clamp(vp.height,0.f,(float)(height-y));
    if(w && h) {
        wgpuRenderPassEncoderSetViewport(pass,(float)x,(float)y,(float)w,(float)h,0,1);
        wgpuRenderPassEncoderSetScissorRect(pass,x,y,w,h);
        if(r.buffer && bytes) wgpuRenderPassEncoderSetVertexBuffer(pass,0,r.buffer,0,bytes);
        for(auto d:draws) {
            wgpuRenderPassEncoderSetPipeline(pass,d.pipeline);
            if(d.group) wgpuRenderPassEncoderSetBindGroup(pass,0,d.group,0,nullptr);
            wgpuRenderPassEncoderDraw(pass,d.count,1,d.first,0);
        }
    }
    wgpuRenderPassEncoderSetViewport(pass,0,0,(float)width,(float)height,0,1);
    wgpuRenderPassEncoderSetScissorRect(pass,0,0,width,height);
    ImGui_ImplWGPU_RenderDrawData(ui,pass);
    wgpuRenderPassEncoderEnd(pass);
    WGPUCommandBufferDescriptor cd=WGPU_COMMAND_BUFFER_DESCRIPTOR_INIT;
    auto commands=wgpuCommandEncoderFinish(encoder,&cd); wgpuQueueSubmit(r.queue,1,&commands); wgpuSurfacePresent(r.surface);
    wgpuCommandBufferRelease(commands); wgpuRenderPassEncoderRelease(pass); wgpuCommandEncoderRelease(encoder);
    wgpuTextureViewRelease(view); wgpuTextureRelease(st.texture);
    if(st.status==WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) r.width=r.height=0;
}
