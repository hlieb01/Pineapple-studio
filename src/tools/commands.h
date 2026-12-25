#pragma once
#include <filesystem>
#include <string>
#include <vector>
std::vector<std::string> SplitCommand(const std::string& line);
std::string RunPineappleCommand(const std::vector<std::string>& args,const std::filesystem::path& root);
void ImportFont(const std::filesystem::path& root,const std::filesystem::path& source);
