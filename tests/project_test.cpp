#include "../src/project.h"
#include "../src/scene.h"
#include "../src/paint.h"
#include "../src/gpu_preview.h"
#include "../src/layout_camera.h"
#include "../src/scene_layout_export.h"
#include "../src/shaders/source.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>

namespace fs = std::filesystem;
std::string Read(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
int main(int argc, char** argv)
{
    if (argc != 2) return 1;
    fs::path base = fs::path(argv[1]) / std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    fs::create_directories(base);
    ProjectSettings settings;
    settings.name = L"Game";
    settings.phaserUrl = L"https://example.org/phaser.js";
    settings.customUrl = L"https://example.org/game.wasm";
    settings.customType = 2;
    fs::path file;
    if (!CreateProject(base, settings, file).empty()) return 2;
    ProjectSettings loaded;
    if (!LoadProject(file, loaded).empty() || loaded.customUrl != settings.customUrl ||
        loaded.customType != 2 || loaded.phaserUrl != settings.phaserUrl) return 3;
    auto loader = Read(file.parent_path() / L"src" / L"pineapple-loader.js");
    auto source = Read(file.parent_path() / L"src" / L"main.ts");
    if (loader.find("WebAssembly.instantiate") == std::string::npos ||
        loader.find("api.library = loadWasm(url)") == std::string::npos ||
        source.find("new Phaser.Game") == std::string::npos) return 4;
    if (CreateProject(base, settings, file).empty()) return 5;
    settings.name = L"Invalid";
    settings.customUrl = L"javascript:invalid";
    if (CreateProject(base, settings, file).empty() || fs::exists(base / L"Invalid")) return 6;
    fs::path legacy = base / L"Legacy";
    fs::create_directory(legacy);
    std::ofstream(legacy / L"index.html") << "<!doctype html>";
    std::ofstream(legacy / L"old.pineapple", std::ios::binary) << "PINEAPPLE 1\n\"Old\"\n1 0\n\"\"\n\"\"\n";
    if (!LoadProject(legacy / L"old.pineapple", loaded).empty() ||
        loaded.name != L"Old" || !loaded.customUrl.empty()) return 7;
    if (Read(file.parent_path() / L"src" / L"pineapple-kit.js").find("export function createWorld") == std::string::npos) return 8;
    ProjectSettings stack;
    stack.name=L"NextGame"; stack.runtime=1; stack.framework=2; stack.webgpu=true;
    fs::path nextFile;
    if (!CreateProject(base,stack,nextFile).empty()) return 9;
    if (!LoadProject(nextFile,loaded).empty() || loaded.framework!=2 || !loaded.webgpu ||
        !fs::exists(nextFile.parent_path()/L"app"/L"page.tsx") ||
        !fs::exists(nextFile.parent_path()/L"public"/L"shaders"/L"screen.wgsl") ||
        !fs::exists(nextFile.parent_path()/L"pineapple-build.cmd")) return 10;
    SceneObject cube;
    cube.name=L"Cube"; cube.mesh=MakeCube(); cube.position.x=2;
    auto sceneFile=base/L"test.scene";
    std::vector<SceneObject> objects{cube}, restored;
    if(!SaveScene(sceneFile,objects) || !ReadScene(sceneFile,restored) ||
       restored.size()!=1 || restored[0].mesh.vertices.size()!=8 || restored[0].position.x!=2) return 11;
    auto objFile=base/L"cube.obj";
    Mesh mesh;
    if(!WriteObj(objFile,cube.mesh) || !ReadObj(objFile,mesh) || mesh.faces.size()!=6) return 12;
    PaintImage image, copy;
    image.Reset(32,32); image.Stroke(4,4,20,20,2,0x00ff00);
    auto bmp=base/L"paint.bmp";
    if(!image.Save(bmp) || !copy.Load(bmp) || copy.width!=32 || copy.pixels!=image.pixels) return 13;
    fs::path preview;
    if(!WriteGpuPreview(base,objects,"",preview) || Read(preview).find("createRenderPipelineAsync")==std::string::npos) return 14;
    if(!ExportSceneJson(base/L"scene.json",objects) ||
       Read(base/L"scene.json").find("\"vertices\"")==std::string::npos) return 15;
    cube.position={0,0,0}; cube.rotationX=.4; cube.rotationZ=.2; cube.scaleAxes={2,3,4};
    if(!SaveScene(sceneFile,{cube}) || !ReadScene(sceneFile,restored) ||
       restored[0].rotationX!=.4 || restored[0].scaleAxes.z!=4) return 16;
    LayoutCamera camera; camera.position={0,0,5}; camera.yaw=0; camera.pitch=0;
    auto ray=LayoutScreenRay(camera,0,0,1);
    SceneObject pick; pick.mesh=MakeCube();
    if(LayoutPick({pick},ray)!=0 || std::abs(LayoutProject(camera,{0,0,0},1).x)>1e-6) return 17;
    auto normalized=NormalizeWgsl("struct A { value: vec2\\<f32>, };\\\nlet d = 0.01 / d;");
    if(normalized.find("vec2<f32>")==std::string::npos || normalized.find("max(d, 0.0001)")==std::string::npos) return 18;
    if(!ExportSceneLayout(base,"test",{cube}).empty() ||
       !fs::exists(base/"scene-layout"/"test"/"SceneLayoutJS.jsx") ||
       !fs::exists(base/"scene-layout"/"test"/"SceneLayoutTS.tsx") ||
       !fs::exists(base/"public"/"scene-layout"/"test"/"scene.json")) return 19;
    if(ExportSceneLayout(base,"test",{cube}).empty()) return 20;
    std::cout << "Project template checks passed.\n";
    return 0;
}
