#include "editor/sdl_layout_window.h"
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_wgpu.h>

SdlLayoutWindow::~SdlLayoutWindow() { Close(); }
bool SdlLayoutWindow::Open(std::string& error) {
    if(window) { SDL_RaiseWindow(window); return true; }
    SDL_WindowFlags flags=SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY;
#ifdef __APPLE__
    flags|=SDL_WINDOW_METAL;
#endif
    window=SDL_CreateWindow("Scene Layout Maker",1200,760,flags);
    if(!window) { error=SDL_GetError(); return false; }
    gpu=std::make_unique<SdlWebGpu>();
    if(!gpu->Open(window,error)) { gpu.reset();SDL_DestroyWindow(window);window=nullptr;return false; }
    auto* previous=ImGui::GetCurrentContext();
    context=ImGui::CreateContext(); ImGui::SetCurrentContext(context);
    auto& io=ImGui::GetIO(); io.IniFilename=nullptr; io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();
    bool platform=ImGui_ImplSDL3_InitForOther(window);
    ImGui_ImplWGPU_InitInfo info; info.Device=gpu->Device(); info.RenderTargetFormat=gpu->Format();
    info.DepthStencilFormat=WGPUTextureFormat_Depth24Plus;
    bool renderer=platform && ImGui_ImplWGPU_Init(&info);
    if(!renderer) {
        if(platform) ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext(context);context=nullptr;ImGui::SetCurrentContext(previous);
        gpu.reset();SDL_DestroyWindow(window);window=nullptr;error="Cannot initialize layout UI";return false;
    }
    ImGui::SetCurrentContext(previous); return true;
}
void SdlLayoutWindow::Close() {
    if(!window) return;
    auto* previous=ImGui::GetCurrentContext();
    if(context) {
        ImGui::SetCurrentContext(context); ImGui_ImplWGPU_Shutdown(); ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext(context); if(previous==context) previous=nullptr;
        context=nullptr; ImGui::SetCurrentContext(previous);
    }
    gpu.reset();SDL_DestroyWindow(window);window=nullptr;state=SceneLayoutState{};
}
bool SdlLayoutWindow::Process(const SDL_Event& event) {
    if(!window || SDL_GetWindowFromEvent(&event)!=window) return false;
    if(event.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED) { Close();return true; }
    auto* previous=ImGui::GetCurrentContext(); ImGui::SetCurrentContext(context);
    ImGui_ImplSDL3_ProcessEvent(&event); ImGui::SetCurrentContext(previous); return true;
}
void SdlLayoutWindow::Render(const std::filesystem::path& root,std::vector<SceneObject>& objects,int& selected,const SceneLayoutActions& actions,const std::string& preview) {
    if(!window || !context) return;
    int w=0,h=0; SDL_GetWindowSizeInPixels(window,&w,&h); if(w<=0 || h<=0) return;
    auto* previous=ImGui::GetCurrentContext(); ImGui::SetCurrentContext(context);
    ImGui_ImplWGPU_NewFrame(); ImGui_ImplSDL3_NewFrame(); ImGui::NewFrame();
    DrawSceneLayout(state,root,objects,selected,actions); ImGui::Render();
    StudioCamera camera; camera.layout=state.camera;
    LayoutRect v=state.viewport; gpu->Render(w,h,{v.x,v.y,v.width,v.height},camera,root,objects,selected,preview,ImGui::GetDrawData());
    if(!gpu->Error().empty()) state.message=gpu->Error();
    ImGui::SetCurrentContext(previous);
}
