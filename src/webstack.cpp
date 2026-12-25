#include "webstack.h"
#include "textio.h"
#include <stdexcept>
#include <vector>

namespace fs=std::filesystem;
namespace {
void Put(const fs::path& root,const fs::path& name,const std::string& text) {
    auto path=root/name; fs::create_directories(path.parent_path());
    if(!WriteText(path,text)) throw std::runtime_error("Write failed");
}
const char* screenShader=R"WGSL(@vertex
fn vs_main(@builtin(vertex_index) i: u32) -> @builtin(position) vec4<f32> {
    let p = array<vec2<f32>, 3>(vec2<f32>(-1.0,-1.0), vec2<f32>(3.0,-1.0), vec2<f32>(-1.0,3.0));
    return vec4<f32>(p[i], 0.0, 1.0);
}
@fragment
fn fs_main() -> @location(0) vec4<f32> {
    return vec4<f32>(0.0, 0.0, 0.0, 1.0);
}
)WGSL";
const char* gpuModule=R"JS(export async function startGpu(canvas) {
    if (!navigator.gpu) throw new Error("WebGPU is unavailable in this browser");
    const adapter = await navigator.gpu.requestAdapter();
    if (!adapter) throw new Error("No WebGPU adapter");
    const device = await adapter.requestDevice();
    const context = canvas.getContext("webgpu");
    if (!context) throw new Error("Cannot create WebGPU context");
    const format = navigator.gpu.getPreferredCanvasFormat();
    context.configure({ device, format, alphaMode: "opaque" });
    const response = await fetch("/shaders/screen.wgsl");
    if (!response.ok) throw new Error("Cannot load screen.wgsl");
    const module = device.createShaderModule({ code: await response.text() });
    const info = await module.getCompilationInfo();
    const errors = info.messages.filter(m => m.type === "error");
    if (errors.length) throw new Error(errors.map(m => m.message).join("\n"));
    const pipeline = await device.createRenderPipelineAsync({
        layout: "auto",
        vertex: { module, entryPoint: "vs_main" },
        fragment: { module, entryPoint: "fs_main", targets: [{ format }] },
        primitive: { topology: "triangle-list" }
    });
    let running = true, frame = 0;
    function render() {
        if (!running) return;
        const encoder = device.createCommandEncoder();
        const pass = encoder.beginRenderPass({ colorAttachments: [{
            view: context.getCurrentTexture().createView(), clearValue: [0,0,0,1],
            loadOp: "clear", storeOp: "store"
        }] });
        pass.setPipeline(pipeline); pass.draw(3); pass.end();
        device.queue.submit([encoder.finish()]);
        frame = requestAnimationFrame(render);
    }
    render();
    return () => { running = false; cancelAnimationFrame(frame); context.unconfigure(); device.destroy(); };
}
)JS";
const char* server=R"JS(import { createServer } from "node:http";
import { readFile, stat } from "node:fs/promises";
import { fileURLToPath } from "node:url";
import path from "node:path";
const root = path.dirname(fileURLToPath(import.meta.url));
const mime = { ".html":"text/html; charset=utf-8", ".js":"text/javascript; charset=utf-8",
  ".mjs":"text/javascript; charset=utf-8", ".css":"text/css", ".json":"application/json",
  ".wgsl":"text/plain; charset=utf-8", ".wasm":"application/wasm", ".bmp":"image/bmp" };
