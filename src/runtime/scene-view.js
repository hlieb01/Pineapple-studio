// Pineapple Scene Layout WebGPU runtime. Scene data is exported by Studio.
const shader = `
struct Camera { viewProjection: mat4x4<f32> };
@group(0) @binding(0) var<uniform> camera: Camera;
@group(0) @binding(1) var tex: texture_2d<f32>;
@group(0) @binding(2) var samp: sampler;
struct Vertex { @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32>, @location(1) color: vec3<f32> };
@vertex fn vs(@location(0) p: vec3<f32>, @location(1) uv: vec2<f32>, @location(2) color: vec3<f32>) -> Vertex {
  var v: Vertex; v.pos = camera.viewProjection * vec4<f32>(p, 1.0); v.uv = uv; v.color = color; return v;
}
@fragment fn fs(v: Vertex) -> @location(0) vec4<f32> { return vec4<f32>(textureSample(tex, samp, v.uv).rgb * v.color, 1.0); }
`;
const dot = (a,b) => a.reduce((n,x,i) => n+x*b[i],0);
const sub = (a,b) => a.map((x,i)=>x-b[i]);
const add = (a,b) => a.map((x,i)=>x+b[i]);
const mul = (a,n) => a.map(x=>x*n);
const cross = (a,b) => [a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const unit = a => mul(a,1/(Math.hypot(...a)||1));
function transform(o,p) {
  let [x,y,z] = p.map((v,i)=>v*(o.scale??1)*(o.scaleAxes?.[i]??1));
  let c=Math.cos(o.rotationX||0),s=Math.sin(o.rotationX||0);
  [y,z]=[y*c-z*s,y*s+z*c];
  c=Math.cos(o.rotationY||0);s=Math.sin(o.rotationY||0);
  [x,z]=[x*c-z*s,x*s+z*c];
  c=Math.cos(o.rotationZ||0);s=Math.sin(o.rotationZ||0);
  return add([x*c-y*s,x*s+y*c,z],o.position||[0,0,0]);
}
function geometry(o) {
  const out=[], uv=[[0,0],[1,0],[1,1],[0,1]];
  for(const f of o.faces||[]) for(let i=2;i<f.length;i++) {
    const corners=[0,i-1,i], points=corners.map(j=>o.vertices?.[f[j]]).map(p=>p&&transform(o,p));
    if(points.some(p=>!p)) continue;
    const normal=unit(cross(sub(points[1],points[0]),sub(points[2],points[0])));
    const light=.55+.45*Math.abs(dot(normal,unit([.4,.8,.5])));
    const color=o.image?[light,light,light]:[.40*light,.65*light,.80*light];
    corners.forEach((j,k)=>out.push(...points[k],...uv[j%4],...color));
  }
  return new Float32Array(out);
}
function matrix(eye,yaw,pitch,aspect) {
  const f=[Math.sin(yaw)*Math.cos(pitch),Math.sin(pitch),-Math.cos(yaw)*Math.cos(pitch)];
  const r=[Math.cos(yaw),0,Math.sin(yaw)], u=cross(r,f);
  const k=1/Math.tan(Math.PI/6), z=1000/(1000-.1);
  return { f,r,m:new Float32Array([
    r[0]*k/aspect,u[0]*k,f[0]*z,f[0], r[1]*k/aspect,u[1]*k,f[1]*z,f[1],
    r[2]*k/aspect,u[2]*k,f[2]*z,f[2], -dot(r,eye)*k/aspect,-dot(u,eye)*k,-dot(f,eye)*z-.1*z,-dot(f,eye)
  ]) };
}
export async function startScene(canvas, sceneUrl, signal) {
  if(!navigator.gpu) throw Error('WebGPU is unavailable');
  const url=new URL(sceneUrl,document.baseURI);
  let response=await fetch(url,{signal});
  if(response.status===404 && url.origin===location.origin && url.pathname.startsWith('/scene-layout/')) {
    const fallback=new URL(url); fallback.pathname='/public'+url.pathname; response=await fetch(fallback,{signal});
  }
  if(!response.ok) throw Error('Cannot load scene');
  const scene=await response.json();
  const adapter=await navigator.gpu.requestAdapter(); if(!adapter) throw Error('No WebGPU adapter');
  const device=await adapter.requestDevice(), context=canvas.getContext('webgpu');
  if(!context) { device.destroy(); throw Error('Cannot create WebGPU context'); }
  let frame=0, stopped=false, last=0;
  const buffers=[], textures=[], listeners=[];
  const on=(target,type,fn,options)=>{target.addEventListener(type,fn,options);listeners.push(()=>target.removeEventListener(type,fn,options));};
  const stop=()=>{
    if(stopped) return; stopped=true; cancelAnimationFrame(frame); listeners.forEach(f=>f());
    buffers.forEach(b=>b.destroy()); textures.forEach(t=>t.destroy()); context.unconfigure(); device.destroy();
  };
  try {
    const format=navigator.gpu.getPreferredCanvasFormat();
    context.configure({device,format,alphaMode:'opaque'});
    const module=device.createShaderModule({code:shader});
    const pipeline=await device.createRenderPipelineAsync({
      layout:'auto', vertex:{module,entryPoint:'vs',buffers:[{arrayStride:32,attributes:[
        {shaderLocation:0,offset:0,format:'float32x3'},{shaderLocation:1,offset:12,format:'float32x2'},
        {shaderLocation:2,offset:20,format:'float32x3'}]}]},
      fragment:{module,entryPoint:'fs',targets:[{format}]}, primitive:{topology:'triangle-list'},
      depthStencil:{format:'depth24plus',depthWriteEnabled:true,depthCompare:'less'}
    });
    const uniform=device.createBuffer({size:64,usage:GPUBufferUsage.UNIFORM|GPUBufferUsage.COPY_DST}); buffers.push(uniform);
    const sampler=device.createSampler({magFilter:'linear',minFilter:'linear',addressModeU:'repeat',addressModeV:'repeat'});
    const white=device.createTexture({size:[1,1],format:'rgba8unorm',usage:GPUTextureUsage.TEXTURE_BINDING|GPUTextureUsage.COPY_DST});
    textures.push(white); device.queue.writeTexture({texture:white},new Uint8Array([255,255,255,255]),{},{width:1,height:1});
    const draws=[];
    for(const o of scene.objects||[]) {
      const data=geometry(o); if(!data.length) continue;
      const buffer=device.createBuffer({size:data.byteLength,usage:GPUBufferUsage.VERTEX|GPUBufferUsage.COPY_DST});
      buffers.push(buffer);device.queue.writeBuffer(buffer,0,data);
      let texture=white;
      if(o.image) {
        const res=await fetch(new URL(o.image,url),{signal});
        if(!res.ok) throw Error('Cannot load texture '+o.image);
        const image=await createImageBitmap(await res.blob());
        texture=device.createTexture({size:[image.width,image.height],format:'rgba8unorm',
          usage:GPUTextureUsage.TEXTURE_BINDING|GPUTextureUsage.COPY_DST|GPUTextureUsage.RENDER_ATTACHMENT});
        textures.push(texture); device.queue.copyExternalImageToTexture({source:image},{texture},[image.width,image.height]); image.close();
      }
      const group=device.createBindGroup({layout:pipeline.getBindGroupLayout(0),entries:[
        {binding:0,resource:{buffer:uniform}},{binding:1,resource:texture.createView()},{binding:2,resource:sampler}]});
      draws.push({buffer,group,count:data.length/8});
    }
    if(signal?.aborted) throw Error('Scene loading aborted');
    let eye=[6,5,8],yaw=-.64,pitch=-.43,speed=5,looking=false,depth=null;
    const keys=new Set(); canvas.tabIndex=0;
    on(canvas,'contextmenu',e=>e.preventDefault());
    on(canvas,'pointerdown',e=>{canvas.focus();if(e.button===2){looking=true;canvas.setPointerCapture(e.pointerId);}});
    on(canvas,'pointerup',()=>{looking=false;});
    on(canvas,'lostpointercapture',()=>{looking=false;});
    on(canvas,'pointermove',e=>{if(looking){yaw+=e.movementX*.004;pitch=Math.max(-1.55,Math.min(1.55,pitch-e.movementY*.004));}});
    on(canvas,'keydown',e=>{if(['KeyW','KeyA','KeyS','KeyD','KeyQ','KeyE','Space'].includes(e.code)){keys.add(e.code);e.preventDefault();}});
    on(canvas,'keyup',e=>keys.delete(e.code));on(canvas,'blur',()=>{keys.clear();looking=false;});
    on(canvas,'wheel',e=>{speed=Math.max(.25,Math.min(100,speed*Math.exp(-e.deltaY*.001)));e.preventDefault();},{passive:false});
    function render(time) {
      if(stopped) return;
      const dt=last?Math.min(.05,(time-last)/1000):0;last=time;
      const basis=matrix(eye,yaw,pitch,1);
      let move=[0,0,0];
      for(const [key,dir] of [['KeyW',basis.f],['KeyS',mul(basis.f,-1)],['KeyD',basis.r],['KeyA',mul(basis.r,-1)],['KeyE',[0,1,0]],['KeyQ',[0,-1,0]]])
        if(keys.has(key)) move=add(move,dir);
      eye=add(eye,mul(unit(move),speed*dt));
      const w=Math.max(1,Math.min(device.limits.maxTextureDimension2D,Math.round(canvas.clientWidth*devicePixelRatio)));
      const h=Math.max(1,Math.min(device.limits.maxTextureDimension2D,Math.round(canvas.clientHeight*devicePixelRatio)));
      if(canvas.width!==w || canvas.height!==h || !depth) {
        canvas.width=w;canvas.height=h;if(depth) depth.destroy();
        depth=device.createTexture({size:[w,h],format:'depth24plus',usage:GPUTextureUsage.RENDER_ATTACHMENT});
      }
      device.queue.writeBuffer(uniform,0,matrix(eye,yaw,pitch,w/h).m);
      const encoder=device.createCommandEncoder();
      const pass=encoder.beginRenderPass({colorAttachments:[{view:context.getCurrentTexture().createView(),clearValue:[.045,.055,.07,1],loadOp:'clear',storeOp:'store'}],
        depthStencilAttachment:{view:depth.createView(),depthClearValue:1,depthLoadOp:'clear',depthStoreOp:'store'}});
      pass.setPipeline(pipeline);
      for(const d of draws){pass.setBindGroup(0,d.group);pass.setVertexBuffer(0,d.buffer);pass.draw(d.count);}
      pass.end();device.queue.submit([encoder.finish()]);frame=requestAnimationFrame(render);
    }
    const originalStop=stop;
    if(signal) on(signal,'abort',originalStop,{once:true});
    frame=requestAnimationFrame(render);
    return ()=>{if(depth) depth.destroy();originalStop();};
  } catch(error) { stop();throw error; }
}
