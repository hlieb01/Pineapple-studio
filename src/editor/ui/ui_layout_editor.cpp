#include "editor/ui/ui_layout_editor.h"
#include "ui_layout.h"
#include "textio.h"
#include "textures/image.h"
#include <imgui.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>

namespace fs=std::filesystem;
namespace {
struct Image {
    int width=0,height=0;
    std::vector<uint32_t> pixels;
};
struct Editor {
    fs::path root;
    UiLayout layout;
    int selected=-1, profile=0, mode=0;
    bool snap=true;
    float startX=0,startY=0,startW=0,startH=0;
    ImVec2 startMouse{};
    std::map<std::string,Image> images;
};
template<size_t N> bool EditString(const char* label,std::string& s) {
    std::array<char,N> value{};
    std::memcpy(value.data(),s.data(),std::min(s.size(),N-1));
    if(!ImGui::InputText(label,value.data(),value.size())) return false;
    s=value.data(); return true;
}
ImU32 Color(const float* c) { return ImGui::ColorConvertFloat4ToU32({c[0],c[1],c[2],c[3]}); }
void Canvas(Editor& s) {
    auto& layout=s.layout;
    auto available=ImGui::GetContentRegionAvail();
    float scale=std::min(available.x/layout.width,std::max(120.f,available.y*.58f)/layout.height);
    if(scale<=0) return;
    ImVec2 size{layout.width*scale,layout.height*scale};
    ImGui::InvisibleButton("##ui-canvas",size);
    auto origin=ImGui::GetItemRectMin(); auto* draw=ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin,{origin.x+size.x,origin.y+size.y},IM_COL32(22,27,34,255));
    auto rect=[&](const UiElement& e) {
        float ax,ay; UiAnchor(e.anchor,(float)layout.width,(float)layout.height,ax,ay);
        ImVec2 a{origin.x+(ax+e.x)*scale,origin.y+(ay+e.y)*scale};
        return std::pair<ImVec2,ImVec2>{a,{a.x+e.width*scale,a.y+e.height*scale}};
    };
    draw->PushClipRect(origin,{origin.x+size.x,origin.y+size.y},true);
    for(size_t i=0;i<layout.elements.size();++i) {
        const auto& e=layout.elements[i]; auto [a,b]=rect(e);
        if(e.type=="image" && !e.image.empty()) {
            if(!s.images.count(e.image)) {
                Image image; ReadTexture(s.root/fs::u8path(e.image),image.width,image.height,image.pixels);
                s.images.emplace(e.image,std::move(image));
            }
            const auto& im=s.images[e.image];
            if(im.width>0 && im.height>0 && !im.pixels.empty()) {
                int nx=std::min(24,im.width),ny=std::min(24,im.height);
                for(int y=0;y<ny;++y) for(int x=0;x<nx;++x) {
                    auto c=im.pixels[(size_t)(y*im.height/ny)*im.width+x*im.width/nx];
                    draw->AddRectFilled({a.x+(b.x-a.x)*x/nx,a.y+(b.y-a.y)*y/ny},
                        {a.x+(b.x-a.x)*(x+1)/nx,a.y+(b.y-a.y)*(y+1)/ny},
                        IM_COL32((c>>16)&255,(c>>8)&255,c&255,255));
                }
            } else draw->AddRectFilled(a,b,Color(e.color));
        } else if(e.type!="text") draw->AddRectFilled(a,b,Color(e.color));
        if(e.type=="text" || e.type=="button")
            draw->AddText({a.x+5,a.y+3},e.type=="text"?Color(e.color):IM_COL32_WHITE,e.text.c_str());
        if((int)i==s.selected) {
            draw->AddRect(a,b,IM_COL32(90,200,255,255),0.f,2.f);
            draw->AddRectFilled({b.x-7,b.y-7},b,IM_COL32(90,200,255,255));
        }
    }
    draw->PopClipRect();
    if(ImGui::IsItemActivated()) {
        auto mouse=ImGui::GetIO().MousePos; s.selected=-1; s.mode=0;
        for(int i=(int)layout.elements.size()-1;i>=0;--i) {
            auto [a,b]=rect(layout.elements[i]);
            if(mouse.x>=a.x && mouse.x<=b.x && mouse.y>=a.y && mouse.y<=b.y) {
                s.selected=i; s.mode=(mouse.x>b.x-12 && mouse.y>b.y-12)?2:1;
                auto& e=layout.elements[i]; s.startX=e.x;s.startY=e.y;s.startW=e.width;s.startH=e.height;
                s.startMouse=mouse; break;
            }
        }
    }
    if(ImGui::IsItemActive() && s.selected>=0 && s.mode) {
        auto& e=layout.elements[s.selected]; auto mouse=ImGui::GetIO().MousePos;
        float dx=(mouse.x-s.startMouse.x)/scale,dy=(mouse.y-s.startMouse.y)/scale;
        auto round=[&](float n){return s.snap?std::round(n/8)*8:n;};
        if(s.mode==1) { e.x=round(s.startX+dx); e.y=round(s.startY+dy); }
        else { e.width=std::max(8.f,round(s.startW+dx)); e.height=std::max(8.f,round(s.startH+dy)); }
    }
}
}
void DrawUiLayoutEditor(const fs::path& root,std::string& message) {
    static Editor state;
    if(state.root!=root) { state=Editor{}; state.root=root; }
    auto& s=state; auto& layout=s.layout;
    auto file=root/"assets/ui/menu.json";
    const char* profiles[]={"16:9 1280x720","16:9 1920x1080","Mobile 390x844"};
    if(ImGui::Combo("Preview size",&s.profile,profiles,3)) {
        const int sizes[][2]={{1280,720},{1920,1080},{390,844}};
        layout.width=sizes[s.profile][0]; layout.height=sizes[s.profile][1];
    }
    ImGui::Checkbox("Snap 8 px",&s.snap);
    if(ImGui::Button("Save menu.json")) {
        fs::create_directories(file.parent_path());
        auto data=SaveUiLayout(layout);
        auto publicFile=root/"public/assets/ui/menu.json";
        fs::create_directories(publicFile.parent_path());
        message=WriteText(file,data) && WriteText(publicFile,data)?"UI layout saved":"Cannot save UI layout";
    }
    ImGui::SameLine();
    if(ImGui::Button("Load")) {
        if(fs::is_regular_file(file)) { layout=ReadUiLayout(ReadText(file)); s.selected=-1; message="UI layout loaded"; }
        else message="No saved UI layout";
    }
    const char* types[]={"panel","button","text","image"};
    for(int i=0;i<4;++i) {
        if(i) ImGui::SameLine();
        if(ImGui::Button(types[i])) {
            UiElement e; e.type=types[i]; e.text=types[i];
            if(i==2) for(auto& c:e.color) c=1;
            layout.elements.push_back(e); s.selected=(int)layout.elements.size()-1;
        }
    }
    ImGui::TextUnformatted("Drag an element to move it. Drag its lower right corner to resize.");
    Canvas(s);
    if(s.selected<0 || s.selected>=(int)layout.elements.size()) return;
    auto& e=layout.elements[s.selected];
    ImGui::Separator();
    if(ImGui::Button("Delete selected")) { layout.elements.erase(layout.elements.begin()+s.selected); s.selected=-1; return; }
    EditString<1024>("Text",e.text); EditString<1024>("Image path",e.image);
    const char* anchors[]={"top-left","top-center","top-right","middle-left","middle-center","middle-right","bottom-left","bottom-center","bottom-right"};
    int anchor=0; for(int i=0;i<9;++i) if(e.anchor==anchors[i]) anchor=i;
    if(ImGui::Combo("Anchor",&anchor,anchors,9)) e.anchor=anchors[anchor];
    ImGui::DragFloat2("Position",&e.x,1);
    ImGui::DragFloat2("Size",&e.width,1,1,8192);
    ImGui::ColorEdit4("Color",e.color);
}
