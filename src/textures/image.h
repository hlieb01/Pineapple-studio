#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>

// Pixels use 0xRRGGBB. Images are limited to 2048 pixels per side.
bool ReadTexture(const std::filesystem::path& file,int& width,int& height,std::vector<uint32_t>& pixels);
bool WriteTexture(const std::filesystem::path& file,int width,int height,const std::vector<uint32_t>& pixels);
