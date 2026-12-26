#include "tools/languages.h"
#include "tools/language_catalog.h"
#include "textio.h"
#include <stdexcept>

namespace fs=std::filesystem;
namespace {
void Put(const fs::path& root,const fs::path& path,const std::string& text) {
    auto dest=root/path; fs::create_directories(dest.parent_path());
    if(!WriteText(dest,text)) throw std::runtime_error("Cannot write language template");
}
void Replace(std::string& s,const std::string& a,const std::string& b) {
    auto p=s.find(a); if(p!=std::string::npos) s.replace(p,a.size(),b);
}
std::string EscapeHtml(const std::string& s) {
    std::string out;
    for(char c:s) {
        if(c=='&') out+="&amp;"; else if(c=='<') out+="&lt;"; else if(c=='>') out+="&gt;";
        else if(c=='"') out+="&quot;"; else out+=c;
    }
    return out;
}
}
std::string MarkupName(const ProjectSettings& s) { return s.markup.empty()?(s.html5?"html5":"html"):s.markup; }
fs::path MarkupFile(const ProjectSettings& s) { auto m=MarkupName(s); return m=="htm"?"index.htm":m=="xhtml"?"index.xhtml":"index.html"; }
std::string FormatMarkup(std::string html,const ProjectSettings& s) {
    auto m=MarkupName(s); if(m=="html5") return html;
    std::string doctype=m=="html3"?"<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 3.2 Final//EN\">":
        m=="xhtml"?"<!DOCTYPE html PUBLIC \"-//W3C//DTD XHTML 1.0 Strict//EN\" \"http://www.w3.org/TR/xhtml1/DTD/xhtml1-strict.dtd\">":
        m=="html4"?"<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.01//EN\" \"http://www.w3.org/TR/html4/strict.dtd\">":
        "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.01 Transitional//EN\" \"http://www.w3.org/TR/html4/loose.dtd\">";
    Replace(html,"<!doctype html>",doctype);
    if(m=="xhtml") {
        Replace(html,"<html lang=\"en\">","<html xmlns=\"http://www.w3.org/1999/xhtml\" xml:lang=\"en\" lang=\"en\">");
        Replace(html,"<meta charset=\"utf-8\">","<meta http-equiv=\"Content-Type\" content=\"text/html; charset=utf-8\" />");
        Replace(html,"<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">","<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\" />");
        Replace(html,"<script defer src=","<script defer=\"defer\" src=");
        for(size_t p=0;(p=html.find("<script src=",p))!=std::string::npos;) {
            const std::string tag="<script type=\"text/javascript\" src=";
            html.replace(p,12,tag); p+=tag.size();
        }
    }
    return html;
}
bool ExtraLanguage(const std::string& l) {
    if(l=="dart" || l=="go" || l=="rescript") return true;
    for(const auto& info:ExtendedLanguages()) if(l==info.name) return true;
    return false;
}
void WriteLanguageProject(const fs::path& root,const ProjectSettings& s) {
    auto lang=s.language;
    for(const auto& info:ExtendedLanguages()) if(lang==info.name) {
        WriteExtendedProject(root,s);
        return;
    }
    std::string html="<!doctype html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><title>"+EscapeHtml(ToUtf8(s.name))+"</title></head>\n<body style=\"background:#000;color:#fff\"><div id=\"app\"></div>\n";
    if(lang=="go") html+="<script src=\"dist/wasm_exec.js\"></script><script src=\"dist/go-loader.js\"></script>\n";
    else if(lang=="rescript") html+="<script type=\"module\" src=\"Code/Main.res.js\"></script>\n";
    else html+="<script defer src=\"dist/main.js\"></script>\n";
    html+="</body></html>\n"; Put(root,MarkupFile(s),FormatMarkup(html,s));
    if(lang=="dart") Put(root,"Code/main.dart","import 'dart:html';\nvoid main() { document.querySelector('#app')?.text = 'Hello from Dart'; }\n");
    if(lang=="go") {
        Put(root,"go.mod","module pineapple.local/game\n\ngo 1.21\n");
        Put(root,"Code/main.go",R"GO(package main
import "syscall/js"
func main() {
    js.Global().Get("document").Call("querySelector", "#app").Set("textContent", "Hello from Go")
    select {}
}
)GO");
    }
    if(lang=="rescript") {
        Put(root,"Code/Main.res","Js.log(\"Hello from ReScript\")\n");
        Put(root,"rescript.json","{\"name\":\"pineapple-game\",\"sources\":[{\"dir\":\"Code\",\"subdirs\":true}],\"package-specs\":{\"module\":\"esmodule\",\"in-source\":true},\"suffix\":\".res.js\"}\n");
    }
    Put(root,"package.json","{\n  \"private\":true,\n  \"type\":\"module\",\n  \"scripts\":{\"build\":\"node tools/build-language.mjs\",\"dev\":\"node tools/serve.mjs\"}"+
        std::string(lang=="rescript"?",\n  \"devDependencies\":{\"rescript\":\"11.1.4\"}":"")+"\n}\n");
    Put(root,"tools/build-language.mjs",R"JS(import { execFileSync } from 'node:child_process';
import { mkdirSync, copyFileSync, existsSync } from 'node:fs';
import path from 'node:path';
mkdirSync('dist', {recursive:true});
const run = (cmd, args, options={}) => execFileSync(cmd, args, {stdio:'inherit', ...options});
)JS"+std::string(lang=="dart"?"run('dart', ['compile','js','-O2','-o','dist/main.js','Code/main.dart']);\n":lang=="go"?R"JS(run('go', ['build','-o','dist/main.wasm','Code/main.go'], {env:{...process.env,GOOS:'js',GOARCH:'wasm'}});
const root = execFileSync('go', ['env','GOROOT'], {encoding:'utf8'}).trim();
const runtime = ['lib/wasm/wasm_exec.js','misc/wasm/wasm_exec.js'].map(p=>path.join(root,p)).find(existsSync);
if (!runtime) throw Error('Go wasm_exec.js not found');
copyFileSync(runtime,'dist/wasm_exec.js');
)JS":"run(process.platform==='win32'?'npx.cmd':'npx', ['--no-install','rescript','build'], {shell:process.platform==='win32'});\n"));
    if(lang=="go") Put(root,"dist/go-loader.js",R"JS(const go = new Go();
WebAssembly.instantiateStreaming(fetch('dist/main.wasm'), go.importObject)
  .then(result => go.run(result.instance)).catch(console.error);
)JS");
    Put(root,"tools/serve.mjs",R"JS(import { createServer } from 'node:http';
import { readFile, stat } from 'node:fs/promises';
import path from 'node:path';
const root=process.cwd(), types={'.html':'text/html','.js':'text/javascript','.wasm':'application/wasm','.css':'text/css'};
createServer(async (req,res)=>{
  try {
    let file=path.resolve(root,'.'+decodeURIComponent(new URL(req.url,'http://localhost').pathname));
    if (file!==root && !file.startsWith(root+path.sep)) throw Error();
    if ((await stat(file)).isDirectory()) file=path.join(file,'index.html');
    res.writeHead(200,{'Content-Type':types[path.extname(file)]||'application/octet-stream'}); res.end(await readFile(file));
  } catch { res.writeHead(404).end(); }
}).listen(5173,'127.0.0.1',()=>console.log('http://127.0.0.1:5173'));
)JS");
    Put(root,"README-LANGUAGE.md","Install Node.js and the selected language compiler. Run npm install, npm run build, then npm run dev. ReScript uses the local npm compiler. Go builds to WebAssembly.\n");
    Put(root,"pineapple-run.cmd","@echo off\r\ncd /d \"%~dp0\"\r\n"+
        std::string(lang=="rescript"?"if not exist node_modules call npm install\r\n":"")+
        "call npm run build\r\nif errorlevel 1 exit /b 1\r\ncall npm run dev\r\n");
    Put(root,"pineapple-run.sh","#!/bin/sh\nset -e\ncd \"$(dirname \"$0\")\"\n"+
        std::string(lang=="rescript"?"npm install\n":"")+"npm run build\nexec npm run dev\n");
}
