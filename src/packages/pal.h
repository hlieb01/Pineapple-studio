#pragma once
#include <filesystem>
#include <string>

// Package operations throw std::runtime_error with a user-facing message on failure.
std::string PalLanguage(const std::string& extension);
void InitPal(const std::filesystem::path& folder,const std::string& language);
void PackPal(const std::filesystem::path& folder,const std::filesystem::path& archive);
void UnpackPal(const std::filesystem::path& archive,const std::filesystem::path& folder);
std::string InspectPal(const std::filesystem::path& archive);
