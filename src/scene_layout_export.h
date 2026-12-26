#pragma once
#include "scene.h"
#include <string>

// Returns an empty string on success. Existing output requires explicit overwrite.
std::string ExportSceneLayout(const std::filesystem::path& project,const std::string& name,
                              const std::vector<SceneObject>& objects,bool overwrite=false);
