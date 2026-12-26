#include "editor/sdl_webgpu.h"
#include "project.h"
#include "tools/language_catalog.h"
#include "editor/ui/mini_ide.h"
#include "scene.h"
#include "paint.h"
#include "gpu_preview.h"
#include "textio.h"
#include "studio_tools.h"
#include "editor/sdl_layout_window.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_wgpu.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <locale>
#include <iostream>
#include <vector>

namespace fs=std::filesystem;
namespace {
template<size_t N> void Put(std::array<char,N>& dst,const std::string& s) {
    size_t n=std::min(N-1,s.size()); std::memcpy(dst.data(),s.data(),n); dst[n]=0;
}
fs::path Path(const char* s) { return fs::u8path(s); }
std::string Name(const fs::path& p) { return p.u8string(); }
struct Studio {
    fs::path root,project,sceneFile,editFile;
    std::vector<SceneObject> objects;
    std::vector<std::vector<SceneObject>> history;
    bool openLayout=false;
    int selected=-1,vertex=0;
    bool vertices=false,shaderWindow=false,preview=false,focusScene=false;
    StudioCamera camera;
    StudioViewport viewport;
    std::array<char,1024> folder{},projectPath{},projectName{},filePath{},importPath{},scenePath{};
    std::array<char,262144> code{},shader{};
    PaintImage paint;
    std::array<float,3> brush{.2f,.75f,.45f};
    int radius=2,lastX=-1,lastY=-1;
    std::string status,previewCode;
    int runtime=0,framework=0,language=0,markup=1;
    bool webgpu=false;
    Studio() {
        const char* home=std::getenv("HOME"); Put(folder,home?home:"."); Put(projectName,"MyGame");
        Put(shader,DefaultShader()); paint.Reset(64,64);
    }
    void Open(const fs::path& file) {
        ProjectSettings settings; auto err=LoadProject(file,settings);
        if(!err.empty()) { status=ToUtf8(err); return; }
        project=file; root=file.parent_path(); sceneFile=root/"scene.pine-scene";
        Put(projectPath,Name(file)); Put(scenePath,Name(sceneFile));
        objects.clear(); history.clear(); selected=-1; editFile.clear(); preview=false;
        if(fs::exists(sceneFile)) ReadScene(sceneFile,objects);
        if(!objects.empty()) selected=0;
        status="Project opened";
    }
    void Create() {
        const auto& languages=ProjectLanguages();
        const char* markups[]={"html","html5","htm","xhtml","html3","html4"};
        ProjectSettings s; s.name=FromUtf8(projectName.data()); s.typescript=language==0;
        s.language=languages[language]; s.markup=markups[markup]; s.html5=markup==1;
        s.runtime=runtime; s.framework=runtime?framework:0; s.webgpu=webgpu && runtime!=0;
        fs::path file; auto err=CreateProject(Path(folder.data()),s,file);
        if(!err.empty()) status=ToUtf8(err); else Open(file);
    }
    void Add(Mesh mesh,const wchar_t* name) {
        SceneObject o; o.name=name; o.mesh=std::move(mesh);
        if(selected>=0 && selected<(int)objects.size()) o.position.x=objects[selected].position.x+2.5;
        objects.push_back(std::move(o)); selected=(int)objects.size()-1; vertex=0;
    }
    void SaveSceneNow() {
        if(root.empty()) return;
        if(sceneFile.empty()) sceneFile=root/"scene.pine-scene";
        status=SaveScene(sceneFile,objects)?"Scene saved":"Cannot save scene";
    }
    void Remember() {
        if(history.size()>=40) history.erase(history.begin());
        history.push_back(objects);
    }
    void Undo() {
        if(history.empty()) { status="Nothing to undo"; return; }
        objects=std::move(history.back()); history.pop_back();
        selected=objects.empty()?-1:std::clamp(selected,0,(int)objects.size()-1); status="Scene change undone";
    }
    void ProjectPanel() {
        ImGui::TextUnformatted("Create project");
        ImGui::InputText("Parent folder",folder.data(),folder.size());
        ImGui::InputText("Name",projectName.data(),projectName.size());
        std::vector<std::string> labels;
        for(const auto& name:ProjectLanguages()) labels.push_back(LanguageLabel(name));
        std::vector<const char*> languages;
        for(const auto& label:labels) languages.push_back(label.c_str());
        const char* markups[]={"HTML","HTML5","HTM","XHTML 1.0","HTML 3.2","HTML 4.01"};
        if(ImGui::Combo("Language",&language,languages.data(),(int)languages.size()) && language>=2) { markup=1; runtime=framework=0; webgpu=false; }
        if(ImGui::Combo("Markup",&markup,markups,6) && markup!=1) { runtime=framework=0; webgpu=false; }
        const char* runtimes[]={"Browser","Node.js","Bun","Deno"};
        const char* frameworks[]={"Vanilla","React","Next.js"};
        if(language<2 && markup==1) {
            ImGui::Combo("Runtime",&runtime,runtimes,4);
            if(runtime) { ImGui::Combo("Framework",&framework,frameworks,3); ImGui::Checkbox("WebGPU export",&webgpu); }
        }
        if(ImGui::Button("Create")) { if(!runtime) framework=0; Create(); }
        ImGui::Separator(); ImGui::TextUnformatted("Open .pineapple project");
        ImGui::InputText("Project file",projectPath.data(),projectPath.size());
        if(ImGui::Button("Open project")) Open(Path(projectPath.data()));
        if(!root.empty()) ImGui::TextWrapped("%s",Name(root).c_str());
    }
    ImVec2 ProjectPoint(Vec3 v,ImVec2 center,float k) {
        double x=v.x*std::cos(camera.yaw)-v.z*std::sin(camera.yaw);
        double z=v.x*std::sin(camera.yaw)+v.z*std::cos(camera.yaw);
        double y=v.y*std::cos(camera.pitch)-z*std::sin(camera.pitch);
        return {center.x+(float)(x*k),center.y-(float)(y*k)};
    }
    void ScenePanel() {
        if(root.empty()) { ImGui::TextUnformatted("Open a project first"); return; }
        if(ImGui::Button("Open Scene Layout Maker")) openLayout=true;
        ImGui::Separator();
        if(ImGui::Button("Cube")) Add(MakeCube(),L"Cube");
        ImGui::SameLine(); if(ImGui::Button("Sphere")) Add(MakeSphere(),L"Sphere");
        ImGui::SameLine(); if(ImGui::Button("Plane")) Add(MakePlane(),L"Plane");
        ImGui::SameLine(); if(ImGui::Button("Delete") && selected>=0 && selected<(int)objects.size()) {
            objects.erase(objects.begin()+selected); selected=-1;
        }
        ImGui::SameLine(); if(ImGui::Button("Save scene")) SaveSceneNow();
        ImGui::SameLine(); if(ImGui::Button("WGSL")) shaderWindow=!shaderWindow;
        ImGui::SameLine(); if(ImGui::Checkbox("Preview",&preview)) previewCode=preview?shader.data():"";
        float height=ImGui::GetContentRegionAvail().y;
        ImGui::BeginChild("Hierarchy",ImVec2(170,height),ImGuiChildFlags_Borders);
        for(size_t i=0;i<objects.size();++i) {
            ImGui::PushID((int)i); auto name=ToUtf8(objects[i].name);
            if(ImGui::Selectable(name.c_str(),selected==(int)i)) { selected=(int)i; vertex=0; }
            ImGui::PopID();
        }
        ImGui::EndChild(); ImGui::SameLine();
        float width=std::max(100.f,ImGui::GetContentRegionAvail().x-245-ImGui::GetStyle().ItemSpacing.x);
        ImGui::BeginChild("Viewport",ImVec2(width,height),ImGuiChildFlags_Borders,ImGuiWindowFlags_NoBackground);
        auto size=ImGui::GetContentRegionAvail();
        if(size.x>1 && size.y>1) {
            ImGui::InvisibleButton("scene",size,ImGuiButtonFlags_MouseButtonLeft|ImGuiButtonFlags_MouseButtonRight);
            auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
            auto pos=ImGui::GetMainViewport()->Pos; auto scale=ImGui::GetIO().DisplayFramebufferScale;
            viewport={(a.x-pos.x)*scale.x,(a.y-pos.y)*scale.y,size.x*scale.x,size.y*scale.y};
            auto& io=ImGui::GetIO();
            if(ImGui::IsItemHovered()) camera.zoom=std::clamp(camera.zoom*std::pow(1.15,(double)io.MouseWheel),.1,8.0);
            if(ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
                camera.yaw+=io.MouseDelta.x*.01; camera.pitch=std::clamp(camera.pitch+io.MouseDelta.y*.01,-1.5,1.5);
            }
            ImVec2 center{(a.x+b.x)/2,(a.y+b.y)/2}; float k=std::min(size.x,size.y)*.15f*(float)camera.zoom;
            if(!preview && ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                float best=45*45; int hit=-1,vi=0;
                for(size_t i=0;i<objects.size();++i) {
                    if(vertices && selected!=(int)i) continue;
                    const auto& o=objects[i]; double c=std::cos(o.rotation),s=std::sin(o.rotation);
                    for(size_t j=0;j<o.mesh.vertices.size();++j) {
                        auto v=o.mesh.vertices[j]; Vec3 w{o.position.x+(v.x*c-v.z*s)*o.scale,o.position.y+v.y*o.scale,o.position.z+(v.x*s+v.z*c)*o.scale};
                        auto p=ProjectPoint(w,center,k); float dx=p.x-io.MousePos.x,dy=p.y-io.MousePos.y,d=dx*dx+dy*dy;
                        if(d<best) { best=d; hit=(int)i; vi=(int)j; }
                    }
                }
                if(hit>=0) { selected=hit; vertex=vi; }
            }
        }
        ImGui::EndChild(); ImGui::SameLine();
        ImGui::BeginChild("Inspector",ImVec2(0,height),ImGuiChildFlags_Borders);
        if(selected>=0 && selected<(int)objects.size()) {
            auto& o=objects[selected]; ImGui::TextUnformatted(ToUtf8(o.name).c_str());
            double p[]={o.position.x,o.position.y,o.position.z};
            if(ImGui::DragScalarN("Position",ImGuiDataType_Double,p,3,.05f)) o.position={p[0],p[1],p[2]};
            if(ImGui::DragScalar("Rotation",ImGuiDataType_Double,&o.rotation,.01f)) {}
            if(ImGui::DragScalar("Scale",ImGuiDataType_Double,&o.scale,.02f)) o.scale=std::clamp(o.scale,.01,1000.0);
            ImGui::Checkbox("Vertices",&vertices);
            if(vertices && !o.mesh.vertices.empty()) {
                vertex=std::clamp(vertex,0,(int)o.mesh.vertices.size()-1);
                ImGui::SliderInt("Vertex",&vertex,0,(int)o.mesh.vertices.size()-1);
                auto& v=o.mesh.vertices[vertex]; double p[]={v.x,v.y,v.z};
                if(ImGui::DragScalarN("Local",ImGuiDataType_Double,p,3,.02f)) v={p[0],p[1],p[2]};
            }
            if(ImGui::Button("Assign WGSL")) o.shader=Path("shaders/basic.wgsl");
            if(!o.shader.empty()) ImGui::TextWrapped("%s",Name(o.shader).c_str());
        }
        ImGui::EndChild();
    }
    void ShaderPanel() {
        if(!shaderWindow) return;
        if(ImGui::Begin("WGSL editor",&shaderWindow)) {
            if(ImGui::Button("Save basic.wgsl") && !root.empty()) {
                fs::create_directories(root/"shaders"); status=WriteText(root/"shaders/basic.wgsl",shader.data())?"Shader saved":"Cannot save shader";
            }
            ImGui::SameLine(); if(ImGui::Button("Apply preview")) { preview=true; previewCode=shader.data(); }
            ImGui::SameLine(); if(ImGui::Button("Stop preview")) { preview=false; previewCode.clear(); }
            ImGui::InputTextMultiline("##wgsl",shader.data(),shader.size(),ImGui::GetContentRegionAvail());
        }
        ImGui::End();
    }
    void AssetsPanel() {
        if(root.empty()) return;
        auto dir=root/"assets"; fs::create_directories(dir);
        ImGui::InputText("Import path",importPath.data(),importPath.size());
        if(ImGui::Button("Copy to assets")) {
            auto src=Path(importPath.data()); std::error_code ec;
            bool ok=fs::is_regular_file(src,ec) && fs::copy_file(src,dir/src.filename(),fs::copy_options::none,ec);
            status=ok?"Asset imported":"Import failed or file exists";
        }
        for(const auto& e:fs::directory_iterator(dir)) if(e.is_regular_file()) {
            auto p=e.path(); ImGui::PushID(Name(p).c_str()); ImGui::TextUnformatted(Name(p.filename()).c_str());
            if(p.extension()==".obj" || p.extension()==".OBJ") {
                ImGui::SameLine(); if(ImGui::SmallButton("Add to scene")) { Mesh mesh; if(ReadObj(p,mesh)) Add(std::move(mesh),L"Model"); else status="Cannot read OBJ"; }
            } else if(p.extension()==".bmp" || p.extension()==".BMP" || p.extension()==".png" || p.extension()==".jpg" || p.extension()==".jpeg") {
                ImGui::SameLine(); if(ImGui::SmallButton("Add to scene")) { Add(MakePlane(),L"Image"); objects.back().image=fs::relative(p,root); }
            }
            ImGui::PopID();
        }
    }
    void CodePanel() {
        if(root.empty()) return;
        ImGui::InputText("File path",filePath.data(),filePath.size());
        if(ImGui::Button("Open file")) {
            auto p=Path(filePath.data()); if(p.is_relative()) p=root/p;
            if(fs::is_regular_file(p)) { editFile=p; Put(code,ReadText(p)); status="File opened"; } else status="File not found";
        }
        ImGui::SameLine(); if(ImGui::Button("Save file") && !editFile.empty()) status=WriteText(editFile,code.data())?"File saved":"Cannot save file";
        if(!editFile.empty()) ImGui::TextUnformatted(Name(editFile).c_str());
        DrawCodeEditor(code.data(),code.size());
    }
    void PaintPanel() {
        if(root.empty()) return;
        ImGui::ColorEdit3("Brush",brush.data()); ImGui::SliderInt("Radius",&radius,1,12);
        if(ImGui::Button("Clear")) paint.Reset(64,64);
        ImGui::SameLine(); if(ImGui::Button("Save BMP")) {
            fs::create_directories(root/"assets"); status=paint.Save(root/"assets/painting.bmp")?"Saved assets/painting.bmp":"Cannot save BMP";
        }
        float size=std::min(480.f,std::min(ImGui::GetContentRegionAvail().x,ImGui::GetContentRegionAvail().y));
        if(size<10) return;
        ImGui::InvisibleButton("paint",ImVec2(size,size)); auto a=ImGui::GetItemRectMin();
        auto* draw=ImGui::GetWindowDrawList(); float k=size/64;
        for(int y=0;y<64;++y) for(int x=0;x<64;++x) {
            uint32_t p=paint.pixels[(size_t)y*64+x]; auto col=IM_COL32((p>>16)&255,(p>>8)&255,p&255,255);
            draw->AddRectFilled({a.x+x*k,a.y+y*k},{a.x+(x+1)*k,a.y+(y+1)*k},col);
        }
        if(ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            auto m=ImGui::GetIO().MousePos; int x=std::clamp((int)((m.x-a.x)/k),0,63),y=std::clamp((int)((m.y-a.y)/k),0,63);
            uint32_t c=((uint32_t)(brush[0]*255)<<16)|((uint32_t)(brush[1]*255)<<8)|(uint32_t)(brush[2]*255);
            paint.Stroke(lastX<0?x:lastX,lastY<0?y:lastY,x,y,radius,c); lastX=x; lastY=y;
        } else lastX=lastY=-1;
    }
    void Draw() {
        auto* main=ImGui::GetMainViewport(); ImGui::SetNextWindowPos(main->WorkPos); ImGui::SetNextWindowSize(main->WorkSize);
        auto flags=ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoCollapse;
        viewport={};
        if(ImGui::Begin("Pineapple Studio",nullptr,flags|ImGuiWindowFlags_NoBackground)) {
            if(ImGui::BeginTabBar("tools")) {
                if(ImGui::BeginTabItem("Project")) { ProjectPanel(); ImGui::EndTabItem(); }
                if(ImGui::BeginTabItem("Scene",nullptr,focusScene?ImGuiTabItemFlags_SetSelected:0)) { focusScene=false; ScenePanel(); ImGui::EndTabItem(); }
                if(ImGui::BeginTabItem("Assets")) { AssetsPanel(); ImGui::EndTabItem(); }
                if(ImGui::BeginTabItem("Code")) { CodePanel(); ImGui::EndTabItem(); }
                if(ImGui::BeginTabItem("Paint")) { PaintPanel(); ImGui::EndTabItem(); }
                if(ImGui::BeginTabItem("Pineapple Tools")) { if(ImGui::Button("Open tools")) ToggleStudioTools(); ImGui::EndTabItem(); }
                ImGui::EndTabBar();
            }
        }
        ImGui::End(); ShaderPanel();
        DrawStudioTools(root,[&](const std::string& s) { previewCode=s; preview=!s.empty(); if(preview) focusScene=true; });
    }
};
}

