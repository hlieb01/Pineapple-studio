#pragma once
#include <filesystem>
#include <string>

struct ProjectSettings {
    std::wstring name;
    bool html5 = true;
    bool typescript = true;
    std::wstring threeUrl;
    std::wstring phaserUrl;
    std::wstring customUrl;
    int customType = 0; // 0 = script, 1 = module, 2 = WebAssembly
    int runtime = 0; // 0 = browser, 1 = Node, 2 = Bun, 3 = Deno
    int framework = 0; // 0 = vanilla, 1 = React, 2 = Next
    bool webgpu = false;
    std::string markup; // Empty keeps the legacy HTML/HTML5 selection.
    std::string language; // Empty derives JavaScript/TypeScript from typescript.
};

std::wstring CreateProject(const std::filesystem::path& parent, const ProjectSettings& settings,
                           std::filesystem::path& projectFile);
std::wstring LoadProject(const std::filesystem::path& projectFile, ProjectSettings& settings);
