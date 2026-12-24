#pragma once
#include "scene.h"

std::string DefaultShader();
bool WriteGpuPreview(const std::filesystem::path& root, const std::vector<SceneObject>& objects,
                     const std::string& overrideShader, std::filesystem::path& output);
