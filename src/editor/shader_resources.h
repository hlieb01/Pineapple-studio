#pragma once
#include <webgpu/webgpu.h>
#include <array>
#include <algorithm>
#include <chrono>
#include <regex>
#include <string>

inline bool FullscreenShader(const std::string& code) {
    static const std::regex builtin(R"(@builtin\s*\(\s*vertex_index\s*\))");
    return std::regex_search(code,builtin);
}
inline bool UniformShader(const std::string& code) {
    static const std::regex uniform(R"(var\s*<\s*uniform\s*>)");
    return std::regex_search(code,uniform);
}
inline bool SupportedShaderResources(const std::string& code,bool textured,std::string& error) {
    if(textured) return true;
    static const std::regex group(R"(@group\s*\(\s*0\s*\))"), binding(R"(@binding\s*\(\s*0\s*\))");
    static const std::regex anyBinding(R"(@binding\s*\()");
    bool uniform=UniformShader(code);
    auto count=std::distance(std::sregex_iterator(code.begin(),code.end(),anyBinding),std::sregex_iterator());
    if((uniform && (count!=1 || !std::regex_search(code,group) || !std::regex_search(code,binding))) ||
       (!uniform && (count || code.find("@group")!=std::string::npos))) {
        error="Custom shaders support one uniform at @group(0) @binding(0)."; return false;
    }
    return true;
}
struct ShaderUniform {
    WGPUBuffer buffer=nullptr;
    WGPUBindGroup group=nullptr;
    bool fullscreen=false;
    void Release() {
        if(group) wgpuBindGroupRelease(group);
        if(buffer) wgpuBufferRelease(buffer);
        group=nullptr; buffer=nullptr;
    }
    bool Create(WGPUDevice device,WGPURenderPipeline pipeline,bool screen) {
        fullscreen=screen; size_t size=screen?16:80;
        WGPUBufferDescriptor bd=WGPU_BUFFER_DESCRIPTOR_INIT; bd.size=size;
        bd.usage=WGPUBufferUsage_Uniform|WGPUBufferUsage_CopyDst;
        buffer=wgpuDeviceCreateBuffer(device,&bd); if(!buffer) return false;
        auto layout=wgpuRenderPipelineGetBindGroupLayout(pipeline,0);
        if(!layout) return false;
        WGPUBindGroupEntry entry=WGPU_BIND_GROUP_ENTRY_INIT; entry.binding=0;entry.buffer=buffer;entry.size=size;
        WGPUBindGroupDescriptor gd=WGPU_BIND_GROUP_DESCRIPTOR_INIT;gd.layout=layout;gd.entryCount=1;gd.entries=&entry;
        group=wgpuDeviceCreateBindGroup(device,&gd);wgpuBindGroupLayoutRelease(layout);
        return group!=nullptr;
    }
    void Update(WGPUQueue queue,float width,float height,float time,const std::array<float,16>& matrix) const {
        std::array<float,20> data{};
        if(fullscreen) { data[0]=width;data[1]=height;data[2]=time; }
        else { std::copy(matrix.begin(),matrix.end(),data.begin());data[16]=time; }
        wgpuQueueWriteBuffer(queue,buffer,0,data.data(),fullscreen?16:80);
    }
};
inline float ShaderTime() {
    static const auto start=std::chrono::steady_clock::now();
    return std::chrono::duration<float>(std::chrono::steady_clock::now()-start).count();
}
