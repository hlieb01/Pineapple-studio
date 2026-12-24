#include "gpu_preview.h"
#include "textio.h"
#include <sstream>
#include <iomanip>

namespace {
std::string Base64(const std::string& input) {
    constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for(size_t i=0;i<input.size();i+=3) {
        unsigned a=(unsigned char)input[i], b=i+1<input.size()?(unsigned char)input[i+1]:0;
        unsigned c=i+2<input.size()?(unsigned char)input[i+2]:0, n=(a<<16)|(b<<8)|c;
        out+=alphabet[(n>>18)&63]; out+=alphabet[(n>>12)&63];
        out+=i+1<input.size()?alphabet[(n>>6)&63]:'=';
        out+=i+2<input.size()?alphabet[n&63]:'=';
    }
    return out;
}
}

std::string DefaultShader() {
    return R"WGSL(@vertex
fn vs_main(@location(0) position: vec3<f32>) -> @builtin(position) vec4<f32> {
    return vec4<f32>(position, 1.0);
}

@fragment
fn fs_main() -> @location(0) vec4<f32> {
    return vec4<f32>(0.22, 0.72, 0.46, 1.0);
}
)WGSL";
}
bool WriteGpuPreview(const std::filesystem::path& root, const std::vector<SceneObject>& objects,
                     const std::string& overrideShader, std::filesystem::path& output) {
    try {
        std::filesystem::create_directories(root / L".pineapple");
        output=root / L".pineapple" / L"gpu-preview.html";
        std::ostringstream data;
        data << std::setprecision(9) << '[';
        bool first=true;
        for (const auto& o:objects) {
            if (!first) data << ','; first=false;
            std::string shader=overrideShader;
            if (shader.empty() && !o.shader.empty()) shader=ReadText(root / o.shader);
            if (shader.empty()) shader=DefaultShader();
            std::string image;
            if(overrideShader.empty() && o.shader.empty() && !o.image.empty()) {
                auto file=root/o.image;
                std::error_code ec;
                auto size=std::filesystem::file_size(file,ec);
                if(!ec && size<=32*1024*1024) image="data:image/bmp;base64,"+Base64(ReadText(file));
            }
            data << "{\"shader\":" << JsString(shader) << ",\"image\":" << JsString(image)
                 << ",\"p\":[" << o.position.x << ',' << o.position.y << ','
                 << o.position.z << "],\"r\":" << o.rotation << ",\"s\":" << o.scale << ",\"v\":[";
            for (size_t i=0;i<o.mesh.vertices.size();++i) {
                auto v=o.mesh.vertices[i];
                if(i) data << ',';
                data << '[' << v.x << ',' << v.y << ',' << v.z << ']';
            }
            data << "],\"t\":[";
            bool tri=false;
            for (const auto& f:o.mesh.faces) for(size_t i=2;i<f.size();++i) {
                if(tri) data << ','; tri=true;
                data << f[0] << ',' << f[i-1] << ',' << f[i];
            }
            data << "]}";
        }
        data << ']';
        std::string html=R"HTML(<!doctype html><meta charset="utf-8"><title>Pineapple WebGPU Preview</title>
<style>body{margin:0;background:#15191e;color:#eee;font:14px system-ui}canvas{display:block;width:100vw;height:85vh}pre{white-space:pre-wrap;padding:8px}</style>
<canvas id="view"></canvas><pre id="log">WebGPU preview</pre>
<script>
const objects=)HTML" + data.str() + R"HTML(;
const log=document.getElementById('log');
const imageShader=)HTML" + JsString(R"WGSL(
struct Out { @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32> };
@vertex fn vs_main(@location(0) p: vec3<f32>, @location(1) uv: vec2<f32>) -> Out {
  var o: Out; o.pos=vec4<f32>(p,1.0); o.uv=uv; return o;
}
@group(0) @binding(0) var tex: texture_2d<f32>;
@group(0) @binding(1) var samp: sampler;
@fragment fn fs_main(@location(0) uv: vec2<f32>) -> @location(0) vec4<f32> {
  return textureSample(tex,samp,uv);
}
)WGSL") + R"HTML(;
async function start(){
  if(!navigator.gpu) throw Error('WebGPU unavailable. Use a compatible browser and a trusted local context.');
  const adapter=await navigator.gpu.requestAdapter();
  if(!adapter) throw Error('No GPU adapter');
  const device=await adapter.requestDevice(), canvas=document.getElementById('view');
  canvas.width=Math.max(1,canvas.clientWidth); canvas.height=Math.max(1,canvas.clientHeight);
  const ctx=canvas.getContext('webgpu'), format=navigator.gpu.getPreferredCanvasFormat();
  ctx.configure({device,format,alphaMode:'opaque'});
  const depth=device.createTexture({size:[canvas.width,canvas.height],format:'depth24plus',usage:GPUTextureUsage.RENDER_ATTACHMENT});
  const draws=[];
  for(const o of objects){
    if(!o.t.length) continue;
    const textured=!!o.image, fullscreen=!textured && o.shader.includes('vertex_index');
    const mod=device.createShaderModule({code:textured?imageShader:o.shader});
    const info=await mod.getCompilationInfo();
    const errors=info.messages.filter(m=>m.type==='error');
    if(errors.length) throw Error(errors.map(m=>m.lineNum+':'+m.linePos+' '+m.message).join('\n'));
    const attributes=[{shaderLocation:0,offset:0,format:'float32x3'}];
    if(textured) attributes.push({shaderLocation:1,offset:12,format:'float32x2'});
    const pipeline=await device.createRenderPipelineAsync({layout:'auto',
      vertex:{module:mod,entryPoint:'vs_main',buffers:fullscreen?[]:[{arrayStride:textured?20:12,attributes}]},
      fragment:{module:mod,entryPoint:'fs_main',targets:[{format}]},
      primitive:{topology:'triangle-list',cullMode:'none'},
      depthStencil:{format:'depth24plus',depthWriteEnabled:true,depthCompare:'less'}});
    const c=Math.cos(o.r), s=Math.sin(o.r), cy=Math.cos(.55), sy=Math.sin(.55), cp=Math.cos(.38), sp=Math.sin(.38);
    const points=o.v.map(v=>{
      const x=(v[0]*c-v[2]*s)*o.s+o.p[0], y=v[1]*o.s+o.p[1], z=(v[0]*s+v[2]*c)*o.s+o.p[2];
      const xx=x*cy-z*sy, zz=x*sy+z*cy;
      return [xx*.22*canvas.height/canvas.width,(y*cp-zz*sp)*.22,Math.max(.001,Math.min(.999,.5+(y*sp+zz*cp)*.025))];
    });
    if(fullscreen) { draws.push({pipeline,count:3}); continue; }
    const uv=[[0,0],[1,0],[1,1],[0,1]];
    const vertices=new Float32Array(o.t.flatMap(i=>textured?[...points[i],...(uv[i]||[0,0])]:points[i]));
    const buffer=device.createBuffer({size:vertices.byteLength,usage:GPUBufferUsage.VERTEX|GPUBufferUsage.COPY_DST});
    device.queue.writeBuffer(buffer,0,vertices);
    let group;
    if(textured) {
      const bitmap=await createImageBitmap(await (await fetch(o.image)).blob());
      const texture=device.createTexture({size:[bitmap.width,bitmap.height],format:'rgba8unorm',
        usage:GPUTextureUsage.TEXTURE_BINDING|GPUTextureUsage.COPY_DST|GPUTextureUsage.RENDER_ATTACHMENT});
      device.queue.copyExternalImageToTexture({source:bitmap},{texture},[bitmap.width,bitmap.height]);
      bitmap.close();
      group=device.createBindGroup({layout:pipeline.getBindGroupLayout(0),entries:[
        {binding:0,resource:texture.createView()},{binding:1,resource:device.createSampler({magFilter:'linear',minFilter:'linear'})}]});
    }
    draws.push({pipeline,buffer,group,count:o.t.length});
  }
  const encoder=device.createCommandEncoder();
  const pass=encoder.beginRenderPass({colorAttachments:[{view:ctx.getCurrentTexture().createView(),clearValue:[0,0,0,1],loadOp:'clear',storeOp:'store'}],
    depthStencilAttachment:{view:depth.createView(),depthClearValue:1,depthLoadOp:'clear',depthStoreOp:'store'}});
  for(const d of draws){pass.setPipeline(d.pipeline);if(d.buffer)pass.setVertexBuffer(0,d.buffer);if(d.group)pass.setBindGroup(0,d.group);pass.draw(d.count);}
  pass.end();device.queue.submit([encoder.finish()]);log.textContent='WebGPU preview · '+draws.length+' mesh(es)';
}
start().catch(e=>{log.textContent=String(e);});
</script>)HTML";
        return WriteText(output,html);
    } catch (...) { return false; }
}
