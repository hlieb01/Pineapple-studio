#pragma once
#include <filesystem>
#include <functional>
#include <string>
void ToggleStudioTools();
void PrepareStudioTools();
void DrawStudioTools(const std::filesystem::path& root,const std::function<void(const std::string&)>& preview);
void DrawTextureTools(const std::filesystem::path& root,std::string& message);
