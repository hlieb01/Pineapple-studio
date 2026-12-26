#pragma once
#include "scene.h"
#include "layout_camera.h"
#include <SDL3/SDL.h>
#include <webgpu/webgpu.h>
#include <memory>

struct ImDrawData;
struct StudioViewport { float x=0,y=0,width=0,height=0; };
struct StudioCamera { double yaw=.55,pitch=.38,zoom=1; LayoutCamera layout; };

class SdlWebGpu {
public:
    SdlWebGpu();
    ~SdlWebGpu();
    bool Open(SDL_Window* window,std::string& error);
    WGPUDevice Device() const;
    WGPUTextureFormat Format() const;
    const std::string& Error() const;
    void Render(int width,int height,const StudioViewport& viewport,const StudioCamera& camera,
                const std::filesystem::path& root,const std::vector<SceneObject>& objects,
                int selected,const std::string& preview,ImDrawData* ui);
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
