#include "studio_tools.h"
#include "tools/dependencies.h"
#include "tools/commands.h"
#include "tools/language_catalog.h"
#include "editor/ui/mini_ide.h"
#include "editor/ui/ui_layout_editor.h"
#include "packages/pal.h"
#include "shaders/graph.h"
#include "textio.h"
#include <imgui.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace fs=std::filesystem;
namespace {
template<size_t N> void Set(std::array<char,N>& a,const std::string& s) {
    size_t n=std::min(N-1,s.size()); std::memcpy(a.data(),s.data(),n); a[n]=0;
}
fs::path Resolve(const fs::path& root,const char* s) { auto p=fs::u8path(s); return p.is_absolute()?p:root/p; }
struct Tools {
    bool open=false; fs::path root;
    ShaderGraph graph=DefaultGraph(); int selected=1,pending=-1,nodeType=0;
    float panX=0,panY=0,zoom=1;
    std::array<char,1024> graphPath{},libraryName{},libraryLocation{},fontPath{},command{},packageFolder{},packageFile{};
    std::array<char,1024> codePath{};
    std::array<char,262144> code{};
    fs::path codeFile;
    int source=0,format=0,packageLanguage=0; std::string message,log,fontPending; ImFont* font=nullptr;
    Tools() { Set(graphPath,"shaders/graph.jam"); Set(libraryName,"library"); Set(libraryLocation,"https://cdnjs.cloudflare.com/ajax/libs/lodash.js/4.17.21/lodash.min.js"); Set(packageFolder,"packages/example"); Set(packageFile,"packages/example.paljs"); }
    void Reset(const fs::path& p) { bool was=open; *this=Tools{}; open=was; root=p; }
    ShaderNode* Node(int id) { for(auto& n:graph.nodes) if(n.id==id) return &n; return nullptr; }
    void AddNode(const std::string& type) {
        if(graph.nodes.size()>=256) { message="Maximum 256 nodes"; return; }
        int id=1; for(auto& n:graph.nodes) id=std::max(id,n.id+1);
        ShaderNode n; n.id=id;n.type=type;n.x=60+(id%4)*145;n.y=60+(id/4%5)*100;
        graph.nodes.push_back(n); selected=id;
    }
    void DeleteNode() {
        if(selected<0) return;
        graph.nodes.erase(std::remove_if(graph.nodes.begin(),graph.nodes.end(),[&](auto& n){return n.id==selected;}),graph.nodes.end());
        for(auto& n:graph.nodes) { if(n.a==selected)n.a=-1;if(n.b==selected)n.b=-1;if(n.weight==selected)n.weight=-1; }
        if(graph.output==selected) graph.output=-1; selected=pending=-1;
    }
    void Libraries() {
        const char* sources[]={"CDN URL","npm","yarn","pnpm","npx","Local file"}; const char* formats[]={"script","module","css","wasm","tool"};
        ImGui::InputText("Name",libraryName.data(),libraryName.size());
        if(ImGui::Combo("Source",&source,sources,6)) format=source==4?4:source==0 || source==5?0:1;
        ImGui::Combo("Format",&format,formats,5); ImGui::InputText("URL, path or package",libraryLocation.data(),libraryLocation.size());
        if(ImGui::Button("Add library")) { AddLibrary(root,{libraryName.data(),source==0?"cdn":source==5?"local":sources[source],libraryLocation.data(),formats[format]}); message="Library added"; }
        auto entries=LoadLibraries(root);
        ImGui::Separator();
        for(size_t i=0;i<entries.size();++i) {
            ImGui::PushID((int)i); ImGui::Text("%s [%s] %s",entries[i].name.c_str(),entries[i].source.c_str(),entries[i].location.c_str());
            ImGui::SameLine(); if(ImGui::SmallButton("Remove")) { RemoveLibrary(root,i); message="Library removed"; ImGui::PopID(); break; }
            ImGui::PopID();
        }
        ImGui::TextWrapped("Registry packages are added to package.json. Run pineapple-deps.sh or .cmd to install. npx tools get individual scripts.");
    }
    ImVec2 Point(float x,float y,ImVec2 origin) const { return {origin.x+panX+x*zoom,origin.y+panY+y*zoom}; }
    void Graph(const std::function<void(const std::string&)>& preview) {
        auto types=GraphNodeTypes(); std::vector<const char*> labels; for(auto& t:types) labels.push_back(t.c_str());
        ImGui::Combo("Node type",&nodeType,labels.data(),(int)labels.size()); ImGui::SameLine();
        if(ImGui::Button("Add node")) AddNode(types[nodeType]); ImGui::SameLine();
        if(ImGui::Button("Delete selected")) DeleteNode(); ImGui::SameLine();
        if(ImGui::Button("Set output") && Node(selected)) graph.output=selected;
        if(auto* n=Node(selected); n && n->type=="color") ImGui::ColorEdit3("Node color",n->color);
        ImGui::InputText("Shader file",graphPath.data(),graphPath.size());
        auto path=Resolve(root,graphPath.data());
        if(ImGui::Button("Load")) { auto ext=path.extension().u8string(); auto data=ReadText(path);
            graph=ext==".jam"?ReadGraph(data):ImportGlsl(data); selected=graph.nodes.empty()?-1:graph.nodes[0].id; pending=-1; message="Shader loaded"; }
        ImGui::SameLine(); if(ImGui::Button("Save .jam")) { fs::create_directories(path.parent_path());
            auto p=path; p.replace_extension(".jam"); message=WriteText(p,SaveGraph(graph))?"Graph saved":"Save failed"; }
        ImGui::SameLine(); if(ImGui::Button("Export WGSL")) { auto p=path;p.replace_extension(".wgsl");
            fs::create_directories(p.parent_path()); message=WriteText(p,GraphWgsl(graph))?"WGSL exported":"Export failed"; }
        ImGui::SameLine(); if(ImGui::Button("Export GLSL")) { auto p=path;p.replace_extension(".fsh");
            fs::create_directories(p.parent_path()); message=WriteText(p,GraphGlsl(graph)) && WriteText(p.parent_path()/(p.stem().u8string()+".vsh"),GraphGlslVertex())?"GLSL exported":"Export failed"; }
        if(ImGui::Button("Preview in scene")) { preview(GraphWgsl(graph)); message="Shader preview applied"; }
        ImGui::SameLine(); if(ImGui::Button("Stop preview")) preview("");
        ImGui::SameLine(); if(ImGui::Button("Reset view")) {panX=panY=0;zoom=1;}
        ImGui::TextUnformatted("Drag nodes. Click an output socket, then an input socket. Right-click an input to disconnect.");
        ImGui::BeginChild("graph-canvas",ImVec2(0,0),ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
        auto origin=ImGui::GetCursorScreenPos(),avail=ImGui::GetContentRegionAvail(); auto* draw=ImGui::GetWindowDrawList(); auto& io=ImGui::GetIO();
        if(ImGui::IsWindowHovered()) {
            if(ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) { panX+=io.MouseDelta.x;panY+=io.MouseDelta.y; }
            if(io.KeyCtrl && io.MouseWheel) zoom=std::clamp(zoom*std::pow(1.1f,io.MouseWheel),.5f,2.f);
        }
        float w=130,h=72;
        auto output=[&](const ShaderNode& n){return Point(n.x+w,n.y+18,origin);};
        auto input=[&](const ShaderNode& n,int slot){return Point(n.x,n.y+18+slot*18,origin);};
        for(auto& n:graph.nodes) for(int slot=0;slot<3;++slot) {
            int id=slot==0?n.a:slot==1?n.b:n.weight; if(auto* from=Node(id)) {
                auto a=output(*from),b=input(n,slot); float d=45*zoom;
                draw->AddBezierCubic(a,{a.x+d,a.y},{b.x-d,b.y},b,IM_COL32(100,200,240,255),2);
            }
        }
        for(auto& n:graph.nodes) {
            auto a=Point(n.x,n.y,origin),b=Point(n.x+w,n.y+h,origin);
            ImGui::PushID(n.id); ImGui::SetCursorScreenPos(a); ImGui::InvisibleButton("node",{w*zoom,h*zoom});
            bool hover=ImGui::IsItemHovered(),active=ImGui::IsItemActive();
            if(hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                selected=n.id; auto isNear=[&](ImVec2 p){float x=io.MousePos.x-p.x,y=io.MousePos.y-p.y;return x*x+y*y<100;};
                if(isNear(output(n))) pending=n.id;
                else for(int i=0;i<3;++i) if(isNear(input(n,i)) && pending>=0 && pending!=n.id) { (i==0?n.a:i==1?n.b:n.weight)=pending; pending=-1; break; }
            }
            if(hover && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                for(int i=0;i<3;++i) { auto p=input(n,i); if(std::abs(io.MousePos.y-p.y)<10) (i==0?n.a:i==1?n.b:n.weight)=-1; }
            }
            if(active && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) { n.x+=io.MouseDelta.x/zoom;n.y+=io.MouseDelta.y/zoom; }
            draw->AddRectFilled(a,b,IM_COL32(42,49,61,255),5); draw->AddRect(a,b,n.id==selected?IM_COL32(100,220,150,255):IM_COL32(95,105,120,255),5);
            auto label=std::to_string(n.id)+" "+n.type+(n.id==graph.output?" [out]":""); draw->AddText({a.x+8,a.y+3},IM_COL32_WHITE,label.c_str());
            draw->AddCircleFilled(output(n),5, n.id==pending?IM_COL32(255,210,70,255):IM_COL32(90,210,150,255));
            for(int i=0;i<3;++i) draw->AddCircleFilled(input(n,i),4,IM_COL32(90,160,235,255));
            ImGui::PopID();
        }
        ImGui::SetCursorScreenPos(origin); ImGui::Dummy(avail); ImGui::EndChild();
    }
    void Fonts() {
        ImGui::InputText("Font path",fontPath.data(),fontPath.size()); auto p=Resolve(root,fontPath.data());
        if(ImGui::Button("Import font")) { ImportFont(root,p); message="Font copied to assets/fonts"; }
        ImGui::SameLine(); if(ImGui::Button("Preview font")) fontPending=p.u8string();
        if(font) ImGui::PushFont(font,22); ImGui::TextUnformatted("Pineapple Studio 0123456789"); if(font) ImGui::PopFont();
    }
    void MiniIDE() {
        ImGui::InputText("File path",codePath.data(),codePath.size());
        auto path=Resolve(root,codePath.data());
        if(ImGui::Button("Open")) {
            if(!fs::is_regular_file(path)) message="File not found";
            else if(fs::file_size(path)>=code.size()) message="File exceeds editor capacity";
            else { Set(code,ReadText(path)); codeFile=path; message="File opened"; }
        }
        ImGui::SameLine();
        if(ImGui::Button("Save") && !codeFile.empty()) message=WriteText(codeFile,code.data())?"File saved":"Save failed";
        if(!codeFile.empty()) ImGui::TextUnformatted(codeFile.u8string().c_str());
        DrawCodeEditor(code.data(),code.size());
    }
    void Packages() {
        std::vector<const char*> languages;
        for(const auto& l:LanguageCatalog()) if(*l.packageExtension) languages.push_back(l.name);
        ImGui::Combo("Package language",&packageLanguage,languages.data(),(int)languages.size());
        ImGui::InputText("Package folder",packageFolder.data(),packageFolder.size());
        ImGui::InputText("Archive",packageFile.data(),packageFile.size());
        auto folder=Resolve(root,packageFolder.data()), file=Resolve(root,packageFile.data());
        if(ImGui::Button("Initialize")) { InitPal(folder,languages[packageLanguage]); message="Package initialized"; }
        ImGui::SameLine(); if(ImGui::Button("Pack")) { PackPal(folder,file); message="Package created"; }
        ImGui::SameLine(); if(ImGui::Button("Unpack")) { UnpackPal(file,folder); message="Package extracted"; }
        ImGui::SameLine(); if(ImGui::Button("Inspect")) message=InspectPal(file);
        ImGui::TextWrapped("The archive extension must match the language. Extraction requires an empty destination.");
    }
    void Console() {
        if(log.empty()) log="PineappleDebugConsole. Type help.\n";
        ImGui::BeginChild("console-output",ImVec2(0,-35),ImGuiChildFlags_Borders);
        ImGui::TextUnformatted(log.c_str()); if(ImGui::GetScrollY()>=ImGui::GetScrollMaxY()-10) ImGui::SetScrollHereY(1);
        ImGui::EndChild();
        if(ImGui::InputText("Command",command.data(),command.size(),ImGuiInputTextFlags_EnterReturnsTrue)) {
            auto line=std::string(command.data()); log+="> "+line+"\n";
            try { log+=RunPineappleCommand(SplitCommand(line),root)+"\n"; } catch(const std::exception& e) { log+=e.what(); log+='\n'; }
            if(log.size()>100000) log.erase(0,log.size()-80000); command[0]=0; ImGui::SetKeyboardFocusHere(-1);
        }
    }
};
Tools& State() { static Tools t; return t; }
}
void ToggleStudioTools() { State().open=!State().open; }
void PrepareStudioTools() {
    auto& t=State(); if(t.fontPending.empty()) return;
    if(fs::is_regular_file(fs::u8path(t.fontPending))) {
        t.font=ImGui::GetIO().Fonts->AddFontFromFileTTF(t.fontPending.c_str(),22); t.message=t.font?"Font loaded":"Font could not be loaded";
    } else t.message="Font file not found";
    t.fontPending.clear();
}
void DrawStudioTools(const fs::path& root,const std::function<void(const std::string&)>& preview) {
    auto& t=State(); if(t.root!=root) t.Reset(root); if(!t.open) return;
    ImGui::SetNextWindowSize({850,650},ImGuiCond_FirstUseEver);
    if(ImGui::Begin("Pineapple Tools",&t.open)) {
        if(root.empty()) ImGui::TextUnformatted("Open a project first");
        else {
            auto safe=[&](auto&& f) { try { f(); } catch(const std::exception& e) { t.message=e.what(); } };
            if(ImGui::BeginTabBar("tool-tabs")) {
                if(ImGui::BeginTabItem("Libraries")) { safe([&]{t.Libraries();}); ImGui::EndTabItem(); }
                if(ImGui::BeginTabItem("MiniIDE")) { safe([&]{t.MiniIDE();}); ImGui::EndTabItem(); }
                if(ImGui::BeginTabItem("UI Layout")) { safe([&]{DrawUiLayoutEditor(root,t.message);}); ImGui::EndTabItem(); }
                if(ImGui::BeginTabItem("Shader space")) { safe([&]{t.Graph(preview);}); ImGui::EndTabItem(); }
                if(ImGui::BeginTabItem("Texture paint")) { safe([&]{DrawTextureTools(root,t.message);}); ImGui::EndTabItem(); }
                if(ImGui::BeginTabItem("Fonts")) { safe([&]{t.Fonts();}); ImGui::EndTabItem(); }
                if(ImGui::BeginTabItem("Packages")) { safe([&]{t.Packages();}); ImGui::EndTabItem(); }
                if(ImGui::BeginTabItem("Debug console")) { safe([&]{t.Console();}); ImGui::EndTabItem(); }
                ImGui::EndTabBar();
            }
        }
        if(!t.message.empty()) ImGui::TextWrapped("%s",t.message.c_str());
    }
    ImGui::End();
}
