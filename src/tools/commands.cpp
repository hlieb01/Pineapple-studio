#include "tools/commands.h"
#include "tools/dependencies.h"
#include "packages/pal.h"
#include "shaders/graph.h"
#include "tools/languages.h"
#include "tools/language_catalog.h"
#include "project.h"
#include "textio.h"
#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>

namespace fs=std::filesystem;
std::vector<std::string> SplitCommand(const std::string& line) {
    std::vector<std::string> out; std::string word; char quote=0; bool started=false;
    for(char c:line) {
        if(quote) { if(c==quote) quote=0; else word+=c; }
        else if(c=='\'' || c=='"') { quote=c; started=true; }
        else if(std::isspace((unsigned char)c)) { if(started || !word.empty()) { out.push_back(word); word.clear(); started=false; } }
        else { word+=c; started=true; }
    }
    if(quote) throw std::runtime_error("Unclosed quote");
    if(started || !word.empty()) out.push_back(word); return out;
}
void ImportFont(const fs::path& root,const fs::path& source) {
    auto ext=source.extension().u8string(); std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return (char)std::tolower(c);});
    if(ext!=".ttf" && ext!=".otf") throw std::runtime_error("Choose a .ttf or .otf font");
    auto dest=root/"assets"/"fonts"/source.filename(); fs::create_directories(dest.parent_path());
    if(!fs::copy_file(source,dest,fs::copy_options::none)) throw std::runtime_error("Cannot copy font");
}
std::string RunPineappleCommand(const std::vector<std::string>& a,const fs::path& root) {
    try {
        if(a.empty()) return "";
        if(a[0]=="help") return "help | pwd | project info <file> | project new <parent> <name> <language> <markup> | project validate <language> <runtime> [--three]\n"
            "pal languages | pal init <folder> <language> | pal pack <folder> <archive> | pal unpack <archive> <folder> | pal inspect <archive>\n"
            "deps list | deps add <name> <cdn|local|npm|yarn|pnpm|npx> <url|path|spec> <script|module|css|wasm|tool> | deps remove <index>\n"
            "shader new <.jam> | shader compile <.jam> <.wgsl|.fsh|.vsh> | shader import <.fsh> <.jam> | font add <file>";
        if(a[0]=="pwd") return root.u8string();
        auto path=[&](size_t i) { auto p=fs::u8path(a.at(i)); return p.is_absolute()?p:root/p; };
        if(a[0]=="project" && (a.size()==4 || a.size()==5) && a[1]=="validate") {
            if(a.size()==5 && a[4]!="--three") throw std::runtime_error("Unknown validation option");
            auto error=ValidateLanguageRuntime(a[2],a[3],a.size()==5);
            return error.empty()?"Language and runtime are compatible":"Error: "+error;
        }
        if(a[0]=="project" && a.size()==3 && a[1]=="info") {
            ProjectSettings s; auto err=LoadProject(path(2),s); if(!err.empty()) return "Error: "+ToUtf8(err);
            return ToUtf8(s.name)+" / "+MarkupName(s)+" / "+(s.language.empty()?(s.typescript?"typescript":"javascript"):s.language);
        }
        if(a[0]=="project" && a.size()==6 && a[1]=="new") {
            ProjectSettings s; s.name=FromUtf8(a[3]); s.language=a[4];
            if(s.language=="js") s.language="javascript"; if(s.language=="ts") s.language="typescript";
            s.typescript=s.language=="typescript"; s.markup=a[5]; s.html5=s.markup=="html5";
            fs::path file; auto err=CreateProject(path(2),s,file); return err.empty()?"Created "+file.u8string():"Error: "+ToUtf8(err);
        }
        if(a[0]=="pal" && a.size()>=3) {
            if(a[1]=="init" && a.size()==4) { InitPal(path(2),a[3]); return "Package initialized"; }
            if(a[1]=="pack" && a.size()==4) { PackPal(path(2),path(3)); return "Package created"; }
            if(a[1]=="unpack" && a.size()==4) { UnpackPal(path(2),path(3)); return "Package extracted"; }
            if(a[1]=="inspect" && a.size()==3) return InspectPal(path(2));
        }
        if(a[0]=="pal" && a.size()==2 && a[1]=="languages") {
            std::string list;
            for(const auto& l:LanguageCatalog()) if(*l.packageExtension)
                list+=std::string(l.name)+"  "+l.packageExtension+"  "+l.runtime+"\n";
            return list;
        }
        if(a[0]=="deps" && a.size()>=2) {
            if(a[1]=="list" && a.size()==2) { std::string s; auto entries=LoadLibraries(root);
                for(size_t i=0;i<entries.size();++i) s+=std::to_string(i)+"  "+entries[i].name+"  "+entries[i].source+"  "+entries[i].location+"\n";
                return s.empty()?"No libraries":s; }
            if(a[1]=="add" && a.size()==6) { AddLibrary(root,{a[2],a[3],a[4],a[5]}); return "Library added"; }
            if(a[1]=="remove" && a.size()==3) { RemoveLibrary(root,std::stoull(a[2])); return "Library removed"; }
        }
        if(a[0]=="shader" && a.size()>=3) {
            if(a[1]=="new" && a.size()==3) { if(fs::exists(path(2))) throw std::runtime_error("File exists");
                if(!WriteText(path(2),SaveGraph(DefaultGraph()))) throw std::runtime_error("Cannot write graph"); return "Graph created"; }
            if(a[1]=="compile" && a.size()==4) { auto g=ReadGraph(ReadText(path(2))); auto ext=path(3).extension().u8string();
                if(ext!=".wgsl" && ext!=".fsh" && ext!=".frag" && ext!=".glsl" && ext!=".vsh" && ext!=".vert") throw std::runtime_error("Use .wgsl, .fsh, .vsh, .frag or .glsl");
                if(!WriteText(path(3),ext==".wgsl"?GraphWgsl(g):(ext==".vsh" || ext==".vert")?GraphGlslVertex():GraphGlsl(g))) throw std::runtime_error("Cannot write shader"); return "Shader compiled"; }
            if(a[1]=="import" && a.size()==4) { auto g=ImportGlsl(ReadText(path(2)));
                if(!WriteText(path(3),SaveGraph(g))) throw std::runtime_error("Cannot write graph"); return "Graph imported"; }
        }
        if(a[0]=="font" && a.size()==3 && a[1]=="add") { ImportFont(root,path(2)); return "Font imported"; }
        return "Unknown command or arguments. Type help.";
    } catch(const std::exception& e) { return std::string("Error: ")+e.what(); }
}
