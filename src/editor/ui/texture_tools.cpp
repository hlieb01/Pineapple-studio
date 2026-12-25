#include "studio_tools.h"
#include "paint.h"
#include "textures/image.h"
#include <imgui.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <vector>

namespace fs=std::filesystem;
namespace {
constexpr uint32_t Clear=0xffffffffu;
struct Layer { std::vector<uint32_t> pixels; bool visible=true; float opacity=1; };
struct TextureEditor {
    int w=128,h=128,active=0,tool=0,radius=2,zoom=2,sx=-1,sy=-1,lx=-1,ly=-1;
    bool grid=false,drawing=false;
    float color[3]={.22f,.72f,.46f};
    std::array<char,1024> file{};
    std::vector<Layer> layers;
    std::vector<std::vector<uint32_t>> undo,redo;
    void Reset(int x,int y) { w=x; h=y; active=0; layers.clear(); layers.push_back({std::vector<uint32_t>((size_t)w*h,0xffffff)}); undo.clear(); redo.clear(); drawing=false; }
    TextureEditor() { Reset(w,h); const char* p="texture.png"; std::copy(p,p+12,file.begin()); }
    static void Word(std::ostream& out,uint32_t n) {
        for(int i=0;i<4;++i) out.put((char)((n>>(8*i))&255));
    }
    static bool Word(std::istream& in,uint32_t& n) {
        n=0; for(int i=0;i<4;++i) { int b=in.get(); if(b==EOF) return false; n|=(uint32_t)b<<(8*i); } return true;
    }
    bool SaveLayers(const fs::path& path) const {
        std::ofstream out(path,std::ios::binary); out.write("PNTX",4);
        Word(out,1); Word(out,w); Word(out,h); Word(out,(uint32_t)layers.size());
        for(auto& l:layers) {
            Word(out,l.visible?1:0); Word(out,(uint32_t)(l.opacity*1000));
            for(auto p:l.pixels) Word(out,p);
        }
        out.close(); return !!out;
    }
    bool LoadLayers(const fs::path& path) {
        std::ifstream in(path,std::ios::binary); char magic[4]; in.read(magic,4);
        uint32_t version,x,y,count;
        if(!in || std::string(magic,4)!="PNTX" || !Word(in,version) || version!=1 || !Word(in,x) || !Word(in,y) ||
           !Word(in,count) || !x || !y || x>2048 || y>2048 || !count || count>16 ||
           (uint64_t)x*y*count>32ull*1024*1024) return false;
        std::vector<Layer> result;
        for(uint32_t i=0;i<count;++i) {
            uint32_t visible,opacity; if(!Word(in,visible) || !Word(in,opacity) || opacity>1000) return false;
            Layer l; l.visible=visible!=0; l.opacity=opacity/1000.f; l.pixels.resize((size_t)x*y);
            for(auto& p:l.pixels) if(!Word(in,p) || (p>0xffffff && p!=Clear)) return false;
            result.push_back(std::move(l));
        }
        w=(int)x;h=(int)y;layers=std::move(result);active=0;undo.clear();redo.clear();drawing=false;return true;
    }
    uint32_t Ink() const { return ((uint32_t)(color[0]*255)<<16)|((uint32_t)(color[1]*255)<<8)|(uint32_t)(color[2]*255); }
    void Snapshot() { if(undo.size()==8) undo.erase(undo.begin()); undo.push_back(layers[active].pixels); redo.clear(); }
    void Dot(int x,int y,uint32_t c) {
        for(int j=-radius;j<=radius;++j) for(int i=-radius;i<=radius;++i) {
            int xx=x+i,yy=y+j; if(i*i+j*j<=radius*radius && xx>=0 && yy>=0 && xx<w && yy<h) layers[active].pixels[(size_t)yy*w+xx]=c;
        }
    }
    void Line(int x,int y,int x2,int y2,uint32_t c) {
        int dx=std::abs(x2-x),dy=-std::abs(y2-y),stepx=x<x2?1:-1,stepy=y<y2?1:-1,err=dx+dy;
        for(;;) { Dot(x,y,c); if(x==x2 && y==y2) break; int e=2*err; if(e>=dy) {err+=dy;x+=stepx;} if(e<=dx) {err+=dx;y+=stepy;} }
    }
    void Fill(int x,int y,uint32_t c) {
        auto& p=layers[active].pixels; size_t at=(size_t)y*w+x; auto old=p[at]; if(old==c) return;
        std::vector<size_t> stack{at}; p[at]=c;
        auto add=[&](size_t i){ if(p[i]==old) {p[i]=c;stack.push_back(i);} };
        while(!stack.empty()) { auto i=stack.back();stack.pop_back(); int xx=(int)(i%w),yy=(int)(i/w);
            if(xx) add(i-1); if(xx+1<w) add(i+1); if(yy) add(i-w); if(yy+1<h) add(i+w); }
    }
    uint32_t Composite(size_t i) const {
        float r=.7f,g=.7f,b=.7f;
        for(auto& l:layers) if(l.visible && l.pixels[i]!=Clear) {
            auto c=l.pixels[i]; float a=l.opacity;
            r=r*(1-a)+((c>>16)&255)*a/255; g=g*(1-a)+((c>>8)&255)*a/255; b=b*(1-a)+(c&255)*a/255;
        }
        return ((uint32_t)std::clamp(r*255,0.f,255.f)<<16)|((uint32_t)std::clamp(g*255,0.f,255.f)<<8)|(uint32_t)std::clamp(b*255,0.f,255.f);
    }
    void History(bool back) {
        auto& from=back?undo:redo; auto& to=back?redo:undo; if(from.empty()) return;
        to.push_back(layers[active].pixels); layers[active].pixels=std::move(from.back()); from.pop_back();
    }
    void Shape(int x,int y) {
        auto c=Ink();
        if(tool==1) Line(sx,sy,x,y,c);
        if(tool==2) { Line(sx,sy,x,sy,c); Line(x,sy,x,y,c); Line(x,y,sx,y,c); Line(sx,y,sx,sy,c); }
        if(tool==3) {
            float cx=(sx+x)*.5f,cy=(sy+y)*.5f,rx=std::abs(x-sx)*.5f,ry=std::abs(y-sy)*.5f;
            if(rx<1 || ry<1) { Line(sx,sy,x,y,c); return; }
            int px=sx,py=sy;
            for(int i=0;i<=360;++i) { double t=i*3.141592653589793/180; int nx=(int)std::round(cx+rx*std::cos(t)),ny=(int)std::round(cy+ry*std::sin(t));
                Line(px,py,nx,ny,c); px=nx;py=ny; }
        }
    }
};
}
void DrawTextureTools(const fs::path& root,std::string& message) {
    static TextureEditor t;
    static fs::path currentRoot;
    if(currentRoot!=root) { t=TextureEditor{}; currentRoot=root; }
    const char* tools[]={"Brush","Line","Rectangle","Ellipse","Fill","Picker","Eraser"};
    ImGui::Combo("Tool",&t.tool,tools,7); ImGui::SameLine(); ImGui::SliderInt("Radius",&t.radius,1,32);
    ImGui::ColorEdit3("Color",t.color); ImGui::SliderInt("Zoom",&t.zoom,1,8); ImGui::SameLine(); ImGui::Checkbox("Grid",&t.grid);
    if(ImGui::Button("Undo")) t.History(true); ImGui::SameLine(); if(ImGui::Button("Redo")) t.History(false);
    ImGui::SameLine(); if(ImGui::Button("Add layer")) {
        if(t.layers.size()<16 && (uint64_t)t.w*t.h*(t.layers.size()+1)<=32ull*1024*1024) {
            t.layers.push_back({std::vector<uint32_t>((size_t)t.w*t.h,Clear)}); t.active=(int)t.layers.size()-1; t.undo.clear();t.redo.clear();
        } else message="Texture layer memory limit reached";
    }
    for(int i=0;i<(int)t.layers.size();++i) { ImGui::PushID(i); ImGui::Checkbox("##visible",&t.layers[i].visible); ImGui::SameLine();
        if(ImGui::Selectable(("Layer "+std::to_string(i)).c_str(),t.active==i)) { t.active=i;t.undo.clear();t.redo.clear(); } ImGui::PopID(); }
    ImGui::SliderFloat("Opacity",&t.layers[t.active].opacity,0,1);
    static int nw=128,nh=128; ImGui::InputInt("Width",&nw); ImGui::InputInt("Height",&nh);
    if(ImGui::Button("New texture")) t.Reset(std::clamp(nw,16,2048),std::clamp(nh,16,2048));
    ImGui::InputText("Image path",t.file.data(),t.file.size());
    auto path=fs::u8path(t.file.data()); if(path.is_relative()) path=root/path;
    if(ImGui::Button("Open image")) {
        int w=0,h=0; std::vector<uint32_t> pixels;
        if(ReadTexture(path,w,h,pixels)) { t.Reset(w,h); t.layers[0].pixels=std::move(pixels); message="Texture opened"; }
        else message="Cannot open PNG, JPEG or BMP (max 2048)";
    }
    ImGui::SameLine(); if(ImGui::Button("Save composite") && !root.empty()) {
        std::vector<uint32_t> pixels((size_t)t.w*t.h);
        for(size_t i=0;i<pixels.size();++i) pixels[i]=t.Composite(i);
        message=WriteTexture(path,t.w,t.h,pixels)?"Texture saved":"Use a .png output path";
    }
    auto layered=path; layered.replace_extension(".pine-texture");
    ImGui::SameLine(); if(ImGui::Button("Save layers")) message=t.SaveLayers(layered)?"Layers saved":"Cannot save layers";
    ImGui::SameLine(); if(ImGui::Button("Load layers")) message=t.LoadLayers(layered)?"Layers loaded":"Cannot load layers";
    ImGui::BeginChild("texture-scroll",ImVec2(0,0),ImGuiChildFlags_Borders,ImGuiWindowFlags_HorizontalScrollbar);
    float scale=std::max(1.f,(float)t.zoom); ImVec2 size(t.w*scale,t.h*scale);
    ImGui::InvisibleButton("texture",size,ImGuiButtonFlags_MouseButtonLeft); auto a=ImGui::GetItemRectMin();
    auto* d=ImGui::GetWindowDrawList(); auto clipA=d->GetClipRectMin(),clipB=d->GetClipRectMax();
    int x0=std::clamp((int)((clipA.x-a.x)/scale),0,t.w),x1=std::clamp((int)((clipB.x-a.x)/scale)+1,0,t.w);
    int y0=std::clamp((int)((clipA.y-a.y)/scale),0,t.h),y1=std::clamp((int)((clipB.y-a.y)/scale)+1,0,t.h);
    int step=std::max(1,(int)std::ceil(std::sqrt((double)(x1-x0)*(y1-y0)/65536.0)));
    for(int y=y0;y<y1;y+=step) for(int x=x0;x<x1;x+=step) {
        auto c=t.Composite((size_t)y*t.w+x); ImVec2 p(a.x+x*scale,a.y+y*scale),q(p.x+scale,p.y+scale);
        q={a.x+std::min(x+step,x1)*scale,a.y+std::min(y+step,y1)*scale};
        d->AddRectFilled(p,q,IM_COL32((c>>16)&255,(c>>8)&255,c&255,255));
        if(t.grid && scale>=5 && step==1) d->AddRect(p,q,IM_COL32(0,0,0,70));
    }
    auto m=ImGui::GetIO().MousePos; int x=std::clamp((int)((m.x-a.x)/scale),0,t.w-1),y=std::clamp((int)((m.y-a.y)/scale),0,t.h-1);
    if(ImGui::IsItemActivated()) {
        t.sx=t.lx=x;t.sy=t.ly=y;
        if(t.tool==5) { auto c=t.Composite((size_t)y*t.w+x); t.color[0]=((c>>16)&255)/255.f;t.color[1]=((c>>8)&255)/255.f;t.color[2]=(c&255)/255.f; }
        else { t.Snapshot(); t.drawing=true; if(t.tool==4) {t.Fill(x,y,t.Ink());t.drawing=false;} }
    }
    if(t.drawing && ImGui::IsItemActive()) {
        if(t.tool==0 || t.tool==6) t.Line(t.lx,t.ly,x,y,t.tool==6?Clear:t.Ink());
        t.lx=x;t.ly=y;
    }
    if(t.drawing && ImGui::IsItemDeactivated()) { if(t.tool>=1 && t.tool<=3) t.Shape(t.lx,t.ly); t.drawing=false; }
    if(t.drawing && t.tool>=1 && t.tool<=3) d->AddLine({a.x+(t.sx+.5f)*scale,a.y+(t.sy+.5f)*scale},{a.x+(t.lx+.5f)*scale,a.y+(t.ly+.5f)*scale},IM_COL32(255,255,255,200));
    ImGui::EndChild();
}
