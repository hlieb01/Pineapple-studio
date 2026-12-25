#include "data/json5.h"
#include "packages/pal.h"
#include "project.h"
#include "shaders/graph.h"
#include "textio.h"
#include "textures/image.h"
#include "tools/dependencies.h"
#include "tools/commands.h"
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
        const char* languages[]={"js","ts","go","rescript"};
        const char* extensions[]={".paljs",".palts",".palgo",".palrescr"};
        for(int i=0;i<4;++i) {
            auto folder=root/("pkg"+std::to_string(i)), archive=root/("pkg"+std::to_string(i)+extensions[i]);
            auto unpacked=root/("unpacked"+std::to_string(i));
            InitPal(folder,languages[i]); PackPal(folder,archive);
            CHECK(!InspectPal(archive).empty()); UnpackPal(archive,unpacked);
            CHECK(ReadText(folder/"manifest.json5")==ReadText(unpacked/"manifest.json5"));
            CHECK(fs::is_directory(unpacked/"ASsembly") && fs::is_directory(unpacked/"prefabs"));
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
        CHECK(RunPineappleCommand(SplitCommand("deps list"),p).find("three")!=std::string::npos);
        for(auto language:{"dart","go","rescript"}) {
            ProjectSettings extra; extra.name=FromUtf8(language); extra.language=language;
            CHECK(CreateProject(project,extra,file).empty());
            CHECK(LoadProject(file,loaded).empty() && loaded.language==language);
            CHECK(fs::exists(file.parent_path()/"tools/build-language.mjs"));
        }
        std::cout << "Studio tools checks passed.\n";
        return 0;
    } catch(const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
