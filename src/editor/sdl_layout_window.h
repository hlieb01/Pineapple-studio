#pragma once
#include "editor/sdl_webgpu.h"
#include "editor/ui/scene_layout_ui.h"
#include <memory>
struct ImGuiContext;

class SdlLayoutWindow {
public:
    ~SdlLayoutWindow();
    bool Open(std::string& error);
    void Close();
    bool Process(const SDL_Event& event);
    void Render(const std::filesystem::path& root,std::vector<SceneObject>& objects,int& selected,const SceneLayoutActions& actions,const std::string& preview);
private:
    SDL_Window* window=nullptr;
    ImGuiContext* context=nullptr;
    std::unique_ptr<SdlWebGpu> gpu;
    SceneLayoutState state;
};
