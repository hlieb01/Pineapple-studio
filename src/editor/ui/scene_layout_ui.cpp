#include "scene_layout_ui.h"
#include "scene_layout_export.h"
#include "textures/image.h"
#include "textio.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cctype>

namespace fs=std::filesystem;
namespace {
constexpr double Pi=3.14159265358979323846;
const char* PrimitiveNames[]={"Cube","Sphere","Plane","Cylinder","Cone"};
template<size_t N> void Set(std::array<char,N>& a,const std::string& s) {
    size_t n=std::min(N-1,s.size()); std::memcpy(a.data(),s.data(),n); a[n]=0;
}
std::string Ext(const fs::path& p) {
    auto s=p.extension().u8string(); std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return (char)std::tolower(c);}); return s;
}
bool Image(const fs::path& p) { auto e=Ext(p); return e==".png" || e==".jpg" || e==".jpeg" || e==".bmp"; }
void Scan(SceneLayoutState& s) {
    s.assets.clear(); std::error_code ec; auto dir=s.root/"assets";
    if(!fs::is_directory(dir,ec)) return;
    for(fs::recursive_directory_iterator it(dir,fs::directory_options::skip_permission_denied,ec),end;it!=end;it.increment(ec)) {
        if(ec) { ec.clear(); continue; }
        if(it->is_regular_file(ec) && (Image(it->path()) || Ext(it->path())==".obj" || Ext(it->path())==".wgsl")) {
            auto relative=fs::relative(it->path(),s.root,ec); if(!ec) s.assets.push_back(relative);
        }
        if(s.assets.size()>=1000) break;
    }
    std::sort(s.assets.begin(),s.assets.end());
}
Vec3 Placement(const SceneLayoutState& s,LayoutRay ray) {
    Vec3 p; if(!LayoutGround(ray,p)) p=LAdd(ray.origin,LMul(ray.direction,5));
    if(s.snap) { double k=std::max(.01,s.snapStep); p={std::round(p.x/k)*k,std::round(p.y/k)*k,std::round(p.z/k)*k}; }
    return p;
}
void Add(SceneLayoutState& s,std::vector<SceneObject>& objects,int& selected,const SceneLayoutActions& a,
         Mesh mesh,const std::wstring& name,Vec3 pos,const fs::path& image={}) {
    a.remember(); SceneObject o; o.name=name; o.mesh=std::move(mesh); o.position=pos; o.image=image;
    objects.push_back(std::move(o)); selected=(int)objects.size()-1; a.changed(); s.message="Object added";
}
void Asset(SceneLayoutState& s,const fs::path& path,LayoutRay ray,std::vector<SceneObject>& objects,int& selected,const SceneLayoutActions& a) {
    if(Ext(path)==".obj") {
        Mesh m; if(!ReadObj(s.root/path,m)) { s.message="Cannot read OBJ"; return; }
        Add(s,objects,selected,a,std::move(m),path.stem().wstring(),Placement(s,ray));
    } else if(Image(path)) {
        int hit=LayoutPick(objects,ray);
        if(hit>=0) { a.remember(); objects[hit].image=path; objects[hit].shader.clear(); selected=hit; a.changed(); s.message="Texture assigned"; }
        else Add(s,objects,selected,a,MakePlane(),path.stem().wstring(),Placement(s,ray),path);
    } else if(Ext(path)==".wgsl") {
        int hit=LayoutPick(objects,ray);
        if(hit<0) { s.message="Drop the shader onto an object"; return; }
        a.remember(); objects[hit].shader=path; objects[hit].image.clear(); selected=hit; a.changed(); s.message="Shader assigned";
    }
}
void Focus(SceneLayoutState& s,const SceneObject& o) {
    auto target=o.position; auto d=LSub(target,s.camera.position);
    if(LDot(d,d)<1) d={0,0,-1};
    d=LUnit(d); s.camera.position=LSub(target,LMul(d,std::max(3.0,4*o.scale)));
    s.camera.yaw=std::atan2(d.x,-d.z); s.camera.pitch=std::asin(std::clamp(d.y,-1.0,1.0));
}
void StartTransform(SceneLayoutState& s,const SceneObject& o,int tool,const SceneLayoutActions& a) {
    a.remember(); s.tool=tool;s.axis=-1;s.editing=true;s.dx=s.dy=0;
    s.originalPosition=o.position;s.originalScale=o.scale;s.originalAxes=o.scaleAxes;
    s.originalX=o.rotationX;s.originalY=o.rotation;s.originalZ=o.rotationZ;
}
void Transform(SceneLayoutState& s,SceneObject& o,float dx,float dy,float height) {
    s.dx+=dx;s.dy+=dy; double k=std::max(1.0,std::sqrt(LDot(LSub(o.position,s.camera.position),LSub(o.position,s.camera.position))))/std::max(100.f,height);
    if(s.tool==0) {
        Vec3 delta=LMul(LAdd(LMul(LayoutRight(s.camera),s.dx),LMul(LayoutUp(s.camera),-s.dy)),k);
        if(s.axis>=0) { double n=(s.dx-s.dy)*k; delta={}; if(s.axis==0) delta.x=n; if(s.axis==1) delta.y=n; if(s.axis==2) delta.z=n; }
        o.position=LAdd(s.originalPosition,delta);
        if(s.snap) { double step=std::max(.01,s.snapStep); o.position={std::round(o.position.x/step)*step,std::round(o.position.y/step)*step,std::round(o.position.z/step)*step}; }
    } else if(s.tool==1) {
        double r=(s.dx-s.dy)*.01; if(s.snap) r=std::round(r/(Pi/12))*(Pi/12);
        o.rotationX=s.originalX;o.rotation=s.originalY;o.rotationZ=s.originalZ;
        if(s.axis==0) o.rotationX+=r; else if(s.axis==2) o.rotationZ+=r; else o.rotation+=r;
    } else {
        double f=std::max(.01,1+(s.dx-s.dy)*.01);
        o.scale=s.originalScale;o.scaleAxes=s.originalAxes;
        if(s.axis==0) o.scaleAxes.x*=f; else if(s.axis==1) o.scaleAxes.y*=f; else if(s.axis==2) o.scaleAxes.z*=f; else o.scale*=f;
    }
}
void Restore(const SceneLayoutState& s,SceneObject& o) {
    o.position=s.originalPosition;o.scale=s.originalScale;o.scaleAxes=s.originalAxes;
    o.rotationX=s.originalX;o.rotation=s.originalY;o.rotationZ=s.originalZ;
}
}
void DrawSceneLayout(SceneLayoutState& s,const fs::path& root,std::vector<SceneObject>& objects,int& selected,
                     const SceneLayoutActions& a) {
    s.viewport={};
    if(s.root!=root) { s=SceneLayoutState{}; s.root=root; Scan(s); }
    auto* main=ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(main->Pos); ImGui::SetNextWindowSize(main->Size);
    auto flags=ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|
               ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_MenuBar;
    if(ImGui::Begin("Scene Layout Maker",nullptr,flags)) {
        if(ImGui::BeginMenuBar()) {
            if(ImGui::BeginMenu("Scene")) {
                if(ImGui::MenuItem("Save scene")) a.save();
                if(ImGui::MenuItem("Undo")) a.undo();
                ImGui::EndMenu();
            }
            if(ImGui::BeginMenu("Camera")) {
                if(ImGui::MenuItem("Reset")) { s.camera=LayoutCamera{}; s.camera.enabled=true; }
                if(ImGui::MenuItem("Focus selected",nullptr,false,selected>=0 && selected<(int)objects.size())) Focus(s,objects[selected]);
                ImGui::MenuItem("Grid",nullptr,&s.camera.grid); ImGui::EndMenu();
            }
            ImGui::EndMenuBar();
        }
        ImGui::TextUnformatted("Scene Layout Maker");
        ImGui::SameLine(); if(ImGui::Button("Save")) a.save();
        ImGui::SameLine(); if(ImGui::Button("Undo")) a.undo();
        if(a.tools) { ImGui::SameLine(); if(ImGui::Button("Tools")) a.tools(); }
        if(a.shader) { ImGui::SameLine(); if(ImGui::Button("WGSL")) a.shader(); }
        ImGui::SameLine(); ImGui::Checkbox("Snap",&s.snap);
        ImGui::SameLine(); ImGui::SetNextItemWidth(85); ImGui::DragScalar("##step",ImGuiDataType_Double,&s.snapStep,.1f,nullptr,nullptr,"%.2f");
        s.snapStep=std::clamp(s.snapStep,.01,100.0);
        ImGui::SameLine(); ImGui::Checkbox("Grid",&s.camera.grid);
        ImGui::Separator();
        float height=std::max(100.f,ImGui::GetContentRegionAvail().y-23);
        if(ImGui::BeginChild("Layout hierarchy",ImVec2(205,height),ImGuiChildFlags_Borders)) {
            ImGui::TextUnformatted("Add at cursor");
            for(int i=0;i<5;++i) {
                if(i) ImGui::SameLine();
                ImGui::PushID(i); if(ImGui::SmallButton(PrimitiveNames[i])) { s.placing=i; s.message="Click the viewport to place"; } ImGui::PopID();
            }
            if(s.placing>=0 && ImGui::Button("Cancel placement")) s.placing=-1;
            ImGui::Separator(); ImGui::TextUnformatted("Hierarchy");
            for(size_t i=0;i<objects.size();++i) {
                ImGui::PushID((int)i); auto label=ToUtf8(objects[i].name);
                if(ImGui::Selectable(label.c_str(),selected==(int)i)) { selected=(int)i; s.lastSelection=-2; s.editing=false; }
                ImGui::PopID();
            }
            ImGui::Separator(); ImGui::TextUnformatted("Assets");
            if(ImGui::Button("Refresh")) Scan(s);
            ImGui::InputText("##asset",s.assetPath.data(),s.assetPath.size());
            if(a.browse) { ImGui::SameLine(); if(ImGui::SmallButton("Browse")) { auto p=a.browse(); if(!p.empty()) Set(s.assetPath,p.u8string()); } }
            if(ImGui::Button("Import file")) {
                auto input=fs::u8path(s.assetPath.data()); if(input.is_relative()) input=root/input;
                std::error_code ec; auto dir=root/"assets"; fs::create_directories(dir,ec);
                if((Image(input) || Ext(input)==".obj" || Ext(input)==".wgsl") && fs::copy_file(input,dir/input.filename(),fs::copy_options::none,ec)) { Scan(s); s.message="Asset imported"; }
                else s.message="Import failed or file already exists";
            }
            for(auto& p:s.assets) {
                auto name=p.filename().u8string(); ImGui::PushID(p.u8string().c_str());
                ImGui::Selectable(name.c_str(),false);
                if(ImGui::BeginDragDropSource()) { auto value=p.u8string(); ImGui::SetDragDropPayload("PINE_LAYOUT_ASSET",value.c_str(),value.size()+1); ImGui::TextUnformatted(name.c_str()); ImGui::EndDragDropSource(); }
                if(ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                    auto ray=LayoutRay{s.camera.position,LayoutForward(s.camera)}; Asset(s,p,ray,objects,selected,a);
                }
                ImGui::PopID();
            }
        }
        ImGui::EndChild(); ImGui::SameLine();
        float width=std::max(80.f,ImGui::GetContentRegionAvail().x-245-ImGui::GetStyle().ItemSpacing.x);
        if(ImGui::BeginChild("Layout viewport",ImVec2(width,height),ImGuiChildFlags_Borders,ImGuiWindowFlags_NoBackground)) {
            auto size=ImGui::GetContentRegionAvail();
            if(size.x>1 && size.y>1) {
                ImGui::InvisibleButton("##view",size,ImGuiButtonFlags_MouseButtonLeft|ImGuiButtonFlags_MouseButtonRight);
                auto p=ImGui::GetItemRectMin(); auto pos=main->Pos; auto scale=ImGui::GetIO().DisplayFramebufferScale;
                s.viewport={(p.x-pos.x)*scale.x,(p.y-pos.y)*scale.y,size.x*scale.x,size.y*scale.y};
                auto& io=ImGui::GetIO(); bool hover=ImGui::IsItemHovered(), active=ImGui::IsItemActive();
                auto rayAt=[&](ImVec2 m) { return LayoutScreenRay(s.camera,2*(m.x-p.x)/size.x-1,1-2*(m.y-p.y)/size.y,size.x/size.y); };
                if((hover || active) && ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
                    s.camera.yaw+=io.MouseDelta.x*.004; s.camera.pitch=std::clamp(s.camera.pitch-io.MouseDelta.y*.004,-1.55,1.55);
                    Vec3 d{};
                    auto key=[&](ImGuiKey k){return ImGui::IsKeyDown(k);};
                    if(key(ImGuiKey_W)) d=LAdd(d,LayoutForward(s.camera));
                    if(key(ImGuiKey_S)) d=LSub(d,LayoutForward(s.camera));
                    if(key(ImGuiKey_D)) d=LAdd(d,LayoutRight(s.camera));
                    if(key(ImGuiKey_A)) d=LSub(d,LayoutRight(s.camera));
                    if(key(ImGuiKey_E)) d.y+=1; if(key(ImGuiKey_Q)) d.y-=1;
                    s.camera.position=LAdd(s.camera.position,LMul(LUnit(d),s.camera.speed*std::min(.05f,io.DeltaTime)*(io.KeyShift?3:1)));
                }
                if(hover && io.MouseWheel) s.camera.speed=std::clamp(s.camera.speed*std::pow(1.2,(double)io.MouseWheel),.25,100.0);
                if(hover && !io.WantTextInput && !ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
                    if(ImGui::IsKeyPressed(ImGuiKey_F) && selected>=0 && selected<(int)objects.size()) Focus(s,objects[selected]);
                    if(io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z)) a.undo();
                    if(!s.editing && selected>=0 && selected<(int)objects.size()) {
                        int tool=ImGui::IsKeyPressed(ImGuiKey_G)?0:ImGui::IsKeyPressed(ImGuiKey_R)?1:ImGui::IsKeyPressed(ImGuiKey_S)?2:-1;
                        if(tool>=0) { StartTransform(s,objects[selected],tool,a); s.message="Move mouse, X/Y/Z to constrain, click to confirm, Esc to cancel"; }
                    }
                }
                if(s.editing && selected>=0 && selected<(int)objects.size()) {
                    if(ImGui::IsKeyPressed(ImGuiKey_X)) s.axis=0;
                    if(ImGui::IsKeyPressed(ImGuiKey_Y)) s.axis=1;
                    if(ImGui::IsKeyPressed(ImGuiKey_Z) && !io.KeyCtrl) s.axis=2;
                    if(ImGui::IsKeyPressed(ImGuiKey_Escape)) { Restore(s,objects[selected]); s.editing=false; a.changed(); }
                    else if(ImGui::IsMouseClicked(ImGuiMouseButton_Left)) { s.editing=false; a.changed(); }
                    else if(hover) { Transform(s,objects[selected],io.MouseDelta.x,io.MouseDelta.y,size.y); a.changed(); }
                } else if(hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    auto ray=rayAt(io.MousePos);
                    if(s.placing>=0) {
                        int n=s.placing; Mesh m=n==0?MakeCube():n==1?MakeSphere():n==2?MakePlane():MakeCylinder(n==4);
                        Add(s,objects,selected,a,std::move(m),FromUtf8(PrimitiveNames[n]),Placement(s,ray)); s.placing=-1;
                    } else { selected=LayoutPick(objects,ray); s.lastSelection=-2; }
                }
                if(ImGui::BeginDragDropTarget()) {
                    if(const auto* payload=ImGui::AcceptDragDropPayload("PINE_LAYOUT_ASSET"))
                        Asset(s,fs::u8path((const char*)payload->Data),rayAt(io.MousePos),objects,selected,a);
                    ImGui::EndDragDropTarget();
                }
                if(selected>=0 && selected<(int)objects.size()) {
                    auto& o=objects[selected]; auto* draw=ImGui::GetWindowDrawList(); draw->PushClipRect(p,{p.x+size.x,p.y+size.y},true);
                    if(!o.mesh.vertices.empty()) {
                        Vec3 lo=o.mesh.vertices[0],hi=lo;
                        for(auto v:o.mesh.vertices) { lo={std::min(lo.x,v.x),std::min(lo.y,v.y),std::min(lo.z,v.z)}; hi={std::max(hi.x,v.x),std::max(hi.y,v.y),std::max(hi.z,v.z)}; }
                        ImVec2 pts[8]; bool ok[8];
                        for(int i=0;i<8;++i) {
                            auto q=LayoutProject(s.camera,SceneTransform(o,{i&1?hi.x:lo.x,i&2?hi.y:lo.y,i&4?hi.z:lo.z}),size.x/size.y);
                            ok[i]=q.z>=0; pts[i]={p.x+(float)(q.x+1)*size.x/2,p.y+(float)(1-q.y)*size.y/2};
                        }
                        for(int i=0;i<8;++i) for(int bit=1;bit<=4;bit*=2) if(!(i&bit) && ok[i] && ok[i|bit])
                            draw->AddLine(pts[i],pts[i|bit],IM_COL32(255,185,65,255),1.5f);
                    }
                    draw->PopClipRect();
                }
            }
        }
        ImGui::EndChild(); ImGui::SameLine();
        if(ImGui::BeginChild("Layout inspector",ImVec2(0,height),ImGuiChildFlags_Borders)) {
            ImGui::TextUnformatted("Inspector");
            ImGui::TextWrapped("RMB + mouse to look. RMB + WASD to fly, Q/E down/up, Shift faster. Wheel changes speed. F focuses.");
            ImGui::Separator();
            if(selected>=0 && selected<(int)objects.size()) {
                auto& o=objects[selected];
                if(s.lastSelection!=selected) { Set(s.name,ToUtf8(o.name)); s.lastSelection=selected; }
                if(ImGui::InputText("Name",s.name.data(),s.name.size(),ImGuiInputTextFlags_EnterReturnsTrue)) {
                    a.remember(); o.name=FromUtf8(s.name.data()); a.changed();
                }
                auto edit=[&](const char* label,Vec3 value,auto apply) {
                    double v[]={value.x,value.y,value.z}; bool change=ImGui::DragScalarN(label,ImGuiDataType_Double,v,3,.05f);
                    if(ImGui::IsItemActivated()) a.remember();
                    if(change) { apply(Vec3{v[0],v[1],v[2]}); a.changed(); }
                };
                edit("Position",o.position,[&](Vec3 v){o.position=v;});
                edit("Rotation",LMul({o.rotationX,o.rotation,o.rotationZ},180/Pi),[&](Vec3 v){o.rotationX=v.x*Pi/180;o.rotation=v.y*Pi/180;o.rotationZ=v.z*Pi/180;});
                edit("Scale XYZ",LMul(o.scaleAxes,o.scale),[&](Vec3 v){o.scale=1;o.scaleAxes={std::max(.001,v.x),std::max(.001,v.y),std::max(.001,v.z)};});
                if(!o.image.empty()) ImGui::TextWrapped("Texture: %s",o.image.u8string().c_str());
                if(ImGui::Button("Assign typed texture")) {
                    auto path=fs::u8path(s.assetPath.data());
                    if(Image(path) && fs::is_regular_file(root/path)) { a.remember();o.image=path;o.shader.clear();a.changed(); }
                    else s.message="Enter a project-relative texture path in Assets";
                }
                ImGui::SameLine(); if(ImGui::SmallButton("Clear")) { a.remember();o.image.clear();a.changed(); }
                if(!o.shader.empty()) ImGui::TextWrapped("Shader: %s",o.shader.u8string().c_str());
                if(ImGui::Button("Assign typed WGSL")) {
                    auto path=fs::u8path(s.assetPath.data());
                    if(Ext(path)==".wgsl" && fs::is_regular_file(root/path)) { a.remember();o.shader=path;o.image.clear();a.changed(); }
                    else s.message="Enter a project-relative WGSL path in Assets";
                }
                ImGui::SameLine(); if(ImGui::SmallButton("Clear##shader")) { a.remember();o.shader.clear();a.changed(); }
                if(ImGui::Button("Duplicate")) { a.remember(); auto copy=o;copy.position.x+=2;objects.push_back(std::move(copy));selected=(int)objects.size()-1;a.changed(); }
                ImGui::SameLine(); if(ImGui::Button("Delete")) { a.remember();objects.erase(objects.begin()+selected);selected=-1;a.changed(); }
                const char* tools[]={"Move","Rotate","Scale"};
                for(int i=0;i<3;++i) { if(i) ImGui::SameLine(); if(ImGui::Button(tools[i])) { StartTransform(s,objects[selected],i,a); s.message="Move mouse in viewport to transform"; } }
                ImGui::TextWrapped("Viewport shortcuts G / R / S. X / Y / Z constrain. Click to apply, Esc to cancel.");
            } else ImGui::TextUnformatted("Select an object");
            ImGui::Separator(); ImGui::TextUnformatted("React export");
            ImGui::InputText("Name##export",s.exportName.data(),s.exportName.size());
            ImGui::Checkbox("Overwrite generated files",&s.overwrite);
            if(ImGui::Button("Export JSX + TSX")) {
                auto error=ExportSceneLayout(root,s.exportName.data(),objects,s.overwrite);
                s.message=error.empty()?"Exported JSX, TSX, scene and assets":error;
            }
        }
        ImGui::EndChild();
        ImGui::TextWrapped("%s",s.message.c_str());
    }
    ImGui::End();
}
