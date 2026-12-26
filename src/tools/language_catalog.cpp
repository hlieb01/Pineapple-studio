#include "tools/language_catalog.h"
#include "textio.h"
#include <algorithm>
#include <map>
#include <stdexcept>

namespace fs=std::filesystem;
const std::vector<LanguageInfo>& ExtendedLanguages() {
    static const std::vector<LanguageInfo> languages={
        {"ruby",".palrb","Code/main.rb","ruby","puts 'Hello from Ruby'\n"},
        {"rust",".palrs","Code/lib.rs","wasm","#[no_mangle]\npub extern \"C\" fn pal_start() -> i32 { 42 }\n"},
        {"kotlin",".palkt","Code/Main.kt","jvm","fun main() { println(\"Hello from Kotlin\") }\n"},
        {"angelscript",".palas","Code/main.as","angelscript","void main() { print(42); }\n"},
        {"cpp",".palcpp","Code/main.cpp","emscripten","#include <emscripten/emscripten.h>\nextern \"C\" EMSCRIPTEN_KEEPALIVE int pal_start() { return 42; }\n"},
        {"fsharp",".palfs","Code/Main.fs","dotnet","printfn \"Hello from F#\"\n"},
        {"lua",".pallua","Code/main.lua","lua","print('Hello from Lua')\n"},
        {"perl",".palpl","Code/main.pl","perl","print \"Hello from Perl\\n\";\n"},
        {"php",".palphp","Code/main.php","php","<?php echo \"Hello from PHP\\n\";\n"},
        {"python",".palpy","Code/main.py","python","def on_load(api):\n    print('Hello from Python mod')\n\ndef on_tick(dt):\n    pass\n\ndef on_event(event):\n    pass\n"}
    };
    return languages;
}
const std::vector<LanguageInfo>& LanguageCatalog() {
    static const std::vector<LanguageInfo> languages=[] {
        std::vector<LanguageInfo> result={
            {"javascript",".paljs","Code/main.js","browser","console.log('Hello from JavaScript');\n"},
            {"typescript",".palts","Code/main.ts","browser","console.log('Hello from TypeScript');\n"},
            {"go",".palgo","Code/main.go","wasm","package main\nfunc main() {}\n"},
            {"rescript",".palrescr","Code/Main.res","javascript","Js.log(\"Hello from ReScript\")\n"},
            {"dart","","Code/main.dart","javascript","void main() {}\n"}
        };
        const auto& more=ExtendedLanguages();
        result.insert(result.end(),more.begin(),more.end());
        return result;
    }();
    return languages;
}
const LanguageInfo* FindLanguage(const std::string& name) {
    for(const auto& l:LanguageCatalog()) if(name==l.name || (!name.empty() && name==l.packageExtension)) return &l;
    return nullptr;
}
const std::vector<std::string>& ProjectLanguages() {
    static const std::vector<std::string> names=[] {
        std::vector<std::string> list={"typescript","javascript","dart","rescript","go"};
        for(const auto& l:ExtendedLanguages()) list.push_back(l.name);
        return list;
    }();
    return names;
}
std::string LanguageLabel(const std::string& name) {
    if(name=="cpp") return "C++";
    if(name=="fsharp") return "F#";
    if(name=="typescript") return "TypeScript";
    if(name=="javascript") return "JavaScript";
    if(name=="rescript") return "ReScript";
    std::string label=name;
    if(!label.empty() && label[0]>='a' && label[0]<='z') label[0]-='a'-'A';
    return label;
}
std::string ValidateLanguageRuntime(const std::string& language,const std::string& runtime,bool three) {
    static const std::map<std::string,std::vector<std::string>> combinations={
        {"javascript",{"browser","node","bun","deno"}},{"typescript",{"browser","node","bun","deno"}},
        {"dart",{"javascript"}},{"go",{"wasm"}},{"rescript",{"javascript"}},
        {"rust",{"wasm"}},{"cpp",{"emscripten"}},{"kotlin",{"jvm"}},
        {"angelscript",{"angelscript"}},{"ruby",{"ruby"}},{"lua",{"lua"}},
        {"fsharp",{"dotnet","fable"}},{"perl",{"perl"}},{"php",{"php"}},{"python",{"python"}}
    };
    auto it=combinations.find(language);
    if(it==combinations.end()) return "Unknown language";
    if(std::find(it->second.begin(),it->second.end(),runtime)==it->second.end())
        return "Runtime "+runtime+" is incompatible with "+language;
    if(three && language!="javascript" && language!="typescript" && language!="rescript")
        return "Three.js requires a JavaScript-compatible project";
    return {};
}
namespace {
void Put(const fs::path& root,const fs::path& name,const std::string& data) {
    auto path=root/name;
    fs::create_directories(path.parent_path());
    if(!WriteText(path,data)) throw std::runtime_error("Cannot write language template");
}
}
void WriteExtendedProject(const fs::path& root,const ProjectSettings& settings) {
    const auto* info=FindLanguage(settings.language);
    if(!info) throw std::runtime_error("Unknown language");
    const std::string lang=info->name;
    Put(root,info->entry,info->example);
    Put(root,"index.html",R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><title>Pineapple project</title></head>
<body style="background:#000;color:#fff"><pre id="app">Loading…</pre>
<script type="module" src="tools/preview.js"></script></body></html>
)HTML");
    Put(root,"package.json",std::string(R"JSON({
  "private": true,
  "type": "module",
  "scripts": {
    "build": "node tools/build-language.mjs",
    "start": "node tools/build-language.mjs --run",
    "dev": "node tools/serve.mjs")JSON")+
        (lang=="fsharp"?R"JSON(,
    "build:web": "dotnet fable Game.Fable.fsproj --outDir dist/fable",
    "build:ts": "dotnet fable Game.Fable.fsproj --lang typescript --outDir dist/fable-ts")JSON":"")+
        R"JSON(
  }
}
)JSON");
    Put(root,"tools/language.json","{\"language\":\""+lang+"\",\"entry\":\""+info->entry+"\",\"runtime\":\""+info->runtime+"\"}\n");
    Put(root,"tools/build-language.mjs",R"JS(import { spawnSync } from 'node:child_process';
import { mkdirSync, copyFileSync, readFileSync } from 'node:fs';
const {language, entry} = JSON.parse(readFileSync('tools/language.json','utf8'));
const run = (command,args) => {
  const result = spawnSync(command,args,{stdio:'inherit',shell:process.platform==='win32' && command.endsWith('.bat')});
  if(result.error) throw Error(command+' is unavailable: '+result.error.message);
  if(result.status!==0) throw Error(command+' exited with '+result.status);
};
const execute=process.argv.includes('--run');
mkdirSync('dist',{recursive:true});
switch(language) {
  case 'rust':
    if(execute) throw Error('Use npm run dev to preview the WebAssembly module');
    run('cargo',['build','--manifest-path','Cargo.toml','--target','wasm32-unknown-unknown','--release']);
    copyFileSync('target/wasm32-unknown-unknown/release/pineapple_game.wasm','dist/main.wasm');
    break;
  case 'cpp':
    if(execute) throw Error('Use npm run dev to preview the WebAssembly module');
    run(process.platform==='win32'?'em++.bat':'em++',[entry,'-O2','--no-entry','-sMODULARIZE=1','-sEXPORT_ES6=1','-o','dist/game.js']);
    break;
  case 'kotlin':
    run(process.platform==='win32'?'kotlinc.bat':'kotlinc',[entry,'-include-runtime','-d','dist/game.jar']);
    if(execute) run('java',['-jar','dist/game.jar']);
    break;
  case 'fsharp':
    run('dotnet',['build','Game.fsproj','-o','dist/dotnet']);
    if(execute) run('dotnet',['dist/dotnet/Game.dll']);
    break;
  default: {
    const commands={ruby:process.env.PINEAPPLE_RUBY||'ruby',angelscript:'PineappleScript',lua:'PineappleLua',perl:'perl',php:'php',python:'python'};
    if(!commands[language]) throw Error('Unknown language');
    if(execute) run(commands[language],[entry]);
    else console.log('Source project ready. Run npm start with '+commands[language]+' installed.');
  }
}
)JS");
    Put(root,"tools/preview.js",R"JS(const app=document.querySelector('#app');
const config=await (await fetch('tools/language.json')).json();
try {
  if(config.language==='rust') {
    const {instance}=await WebAssembly.instantiate(await (await fetch('dist/main.wasm')).arrayBuffer(),{});
    app.textContent='Rust WebAssembly: '+instance.exports.pal_start();
  } else if(config.language==='cpp') {
    const {default:create}=await import('../dist/game.js');
    const module=await create();
    app.textContent='C++ WebAssembly: '+module._pal_start();
  } else if(config.language==='fsharp') {
    await import('../dist/fable/Main.js');
    app.textContent='F# / Fable module loaded. See the browser console.';
  } else {
    app.textContent='Native project ('+config.runtime+'). Run npm start in the project directory.';
  }
} catch(error) { app.textContent='Build the project first. '+error.message; }
)JS");
    Put(root,"tools/serve.mjs",R"JS(import { createServer } from 'node:http';
import { readFile, stat } from 'node:fs/promises';
import path from 'node:path';
const root=process.cwd(), types={'.html':'text/html','.js':'text/javascript','.json':'application/json','.wasm':'application/wasm'};
createServer(async(req,res)=>{
  try {
    let file=path.resolve(root,'.'+decodeURIComponent(new URL(req.url,'http://localhost').pathname));
    if(file!==root && !file.startsWith(root+path.sep)) throw Error();
    if((await stat(file)).isDirectory()) file=path.join(file,'index.html');
    res.writeHead(200,{'Content-Type':types[path.extname(file)]||'application/octet-stream'});
    res.end(await readFile(file));
  } catch { res.writeHead(404).end(); }
}).listen(5173,'127.0.0.1',()=>console.log('http://127.0.0.1:5173'));
)JS");
    if(lang=="rust") Put(root,"Cargo.toml",R"TOML([package]
name = "pineapple_game"
version = "0.1.0"
edition = "2021"
[lib]
path = "Code/lib.rs"
crate-type = ["cdylib"]
)TOML");
    if(lang=="fsharp") Put(root,"Game.fsproj",R"XML(<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup><OutputType>Exe</OutputType><TargetFramework>net8.0</TargetFramework></PropertyGroup>
  <ItemGroup><Compile Include="Code/Main.fs" /></ItemGroup>
</Project>
)XML");
    if(lang=="fsharp") Put(root,"Game.Fable.fsproj",R"XML(<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup><TargetFramework>net8.0</TargetFramework></PropertyGroup>
  <ItemGroup><Compile Include="Code/Main.fs" /></ItemGroup>
  <ItemGroup><PackageReference Include="Fable.Core" Version="4.*" /></ItemGroup>
</Project>
)XML");
    Put(root,"README-LANGUAGE.md",std::string("# ")+lang+"\n\nRun commands from the project directory. Install Node.js for the helper scripts.\n\n"+
        "Runtime: "+info->runtime+".\n\n"+
        (lang=="rust"?"Install Rust and run rustup target add wasm32-unknown-unknown, then npm run build and npm run dev.\n":
         lang=="cpp"?"Install and activate Emscripten, then run npm run build and npm run dev.\n":
         lang=="kotlin"?"Install a JDK and Kotlin compiler. Run npm start.\n":
         lang=="fsharp"?"Install the .NET 8 SDK. Run npm start for .NET. For browser output run dotnet new tool-manifest, dotnet tool install fable, dotnet tool restore, then npm run build:web and npm run dev. The build:ts script emits TypeScript.\n":
         lang=="angelscript"?"Put the bundled PineappleScript executable on PATH. Run npm start.\n":
         lang=="lua"?"Put the bundled PineappleLua executable on PATH. Run npm start.\n":
         lang=="ruby"?"Install Ruby or mruby. Set PINEAPPLE_RUBY to the executable name to use mruby. Run npm start.\n":
         "Install the corresponding interpreter and run npm start.\n"));
}
