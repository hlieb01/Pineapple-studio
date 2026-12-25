#pragma once
#include <filesystem>
#include <string>
#include <vector>
struct LibraryEntry { std::string name,source,location,format; };
std::vector<LibraryEntry> LoadLibraries(const std::filesystem::path& root);
void AddLibrary(const std::filesystem::path& root,const LibraryEntry& entry);
void RemoveLibrary(const std::filesystem::path& root,size_t index);
void RefreshLibraries(const std::filesystem::path& root,const std::vector<LibraryEntry>& entries);