int main(int argc,char** argv) {
    if(argc>1 && std::string(argv[1])=="--version") { std::cout << "Pineapple Studio 0.5.0\n"; return 0; }
    try { std::locale::global(std::locale("")); } catch(...) {}
    if(!SDL_Init(SDL_INIT_VIDEO)) { std::cerr << SDL_GetError() << '\n'; return 1; }
    SDL_WindowFlags flags=SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY;
#ifdef __APPLE__
    flags|=SDL_WINDOW_METAL;
#endif
    auto* window=SDL_CreateWindow("Pineapple Studio",1150,720,flags);
    if(!window) { std::cerr << SDL_GetError() << '\n'; SDL_Quit(); return 1; }
    if(auto base=SDL_GetBasePath()) {
        auto icon=fs::u8path(base)/"avatar.bmp";
        if(auto* image=SDL_LoadBMP(Name(icon).c_str())) { SDL_SetWindowIcon(window,image); SDL_DestroySurface(image); }
    }
    int result=0;
    {
        SdlWebGpu gpu; std::string error;
        if(!gpu.Open(window,error)) { std::cerr << "WebGPU: " << error << '\n'; result=1; }
        else {
            IMGUI_CHECKVERSION(); ImGui::CreateContext(); ImGui::StyleColorsDark();
            auto& io=ImGui::GetIO(); io.IniFilename=nullptr; io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;
#ifdef __APPLE__
            const char* font="/System/Library/Fonts/Supplemental/Arial.ttf";
#else
            const char* font="/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
#endif
            if(fs::exists(font)) io.Fonts->AddFontFromFileTTF(font,17,nullptr,io.Fonts->GetGlyphRangesCyrillic());
            ImGui_ImplWGPU_InitInfo info; info.Device=gpu.Device(); info.RenderTargetFormat=gpu.Format();
            info.DepthStencilFormat=WGPUTextureFormat_Depth24Plus;
            bool platform=ImGui_ImplSDL3_InitForOther(window);
            bool renderer=platform && ImGui_ImplWGPU_Init(&info);
            if(!renderer) { std::cerr << "Cannot initialize ImGui\n"; result=1; }
            else {
                Studio studio;
                SdlLayoutWindow layout;
                if(argc>1) { try { studio.Open(Path(argv[1])); } catch(const std::exception& e) { studio.status=e.what(); } }
                bool running=true;
                while(running) {
                    SDL_Event event; while(SDL_PollEvent(&event)) {
                        if(layout.Process(event)) continue;
                        ImGui_ImplSDL3_ProcessEvent(&event);
                        if(event.type==SDL_EVENT_QUIT || event.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED) running=false;
                    }
                    if(!running) break;
                    int w=0,h=0; SDL_GetWindowSizeInPixels(window,&w,&h);
                    if(w<=0 || h<=0) { SDL_Delay(50); continue; }
                    PrepareStudioTools(); ImGui_ImplWGPU_NewFrame(); ImGui_ImplSDL3_NewFrame(); ImGui::NewFrame();
                    try { studio.Draw(); } catch(const std::exception& e) { studio.status=e.what(); }
                    ImGui::Render();
                    gpu.Render(w,h,studio.viewport,studio.camera,studio.root,studio.objects,studio.selected,
                        studio.preview?studio.previewCode:"",ImGui::GetDrawData());
                    if(studio.openLayout) {
                        studio.openLayout=false; std::string error;
                        if(!layout.Open(error)) studio.status=error;
                    }
                    SceneLayoutActions actions;
                    actions.remember=[&]{studio.Remember();}; actions.changed=[&]{studio.status="Scene modified";};
                    actions.save=[&]{studio.SaveSceneNow();}; actions.undo=[&]{studio.Undo();};
                    actions.tools=[]{ToggleStudioTools();};
                    actions.shader=[&]{studio.shaderWindow=true;SDL_RaiseWindow(window);};
                    layout.Render(studio.root,studio.objects,studio.selected,actions,studio.preview?studio.previewCode:"");
                    SDL_Delay(1);
                }
                layout.Close();
                ImGui_ImplWGPU_Shutdown();
            }
            if(platform) ImGui_ImplSDL3_Shutdown(); ImGui::DestroyContext();
        }
    }
    SDL_DestroyWindow(window); SDL_Quit(); return result;
}
