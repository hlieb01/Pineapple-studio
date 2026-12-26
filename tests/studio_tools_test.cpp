#include "data/json5.h"
#include "packages/pal.h"
#include "project.h"
#include "shaders/graph.h"
#include "textio.h"
#include "textures/image.h"
#include "tools/dependencies.h"
#include "tools/commands.h"
#include "tools/language_catalog.h"
#include "ui_layout.h"
#include <chrono>
#include <iostream>
#include <stdexcept>

namespace fs=std::filesystem;
#define CHECK(x) do { if(!(x)) throw std::runtime_error("Check failed at line "+std::to_string(__LINE__)+": " #x); } while(false)
int main(int argc,char** argv) {
    try {
        CHECK(argc==2);
        auto root=fs::path(argv[1])/std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        fs::create_directories(root);
        std::vector<uint32_t> colors={0x123456,0xffffff,0x000000,0x22aa55}, decoded;
        int width=0,height=0;
        CHECK(WriteTexture(root/"test.png",2,2,colors));
        CHECK(ReadTexture(root/"test.png",width,height,decoded) && width==2 && height==2 && decoded==colors);
        auto json=ParseJson5("{ // comment\n name:'Pineapple', count:0x10, list:[true, 'x',], }");
        CHECK(json.At("name").String()=="Pineapple" && json.At("count").Number()==16);
        CHECK(ParseJson5(WriteJson5(json)).At("list").Items().size()==2);
        UiLayout ui; UiElement button; button.type="button"; button.anchor="bottom-right"; button.x=-200; button.y=-90;
        ui.elements.push_back(button); auto restored=ReadUiLayout(SaveUiLayout(ui));
        CHECK(restored.elements.size()==1 && restored.elements[0].anchor=="bottom-right");
        float ax=0,ay=0; UiAnchor(restored.elements[0].anchor,1280,720,ax,ay);
        CHECK(ax==1280 && ay==720);
        CHECK(!ValidateLanguageRuntime("go","deno").empty());
        CHECK(!ValidateLanguageRuntime("dart","javascript",true).empty());
        CHECK(ValidateLanguageRuntime("rust","wasm").empty());
        int i=0;
        for(const auto& language:LanguageCatalog()) {
            if(!*language.packageExtension) continue;
            auto folder=root/("pkg"+std::to_string(i)), archive=root/("pkg"+std::to_string(i)+language.packageExtension);
            auto unpacked=root/("unpacked"+std::to_string(i));
            InitPal(folder,language.name); PackPal(folder,archive);
            CHECK(!InspectPal(archive).empty()); UnpackPal(archive,unpacked);
            CHECK(ReadText(folder/"manifest.json5")==ReadText(unpacked/"manifest.json5"));
            CHECK(ParseJson5(ReadText(folder/"manifest.json5")).At("runtime").String()==language.runtime);
            CHECK(fs::is_directory(unpacked/"ASsembly") && fs::is_directory(unpacked/"prefabs"));
            ++i;
        }
        auto g=ReadGraph(SaveGraph(DefaultGraph()));
        CHECK(GraphWgsl(g).find("fs_main")!=std::string::npos);
        CHECK(GraphGlsl(g).find("fragColor")!=std::string::npos);
        CHECK(ImportGlsl("#version 330\nvoid main(){ gl_FragColor=vec4(1.0,0.5,0.0,1.0); }").nodes.size()==1);
        g.nodes[0].type="add"; g.nodes[0].a=g.output;
        bool cycle=false; try { GraphWgsl(g); } catch(const std::exception&) { cycle=true; } CHECK(cycle);
        auto project=root/"projects"; fs::create_directories(project);
        ProjectSettings s; s.name=L"Legacy"; s.markup="xhtml"; s.html5=false;
        fs::path file; CHECK(CreateProject(project,s,file).empty());
        ProjectSettings loaded; CHECK(LoadProject(file,loaded).empty() && loaded.markup=="xhtml");
        CHECK(ReadText(file.parent_path()/"index.xhtml").find("xmlns=")!=std::string::npos);
        auto p=file.parent_path();
        AddLibrary(p,{"lodash","cdn","https://cdnjs.cloudflare.com/ajax/libs/lodash.js/4.17.21/lodash.min.js","script"});
        AddLibrary(p,{"three","pnpm","three@0.182.0","module"});
        AddLibrary(p,{"tool","npx","typescript@5.8.3","tool"});
        CHECK(LoadLibraries(p).size()==3 && fs::exists(p/"package.json"));
        CHECK(ParseJson5(ReadText(p/"package.json")).At("dependencies").At("three").String()=="0.182.0");
        RemoveLibrary(p,2); CHECK(LoadLibraries(p).size()==2);
        CHECK(WriteText(p/"local.js","console.log('local');\n"));
        AddLibrary(p,{"local","local","local.js","script"});
        CHECK(fs::is_regular_file(p/"pineapple-libs"/"library-0.js"));
        CHECK(LoadLibraries(p).size()==3);
        CHECK(RunPineappleCommand(SplitCommand("deps list"),p).find("three")!=std::string::npos);
        for(const auto& language:ProjectLanguages()) {
            if(language=="typescript" || language=="javascript") continue;
            ProjectSettings extra; extra.name=FromUtf8(language); extra.language=language;
            CHECK(CreateProject(project,extra,file).empty());
            CHECK(LoadProject(file,loaded).empty() && loaded.language==language);
            CHECK(fs::exists(file.parent_path()/"tools/build-language.mjs"));
            CHECK(ParseJson5(ReadText(file.parent_path()/"package.json")).At("scripts").At("build").String().size()>0);
            if(auto info=FindLanguage(language); info && *info->packageExtension)
                CHECK(fs::is_regular_file(file.parent_path()/info->entry));
        }
        std::cout << "Studio tools checks passed.\n";
        return 0;
    } catch(const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
