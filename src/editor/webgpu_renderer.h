#pragma once
#include "scene.h"
#include "layout_camera.h"
#include <windows.h>
#include <webgpu/webgpu.h>
#include <memory>
#include <string>

struct ImDrawData;
struct EditorViewport { float x=0,y=0,width=0,height=0; };
struct EditorCamera { double yaw=.55,pitch=.38,zoom=1; LayoutCamera layout; };

// Owns the single WebGPU device and surface used by both scene and UI.
class EditorWebGpuRenderer {
public:
    EditorWebGpuRenderer();
    ~EditorWebGpuRenderer();
    bool Open(HWND window,const std::filesystem::path& root,std::string& error);
    WGPUDevice Device() const;
    WGPUTextureFormat Format() const;
    WGPUTextureView Avatar() const;
    const std::string& Error() const;
    void Resize(unsigned width,unsigned height);
    void Render(const EditorViewport& viewport,const EditorCamera& camera,
                const std::vector<SceneObject>& objects,int selected,
                const std::string& shaderPreview,ImDrawData* ui);
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
