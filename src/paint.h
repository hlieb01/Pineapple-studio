#pragma once
#include <filesystem>
#include <cstdint>
#include <vector>

struct PaintImage {
    int width = 512, height = 512;
    std::vector<std::uint32_t> pixels;
    void Reset(int w=512, int h=512);
    void Stroke(int x0, int y0, int x1, int y1, int radius, std::uint32_t color);
    bool Load(const std::filesystem::path& path);
    bool Save(const std::filesystem::path& path) const;
};
