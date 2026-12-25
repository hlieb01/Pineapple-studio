#pragma once
#include "scene.h"
#include <windows.h>
#include <functional>
#include <memory>

enum class StudioAction { Cube, Sphere, Plane, Delete, Duplicate, Save, Undo, Shader, Tools };
class ImGuiStudio {
public:
    ImGuiStudio(std::vector<SceneObject>& objects,int& selected,
        std::function<void()> remember,std::function<void()> changed,
        std::function<void()> selectionChanged,std::function<void(StudioAction)> action,
        std::function<std::string()> loadShader,std::function<void(const std::string&)> saveShader);
    ~ImGuiStudio();
    bool Open(HWND owner,const std::filesystem::path& root);
    bool IsOpen() const;
    bool IsWindowIconic() const;
    void ShowShader(const std::string& source);
    void Render();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
