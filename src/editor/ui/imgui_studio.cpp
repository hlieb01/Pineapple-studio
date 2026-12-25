#include "imgui_studio.h"
#include "webgpu_renderer.h"
#include "gpu_preview.h"
#include "textio.h"
#include "resource.h"
#include "studio_tools.h"
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_wgpu.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);

struct ImGuiStudio::Impl {
    std::vector<SceneObject>& objects;
    int& selected;
    std::function<void()> remember,changed,selectionChanged;
    std::function<void(StudioAction)> action;
    std::function<std::string()> loadShader;
    std::function<void(const std::string&)> saveShader;
    std::unique_ptr<EditorWebGpuRenderer> renderer;
    std::filesystem::path projectRoot;
    HWND window=nullptr;
    bool initialized=false,vertices=false,shaderWindow=false,shaderPreview=false,demo=false;
    int vertex=0;
    EditorCamera camera;
    EditorViewport viewport;
    std::array<char,65536> shaderBuffer{};
    std::string previewSource;

    Impl(std::vector<SceneObject>& o,int& s,std::function<void()> r,std::function<void()> c,
        std::function<void()> sc,std::function<void(StudioAction)> a,
        std::function<std::string()> load,std::function<void(const std::string&)> save)
        :objects(o),selected(s),remember(std::move(r)),changed(std::move(c)),
         selectionChanged(std::move(sc)),action(std::move(a)),loadShader(std::move(load)),saveShader(std::move(save)) {
        SetShader(DefaultShader());
    }
    void SetShader(const std::string& text) {
        size_t n=std::min(text.size(),shaderBuffer.size()-1);
        std::memcpy(shaderBuffer.data(),text.data(),n); shaderBuffer[n]=0;
        if(shaderPreview) previewSource=shaderBuffer.data();
    }
    static LRESULT CALLBACK Proc(HWND w,UINT m,WPARAM wp,LPARAM lp) {
        auto* self=(Impl*)GetWindowLongPtrW(w,GWLP_USERDATA);
        if(m==WM_NCCREATE) {
            self=(Impl*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(w,GWLP_USERDATA,(LONG_PTR)self);
        }
        if(self && self->initialized && ImGui_ImplWin32_WndProcHandler(w,m,wp,lp)) return TRUE;
        if(self && m==WM_SIZE && wp!=SIZE_MINIMIZED && self->renderer)
            self->renderer->Resize(LOWORD(lp),HIWORD(lp));
        if(self && m==WM_DESTROY) { self->window=nullptr; return 0; }
        if(m==WM_ERASEBKGND) return 1;
        return DefWindowProcW(w,m,wp,lp);
    }
    void Shutdown() {
        if(initialized) {
            ImGui_ImplWGPU_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
            initialized=false;
        }
        renderer.reset();
        if(window) { auto w=window; window=nullptr; DestroyWindow(w); }
    }
    bool Open(HWND owner,const std::filesystem::path& root) {
        if(window) { SetForegroundWindow(window); return true; }
        projectRoot=root;
        WNDCLASSW wc{}; wc.lpfnWndProc=Proc; wc.hInstance=GetModuleHandleW(nullptr);
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        wc.hIcon=LoadIconW(wc.hInstance,MAKEINTRESOURCEW(IDI_APP_ICON));
        wc.lpszClassName=L"PineappleImGuiStudio"; RegisterClassW(&wc);
        window=CreateWindowExW(0,wc.lpszClassName,L"Pineapple-1x Studio",WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT,CW_USEDEFAULT,1150,720,owner,nullptr,wc.hInstance,this);
        if(!window) return false;
        renderer=std::make_unique<EditorWebGpuRenderer>();
        std::string error;
        if(!renderer->Open(window,root,error)) {
            MessageBoxW(owner,FromUtf8(error).c_str(),L"WebGPU",MB_OK|MB_ICONWARNING);
            Shutdown(); return false;
        }
        IMGUI_CHECKVERSION(); ImGui::CreateContext();
        auto& io=ImGui::GetIO(); io.IniFilename=nullptr;
        io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;
        wchar_t windows[MAX_PATH]{};
        if(GetWindowsDirectoryW(windows,MAX_PATH)) {
            auto font=ToUtf8(std::wstring(windows)+L"\\Fonts\\segoeui.ttf");
            io.Fonts->AddFontFromFileTTF(font.c_str(),17,nullptr,io.Fonts->GetGlyphRangesCyrillic());
        }
        ImGui::StyleColorsDark();
        if(!ImGui_ImplWin32_Init(window)) { ImGui::DestroyContext(); Shutdown(); return false; }
        ImGui_ImplWGPU_InitInfo info;
        info.Device=renderer->Device(); info.RenderTargetFormat=renderer->Format();
        info.DepthStencilFormat=WGPUTextureFormat_Depth24Plus; info.NumFramesInFlight=3;
        if(!ImGui_ImplWGPU_Init(&info)) {
            ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext(); Shutdown(); return false;
        }
        initialized=true; ShowWindow(window,SW_SHOW); UpdateWindow(window); return true;
    }
    ImVec2 Project(Vec3 p,ImVec2 center,float k) const {
        double x=p.x*std::cos(camera.yaw)-p.z*std::sin(camera.yaw);
        double z=p.x*std::sin(camera.yaw)+p.z*std::cos(camera.yaw);
        double y=p.y*std::cos(camera.pitch)-z*std::sin(camera.pitch);
        return {center.x+(float)(x*k),center.y-(float)(y*k)};
    }
    Vec3 World(const SceneObject& o,Vec3 v) const {
        double c=std::cos(o.rotation),s=std::sin(o.rotation);
        return {o.position.x+(v.x*c-v.z*s)*o.scale,o.position.y+v.y*o.scale,
                o.position.z+(v.x*s+v.z*c)*o.scale};
    }
    void View(ImVec2 size) {
        ImGui::InvisibleButton("scene-view",size,ImGuiButtonFlags_MouseButtonLeft|ImGuiButtonFlags_MouseButtonRight);
        auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
        auto origin=ImGui::GetMainViewport()->Pos;
        viewport={a.x-origin.x,a.y-origin.y,size.x,size.y};
        ImVec2 center((a.x+b.x)/2,(a.y+b.y)/2);
        float k=std::min(size.x,size.y)*.15f*(float)camera.zoom;
        auto& io=ImGui::GetIO();
        if(ImGui::IsItemHovered()) camera.zoom=std::clamp(camera.zoom*std::pow(1.15,(double)io.MouseWheel),.1,8.0);
        if(ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Right,0)) {
            camera.yaw+=io.MouseDelta.x*.01;
            camera.pitch=std::clamp(camera.pitch+io.MouseDelta.y*.01,-1.5,1.5);
        }
        if(!shaderPreview && ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            float best=45*45; int hit=-1,vi=0;
            for(size_t n=0;n<objects.size();++n) {
                if(vertices && (int)n!=selected) continue;
                const auto& o=objects[n];
                auto test=[&](ImVec2 p,int index) {
                    float x=p.x-io.MousePos.x,y=p.y-io.MousePos.y,d=x*x+y*y;
                    if(d<best) { best=d; hit=(int)n; vi=index; }
                };
                if(!vertices) test(Project(o.position,center,k),0);
                for(size_t j=0;j<o.mesh.vertices.size();++j) test(Project(World(o,o.mesh.vertices[j]),center,k),(int)j);
            }
            if(hit>=0) { selected=hit; vertex=vi; selectionChanged(); }
        }
        if(vertices && !shaderPreview && selected>=0 && selected<(int)objects.size()) {
            auto* draw=ImGui::GetWindowDrawList(); draw->PushClipRect(a,b,true);
            const auto& o=objects[selected];
            for(size_t j=0;j<o.mesh.vertices.size();++j)
                draw->AddCircleFilled(Project(World(o,o.mesh.vertices[j]),center,k),3,
                    (int)j==vertex?IM_COL32(255,190,40,255):IM_COL32(76,223,155,255));
            draw->PopClipRect();
        }
    }
    void Inspector() {
        if(selected<0 || selected>=(int)objects.size()) { ImGui::TextUnformatted("Выберите объект"); return; }
        auto& o=objects[selected]; ImGui::TextUnformatted(ToUtf8(o.name).c_str());
        double p[]={o.position.x,o.position.y,o.position.z};
        bool edit=ImGui::DragScalarN("Position",ImGuiDataType_Double,p,3,.05f);
        if(ImGui::IsItemActivated()) remember();
        if(edit) { o.position={p[0],p[1],p[2]}; changed(); }
        double rot=o.rotation*180/3.141592653589793;
        edit=ImGui::DragScalar("Rotation Y",ImGuiDataType_Double,&rot,.5f);
        if(ImGui::IsItemActivated()) remember();
        if(edit) { o.rotation=rot*3.141592653589793/180; changed(); }
        double scale=o.scale;
        edit=ImGui::DragScalar("Scale",ImGuiDataType_Double,&scale,.02f);
        if(ImGui::IsItemActivated()) remember();
        if(edit) { o.scale=std::clamp(scale,.01,1000.0); changed(); }
        ImGui::Separator(); ImGui::Text("Vertices: %zu",o.mesh.vertices.size());
        ImGui::Text("Faces: %zu",o.mesh.faces.size());
        ImGui::Checkbox("Вершины",&vertices);
        if(vertices && !o.mesh.vertices.empty()) {
            vertex=std::clamp(vertex,0,(int)o.mesh.vertices.size()-1);
            ImGui::SliderInt("Vertex",&vertex,0,(int)o.mesh.vertices.size()-1);
            auto& v=o.mesh.vertices[vertex]; double pos[]={v.x,v.y,v.z};
            edit=ImGui::DragScalarN("Local",ImGuiDataType_Double,pos,3,.02f);
            if(ImGui::IsItemActivated()) remember();
            if(edit) { v={pos[0],pos[1],pos[2]}; changed(); }
        }
        if(!o.shader.empty()) ImGui::TextWrapped("WGSL: %s",ToUtf8(o.shader.wstring()).c_str());
        if(!o.image.empty()) ImGui::TextWrapped("Image: %s",ToUtf8(o.image.wstring()).c_str());
        if(ImGui::Button("Назначить WGSL")) action(StudioAction::Shader);
    }
    void ShaderEditor() {
        if(!shaderWindow) return;
        ImGui::SetNextWindowSize(ImVec2(560,430),ImGuiCond_FirstUseEver);
        if(ImGui::Begin("WGSL editor",&shaderWindow)) {
            if(ImGui::Button("Открыть")) { auto text=loadShader(); if(!text.empty()) SetShader(text); }
            ImGui::SameLine(); if(ImGui::Button("Сохранить")) saveShader(shaderBuffer.data());
            ImGui::SameLine(); if(ImGui::Button("Применить")) { previewSource=shaderBuffer.data(); shaderPreview=true; }
            if(ImGui::Checkbox("Предпросмотр в viewport",&shaderPreview)) previewSource=shaderPreview?shaderBuffer.data():"";
            ImGui::InputTextMultiline("##wgsl",shaderBuffer.data(),shaderBuffer.size(),ImGui::GetContentRegionAvail());
            if(!renderer->Error().empty()) ImGui::TextWrapped("%s",renderer->Error().c_str());
        }
        ImGui::End();
    }
    void Draw() {
        if(!initialized || !window || IsIconic(window)) return;
        PrepareStudioTools(); ImGui_ImplWGPU_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
        auto* main=ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(main->WorkPos); ImGui::SetNextWindowSize(main->WorkSize);
        auto flags=ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove|
                   ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_MenuBar;
        viewport={};
        if(ImGui::Begin("Pineapple Studio",nullptr,flags)) {
            if(ImGui::BeginMenuBar()) {
                if(ImGui::BeginMenu("Сцена")) {
                    if(ImGui::MenuItem("Сохранить")) action(StudioAction::Save);
                    if(ImGui::MenuItem("Отменить")) action(StudioAction::Undo);
                    ImGui::EndMenu();
                }
                if(ImGui::BeginMenu("Вид")) {
                    if(ImGui::MenuItem("Сбросить камеру")) camera={};
                    ImGui::MenuItem("Редактор WGSL",nullptr,&shaderWindow);
                    ImGui::MenuItem("Демо Dear ImGui",nullptr,&demo);
                    ImGui::EndMenu();
                }
                ImGui::EndMenuBar();
            }
            if(auto avatar=renderer->Avatar()) {
                ImGui::Image((ImTextureID)(uintptr_t)avatar,ImVec2(30,30)); ImGui::SameLine();
            }
            if(ImGui::Button("Куб")) action(StudioAction::Cube);
            ImGui::SameLine(); if(ImGui::Button("Сфера")) action(StudioAction::Sphere);
            ImGui::SameLine(); if(ImGui::Button("Плоскость")) action(StudioAction::Plane);
            ImGui::SameLine(); if(ImGui::Button("Копия")) action(StudioAction::Duplicate);
            ImGui::SameLine(); if(ImGui::Button("Удалить")) action(StudioAction::Delete);
            ImGui::SameLine(); if(ImGui::Button("WGSL")) shaderWindow=!shaderWindow;
            ImGui::SameLine(); if(ImGui::Button("Инструменты")) action(StudioAction::Tools);
            ImGui::SameLine(); if(ImGui::Button("Pineapple Tools")) ToggleStudioTools();
            ImGui::SameLine();
            if(ImGui::Checkbox("WGSL preview",&shaderPreview)) {
                previewSource=shaderPreview?shaderBuffer.data():"";
                if(shaderPreview) shaderWindow=true;
            }
            ImGui::Separator();
            float height=ImGui::GetContentRegionAvail().y;
            if(ImGui::BeginChild("Hierarchy",ImVec2(205,height),ImGuiChildFlags_Borders)) {
                ImGui::TextUnformatted("Иерархия"); ImGui::Separator();
                for(size_t i=0;i<objects.size();++i) {
                    ImGui::PushID((int)i);
                    auto name=ToUtf8(objects[i].name);
                    if(ImGui::Selectable(name.c_str(),selected==(int)i)) {
                        selected=(int)i; vertex=0; selectionChanged();
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndChild(); ImGui::SameLine();
            float width=std::max(100.f,ImGui::GetContentRegionAvail().x-275-ImGui::GetStyle().ItemSpacing.x);
            if(ImGui::BeginChild("Viewport",ImVec2(width,height),ImGuiChildFlags_Borders,ImGuiWindowFlags_NoBackground)) {
                auto avail=ImGui::GetContentRegionAvail();
                if(avail.x>0 && avail.y>0) View(avail);
            }
            ImGui::EndChild(); ImGui::SameLine();
            if(ImGui::BeginChild("Inspector",ImVec2(0,height),ImGuiChildFlags_Borders)) {
                ImGui::TextUnformatted("Инспектор"); ImGui::Separator(); Inspector();
                ImGui::TextWrapped("ПКМ вращает вид. Колесо меняет масштаб.");
            }
            ImGui::EndChild();
        }
        ImGui::End(); ShaderEditor(); if(demo) ImGui::ShowDemoWindow(&demo);
        DrawStudioTools(projectRoot,[&](const std::string& s) { previewSource=s; shaderPreview=!s.empty(); });
        ImGui::Render();
        renderer->Render(viewport,camera,objects,selected,shaderPreview?previewSource:"",ImGui::GetDrawData());
    }
};
ImGuiStudio::ImGuiStudio(std::vector<SceneObject>& o,int& s,std::function<void()> r,
    std::function<void()> c,std::function<void()> sc,std::function<void(StudioAction)> a,
    std::function<std::string()> load,std::function<void(const std::string&)> save)
    :impl(std::make_unique<Impl>(o,s,std::move(r),std::move(c),std::move(sc),std::move(a),std::move(load),std::move(save))) {}
ImGuiStudio::~ImGuiStudio() { impl->Shutdown(); }
bool ImGuiStudio::Open(HWND owner,const std::filesystem::path& root) { return impl->Open(owner,root); }
bool ImGuiStudio::IsOpen() const { return impl->window!=nullptr; }
bool ImGuiStudio::IsWindowIconic() const { return impl->window && IsIconic(impl->window); }
void ImGuiStudio::ShowShader(const std::string& source) {
    impl->SetShader(source); impl->previewSource=source; impl->shaderPreview=true; impl->shaderWindow=true;
    if(impl->window) { ShowWindow(impl->window,SW_RESTORE); SetForegroundWindow(impl->window); }
}
void ImGuiStudio::Render() { impl->Draw(); }