createServer(async (req, res) => {
  try {
    const pathname = decodeURIComponent(new URL(req.url || "/", "http://localhost").pathname);
    let file = path.resolve(root, "." + pathname);
    const relative = path.relative(root, file);
    if (relative.startsWith("..") || path.isAbsolute(relative)) { res.writeHead(404).end(); return; }
    if ((await stat(file)).isDirectory()) file = path.join(file, "index.html");
    const body = await readFile(file);
    res.writeHead(200, { "Content-Type": mime[path.extname(file)] || "application/octet-stream" });
    res.end(body);
  } catch { res.writeHead(404).end("Not found"); }
}).listen(5173, "127.0.0.1", () => console.log("http://127.0.0.1:5173"));
)JS";
std::string CommandFor(int runtime,const char* task) {
    if(runtime==2) return std::string("bun run ")+task;
    if(runtime==3) return std::string("deno task ")+task;
    return std::string("npm run ")+task;
}
}
bool CreateWebStack(const fs::path& root,const ProjectSettings& s,const std::string& loader) {
    try {
        bool framework=s.framework!=0, next=s.framework==2, ts=s.typescript;
        std::string boot=loader;
        if(!s.threeUrl.empty()) {
            boot += "\nwindow.Pineapple.three = import("+JsString(ToUtf8(s.threeUrl))+");\n";
            boot += "window.Pineapple.three.catch(console.error);\n";
        }
        if(!s.phaserUrl.empty()) {
            boot += R"JS(
window.Pineapple.phaser = new Promise((resolve, reject) => {
    const script = document.createElement("script");
    script.src = )JS" + JsString(ToUtf8(s.phaserUrl)) + R"JS(;
    script.onload = () => resolve(window.Phaser);
    script.onerror = () => reject(new Error("Cannot load Phaser"));
    document.head.appendChild(script);
});
window.Pineapple.phaser.catch(console.error);
)JS";
        }
        Put(root,framework?L"public/pineapple-loader.js":L"src/pineapple-loader.js",boot);
        if(s.webgpu) {
            Put(root,L"src/gpu.js",gpuModule);
            Put(root,framework?L"public/shaders/screen.wgsl":L"shaders/screen.wgsl",screenShader);
        }
        if(framework) {
            std::string page="\"use client\";\nimport React";
            bool libraryPreview=!s.webgpu && (!s.threeUrl.empty() || !s.phaserUrl.empty());
            if(s.webgpu) page += ", { useEffect, useRef, useState }";
            else if(libraryPreview) page += ", { useEffect, useRef }";
            page += " from \"react\";\n";
            if(s.webgpu) {
                page += std::string("import { startGpu } from \"")+(next?"../src/gpu.js":"./gpu.js")+"\";\n";
                page += "export default function Game() {\n    const canvas = useRef"+std::string(ts?"<HTMLCanvasElement>":"")+"(null);\n";
                page += "    const [error, setError] = useState(\"\");\n";
                page += R"JS(    useEffect(() => {
        let cancelled = false;
        let stop)JS" + std::string(ts?": (() => void) | undefined":"") + R"JS(;
        if (canvas.current) startGpu(canvas.current).then(cleanup => {
            if (cancelled) cleanup(); else stop = cleanup;
        }).catch(e => setError(String(e)));
        return () => { cancelled = true; if (stop) stop(); };
    }, []);
    return <main style={{background:"#000", minHeight:"100vh", color:"white"}}>
        <canvas ref={canvas} width={1280} height={720} style={{width:"100%", display:"block"}} />
        {error && <p>{error}</p>}
    </main>;
}
)JS";
            } else if(libraryPreview) {
                page += "export default function Game() {\n    const canvas = useRef"+std::string(ts?"<HTMLCanvasElement>":"")+"(null);\n";
                page += R"JS(    useEffect(() => {
        let cancelled = false, stop = () => {};
)JS";
                page += std::string("        window.Pineapple.")+(!s.phaserUrl.empty()?"phaser":"three")+"?.then(value => {\n";
                page += "            if (cancelled || !canvas.current || !value) return;\n";
                page += std::string("            const library = value")+(ts?" as any":"")+";\n";
                if(!s.phaserUrl.empty())
                    page += "            const game = new library.Game({ type: library.AUTO, canvas: canvas.current, width: 1280, height: 720, backgroundColor: \"#000000\" });\n            stop = () => game.destroy(true);\n";
                else
                    page += "            const renderer = new library.WebGLRenderer({ canvas: canvas.current, antialias: true });\n            renderer.setSize(1280, 720, false);\n            renderer.render(new library.Scene(), new library.PerspectiveCamera());\n            stop = () => renderer.dispose();\n";
                page += R"JS(        }).catch(console.error);
        return () => { cancelled = true; stop(); };
    }, []);
    return <main style={{background:"#000", minHeight:"100vh"}}>
        <canvas ref={canvas} width={1280} height={720} style={{width:"100%", display:"block"}} />
    </main>;
}
)JS";
            } else page += "export default function Game() {\n    return <main style={{background:\"#000\", minHeight:\"100vh\"}} />;\n}\n";
            if(next) {
                Put(root,ts?L"app/page.tsx":L"app/page.jsx",page);
                std::string layout=R"JS(import React from "react";
import Script from "next/script";
export default function Layout({ children }) {
    return <html lang="en"><body style={{margin:0,background:"#000"}}>
        <Script src="/pineapple-loader.js" strategy="beforeInteractive" />{children}
    </body></html>;
}
)JS";
                if(ts) {
                    auto pos=layout.find("{ children })");
                    layout.replace(pos,std::string("{ children })").size(),"{ children }: { children: React.ReactNode })");
                }
                Put(root,ts?L"app/layout.tsx":L"app/layout.jsx",layout);
            } else {
                Put(root,ts?L"src/App.tsx":L"src/App.jsx",page);
                std::string entry="import React from \"react\";\nimport { createRoot } from \"react-dom/client\";\nimport App from \"./App\";\ncreateRoot(document.getElementById(\"root\")"+std::string(ts?"!":"")+").render(<App />);\n";
                Put(root,ts?L"src/entry.tsx":L"src/entry.jsx",entry);
                Put(root,L"index.html",std::string("<!doctype html><html><head><meta charset=\"utf-8\"><title>Pineapple</title></head><body style=\"margin:0;background:#000\"><div id=\"root\"></div><script src=\"/pineapple-loader.js\"></script><script type=\"module\" src=\"/src/entry.")+(ts?"tsx":"jsx")+"\"></script></body></html>\n");
            }
        } else {
            Put(root,L"server.mjs",server);
            std::string html="<!doctype html><html><head><meta charset=\"utf-8\"><title>Pineapple</title><style>html,body{margin:0;background:#000;color:white}canvas{display:block;width:100%;height:auto}</style></head><body><canvas width=\"1280\" height=\"720\"></canvas><script src=\"/src/pineapple-loader.js\"></script><script type=\"module\" src=\"";
            html += ts?"/dist/main.js":"/src/main.js";
            html += "\"></script></body></html>\n"; Put(root,L"index.html",html);
            std::string main=s.webgpu?"import { startGpu } from \"./gpu.js\";\n":"";
            main += "const canvas = document.querySelector(\"canvas\");\n";
            if(s.webgpu) main += "if (canvas) startGpu(canvas).catch(console.error);\n";
            else if(s.threeUrl.empty() && s.phaserUrl.empty())
                main += "if (canvas) {\n    const ctx = canvas.getContext(\"2d\");\n    if (ctx) { ctx.fillStyle = \"#000\"; ctx.fillRect(0, 0, canvas.width, canvas.height); }\n}\n";
            if(!s.threeUrl.empty()) main += "window.Pineapple.three?.then(console.info).catch(console.error);\n";
            if(!s.phaserUrl.empty()) main += "window.Pineapple.phaser?.then(console.info).catch(console.error);\n";
            Put(root,ts?L"src/main.ts":L"src/main.js",main);
            if(ts) Put(root,L"src/pineapple.d.ts","interface Window { Pineapple: { three?: Promise<unknown>; phaser?: Promise<unknown>; library: Promise<unknown>; loadWasm(url: string, imports?: WebAssembly.Imports): Promise<WebAssembly.Exports> } }\n");
        }
        std::string scripts;
        if(next) scripts="\"dev\":\"next dev\",\"build\":\"next build\",\"start\":\"next start\"";
        else if(framework) scripts="\"dev\":\"vite --host 127.0.0.1 --open\",\"build\":\"vite build\",\"preview\":\"vite preview\"";
        else scripts=std::string("\"dev\":\"node server.mjs\",\"build\":\"")+(ts?"tsc":"node build.mjs")+"\"";
        std::string pkg="{\n  \"private\":true,\n  \"type\":\"module\",\n  \"scripts\":{"+scripts+"},\n  \"dependencies\":{";
        if(next) pkg+="\"next\":\"latest\",";
        if(framework) pkg+="\"react\":\"latest\",\"react-dom\":\"latest\"";
        pkg+="},\n  \"devDependencies\":{";
        std::vector<std::string> deps;
        if(framework && !next) deps.push_back("\"vite\":\"latest\"");
        if(ts) deps.push_back("\"typescript\":\"^5.8.3\"");
        if(ts && framework) {
            deps.push_back("\"@types/react\":\"latest\""); deps.push_back("\"@types/react-dom\":\"latest\"");
            deps.push_back("\"@types/node\":\"latest\"");
        }
        for(size_t i=0;i<deps.size();++i) { if(i) pkg+=","; pkg+=deps[i]; }
        pkg+="}\n}\n"; Put(root,L"package.json",pkg);
        if(ts) {
            std::string config="{\"compilerOptions\":{\"target\":\"ES2020\",\"module\":\"ESNext\",\"moduleResolution\":\"bundler\",\"strict\":true,\"allowJs\":true,\"skipLibCheck\":true,";
            if(framework) config+="\"jsx\":\""+std::string(next?"preserve":"react-jsx")+"\",\"noEmit\":true},\"include\":[\"**/*.ts\",\"**/*.tsx\"],\"exclude\":[\"node_modules\"]}\n";
            else config+="\"rootDir\":\"src\",\"outDir\":\"dist\"},\"include\":[\"src/**/*\"]}\n";
            Put(root,L"tsconfig.json",config);
            if(framework) Put(root,L"src/pineapple.d.ts","interface Window { Pineapple: { three?: Promise<unknown>; phaser?: Promise<unknown>; library: Promise<unknown>; loadWasm(url: string, imports?: WebAssembly.Imports): Promise<WebAssembly.Exports> } }\n");
        } else if(!framework) Put(root,L"build.mjs","import { access } from 'node:fs/promises';\nawait access('src/main.js');\nconsole.log('JavaScript entry point is ready.');\n");
        if(s.runtime==3) {
            std::string tasks=framework?(next?"\"dev\":\"next dev\",\"build\":\"next build\"":"\"dev\":\"vite --host 127.0.0.1 --open\",\"build\":\"vite build\""):
                (ts?"\"dev\":\"deno run --allow-net --allow-read server.mjs\",\"build\":\"tsc\"":"\"dev\":\"deno run --allow-net --allow-read server.mjs\",\"build\":\"deno run --allow-read build.mjs\"");
            Put(root,L"deno.json","{\"nodeModulesDir\":\"auto\",\"tasks\":{"+tasks+"}}\n");
        }
        std::string run="@echo off\r\ncd /d \"%~dp0\"\r\n";
        if(!framework && ts) run+="call "+CommandFor(s.runtime,"build")+"\r\nif errorlevel 1 goto end\r\n";
        if(!framework && s.runtime==1) run+="call node server.mjs\r\n";
        else if(!framework && s.runtime==2) run+="call bun server.mjs\r\n";
        else if(!framework && s.runtime==3) run+="call deno run --allow-net --allow-read server.mjs\r\n";
        else run+="call "+CommandFor(s.runtime,"dev")+"\r\n";
        run+=":end\r\npause\r\n"; Put(root,L"pineapple-run.cmd",run);
        Put(root,L"pineapple-build.cmd","@echo off\r\ncd /d \"%~dp0\"\r\ncall "+CommandFor(s.runtime,"build")+"\r\npause\r\n");
        Put(root,L"STACK.md","## Web stack\n\nInstall the selected runtime and project dependencies before running. Use pineapple-run.cmd or pineapple-build.cmd on Windows, and sh pineapple-run.sh or sh pineapple-build.sh on Linux and macOS. For Node use npm install, for Bun bun install, and for Deno deno install when dependencies are present. Next.js compatibility with alternative runtimes depends on the installed versions. WebGPU requires a supported browser and a local server.\n");
        std::string unixRun="#!/bin/sh\nset -e\ncd \"$(dirname \"$0\")\"\n";
        if(!framework && ts) unixRun+=CommandFor(s.runtime,"build")+"\n";
        if(!framework && s.runtime==1) unixRun+="node server.mjs\n";
        else if(!framework && s.runtime==2) unixRun+="bun server.mjs\n";
        else if(!framework && s.runtime==3) unixRun+="deno run --allow-net --allow-read server.mjs\n";
        else unixRun+=CommandFor(s.runtime,"dev")+"\n";
        Put(root,L"pineapple-run.sh",unixRun);
        Put(root,L"pineapple-build.sh","#!/bin/sh\nset -e\ncd \"$(dirname \"$0\")\"\n"+CommandFor(s.runtime,"build")+"\n");
        return true;
    } catch (...) { return false; }
}
