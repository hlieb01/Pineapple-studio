#pragma once
#include <filesystem>
#include <string>
#include <vector>

struct Vec3 { double x = 0, y = 0, z = 0; };
struct Mesh {
    std::vector<Vec3> vertices;
    std::vector<std::vector<int>> faces;
};
struct SceneObject {
    std::wstring name;
    Mesh mesh;
    Vec3 position;
    double rotation = 0, scale = 1;
    std::filesystem::path image;
    std::filesystem::path shader;
    double rotationX=0, rotationZ=0;
    Vec3 scaleAxes{1,1,1};
};
Vec3 SceneTransform(const SceneObject& object,Vec3 point);
Mesh MakeCube();
Mesh MakeSphere();
Mesh MakeCylinder(bool cone=false);
Mesh MakePlane();
bool ReadObj(const std::filesystem::path& path, Mesh& mesh);
bool WriteObj(const std::filesystem::path& path, const Mesh& mesh);
bool SaveScene(const std::filesystem::path& path, const std::vector<SceneObject>& objects);
bool ReadScene(const std::filesystem::path& path, std::vector<SceneObject>& objects);
bool ExportSceneJson(const std::filesystem::path& path, const std::vector<SceneObject>& objects);
