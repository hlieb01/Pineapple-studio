// WebGPU compositor for Studio's assets/ui/menu.json.
export function uiRect(element, width, height) {
  const a=element.anchor||'top-left';
  const x=a.includes('right')?width:a.includes('center')?width/2:0;
  const y=a.includes('bottom')?height:a.includes('middle')?height/2:0;
  return {x:x+(element.x||0),y:y+(element.y||0),width:element.width||0,height:element.height||0};
}
export function hitTestUi(layout, x, y, width, height) {
  for(let i=layout.elements.length-1;i>=0;--i) {
    const e=layout.elements[i], r=uiRect(e,width,height);
    if(x>=r.x && x<r.x+r.width && y>=r.y && y<r.y+r.height) return e;
  }
  return null;
}
const wgsl=`
@group(0) @binding(0) var ui: texture_2d<f32>;
@group(0) @binding(1) var uiSampler: sampler;
struct Output { @builtin(position) position: vec4<f32>, @location(0) uv: vec2<f32> }
@vertex fn vs(@builtin(vertex_index) i: u32) -> Output {
  let p=array<vec2<f32>,3>(vec2<f32>(-1.0,1.0),vec2<f32>(3.0,1.0),vec2<f32>(-1.0,-3.0));
  var o: Output; o.position=vec4<f32>(p[i],0.0,1.0);
  o.uv=p[i]*vec2<f32>(0.5,-0.5)+vec2<f32>(0.5); return o;
}
@fragment fn fs(v: Output) -> @location(0) vec4<f32> { return textureSample(ui,uiSampler,v.uv); }
`;
export function createUiRenderer(device, format) {
  const module=device.createShaderModule({code:wgsl});
  const pipeline=device.createRenderPipeline({
    layout:'auto',vertex:{module,entryPoint:'vs'},
    fragment:{module,entryPoint:'fs',targets:[{format,blend:{
      color:{srcFactor:'src-alpha',dstFactor:'one-minus-src-alpha',operation:'add'},
      alpha:{srcFactor:'one',dstFactor:'one-minus-src-alpha',operation:'add'}
    }}]},primitive:{topology:'triangle-list'}
  });
  const canvas=document.createElement('canvas'), context=canvas.getContext('2d');
  const sampler=device.createSampler({magFilter:'nearest',minFilter:'nearest'});
  const images=new Map();
  let texture=null, group=null, disposed=false, revision=0;
  const imageAt=url=>{
    if(!images.has(url)) images.set(url,fetch(url).then(r=>{
      if(!r.ok) throw Error('Image HTTP '+r.status);
      return r.blob();
    }).then(createImageBitmap));
    return images.get(url);
  };
  return {
    async update(layout,width,height,base=document.baseURI) {
      const current=++revision;
      width=Math.max(1,Math.floor(width)); height=Math.max(1,Math.floor(height));
      if(width>device.limits.maxTextureDimension2D || height>device.limits.maxTextureDimension2D)
        throw Error('UI exceeds maximum texture size');
      const bitmaps=await Promise.all((layout.elements||[]).map(e=>
        e.type==='image' && e.image?imageAt(new URL(e.image,base).href).catch(()=>null):null));
      if(disposed || current!==revision) return;
      canvas.width=width; canvas.height=height;
      context.imageSmoothingEnabled=false;
      for(let i=0;i<(layout.elements||[]).length;++i) {
        const e=layout.elements[i],r=uiRect(e,width,height), c=e.color||[1,1,1,1];
        context.fillStyle="rgba("+Math.round(c[0]*255)+","+Math.round(c[1]*255)+","+Math.round(c[2]*255)+","+(c[3]??1)+")";
        if(e.type==='image' && bitmaps[i]) context.drawImage(bitmaps[i],r.x,r.y,r.width,r.height);
        else if(e.type==='text') {
          context.font=Math.max(12,Math.min(32,r.height))+'px sans-serif';
          context.textBaseline='top'; context.fillText(e.text||'',r.x,r.y,r.width);
        } else {
          context.fillRect(r.x,r.y,r.width,r.height);
          if(e.type==='button') {
            context.fillStyle='white'; context.font='20px sans-serif'; context.textBaseline='middle';
            context.fillText(e.text||'',r.x+8,r.y+r.height/2,r.width-16);
          }
        }
      }
      if(texture) texture.destroy();
      texture=device.createTexture({size:[width,height],format:'rgba8unorm',
        usage:GPUTextureUsage.TEXTURE_BINDING|GPUTextureUsage.COPY_DST|GPUTextureUsage.RENDER_ATTACHMENT});
      device.queue.copyExternalImageToTexture({source:canvas},{texture,premultipliedAlpha:false},[width,height]);
      group=device.createBindGroup({layout:pipeline.getBindGroupLayout(0),entries:[
        {binding:0,resource:texture.createView()},{binding:1,resource:sampler}
      ]});
    },
    render(pass) {
      if(!group || disposed) return;
      pass.setPipeline(pipeline); pass.setBindGroup(0,group); pass.draw(3);
    },
    dispose() {
      disposed=true; ++revision; texture?.destroy(); group=null;
      for(const image of images.values()) image.then(bitmap=>bitmap.close()).catch(()=>{});
      images.clear();
    }
  };
}
