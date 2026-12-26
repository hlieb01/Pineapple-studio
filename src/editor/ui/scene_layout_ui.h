#pragma once
#include "layout_camera.h"
#include <array>
#include <functional>
#include <string>

struct LayoutRect { float x=0,y=0,width=0,height=0; };
struct SceneLayoutState {
    LayoutCamera camera;
    LayoutRect viewport;
    int tool=0,axis=-1,placing=-1,lastSelection=-2;
    bool snap=false,overwrite=false,editing=false;
    double snapStep=1,dx=0,dy=0;
    Vec3 originalPosition,originalAxes;
    double originalScale=1,originalX=0,originalY=0,originalZ=0;
    std::array<char,512> name{},assetPath{},exportName{};
    std::vector<std::filesystem::path> assets;
    std::filesystem::path root;
    std::string message;
    SceneLayoutState() { camera.enabled=true; const char* s="main"; std::copy(s,s+5,exportName.begin()); }
};
struct SceneLayoutActions {
    std::function<void()> remember,changed,save,undo;
    std::function<std::filesystem::path()> browse;
    std::function<void()> tools,shader;
};
void DrawSceneLayout(SceneLayoutState& state,const std::filesystem::path& root,
                     std::vector<SceneObject>& objects,int& selected,const SceneLayoutActions& actions);
