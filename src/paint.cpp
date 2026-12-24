#include "paint.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <fstream>

void PaintImage::Reset(int w, int h) {
    width=w; height=h; pixels.assign((size_t)w*h, 0x00ffffff);
}
void PaintImage::Stroke(int x0, int y0, int x1, int y1, int radius, std::uint32_t color) {
    int steps = std::max(std::abs(x1-x0), std::abs(y1-y0));
    for (int i=0; i<=steps; ++i) {
        double t=steps ? (double)i/steps : 0;
        int x=(int)std::round(x0+(x1-x0)*t), y=(int)std::round(y0+(y1-y0)*t);
        for (int dy=-radius; dy<=radius; ++dy) for (int dx=-radius; dx<=radius; ++dx) {
            int xx=x+dx, yy=y+dy;
            if (dx*dx+dy*dy<=radius*radius && xx>=0 && yy>=0 && xx<width && yy<height)
                pixels[(size_t)yy*width+xx] = color & 0xffffff;
        }
    }
}
bool PaintImage::Load(const std::filesystem::path& path) {
    HBITMAP bitmap = (HBITMAP)LoadImageW(nullptr, path.c_str(), IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE|LR_CREATEDIBSECTION);
    if (!bitmap) return false;
    BITMAP info{};
    GetObjectW(bitmap, sizeof(info), &info);
    if (info.bmWidth<=0 || info.bmHeight<=0 || info.bmWidth>4096 || info.bmHeight>4096) {
        DeleteObject(bitmap); return false;
    }
    BITMAPINFO bi{};
    bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth=info.bmWidth; bi.bmiHeader.biHeight=-info.bmHeight;
    bi.bmiHeader.biPlanes=1; bi.bmiHeader.biBitCount=32; bi.bmiHeader.biCompression=BI_RGB;
    std::vector<std::uint32_t> data((size_t)info.bmWidth*info.bmHeight);
    HDC dc=GetDC(nullptr);
    int rows=GetDIBits(dc, bitmap, 0, info.bmHeight, data.data(), &bi, DIB_RGB_COLORS);
    ReleaseDC(nullptr, dc); DeleteObject(bitmap);
    if (!rows) return false;
    width=info.bmWidth; height=info.bmHeight; pixels=std::move(data); return true;
}
bool PaintImage::Save(const std::filesystem::path& path) const {
    if (pixels.size() != (size_t)width*height) return false;
    BITMAPFILEHEADER file{};
    BITMAPINFOHEADER info{};
    info.biSize=sizeof(info); info.biWidth=width; info.biHeight=-height;
    info.biPlanes=1; info.biBitCount=32; info.biCompression=BI_RGB;
    info.biSizeImage=(DWORD)(pixels.size()*sizeof(std::uint32_t));
    file.bfType=0x4d42; file.bfOffBits=sizeof(file)+sizeof(info);
    file.bfSize=file.bfOffBits+info.biSizeImage;
    std::ofstream out(path, std::ios::binary);
    out.write((char*)&file, sizeof(file)); out.write((char*)&info, sizeof(info));
    out.write((const char*)pixels.data(), info.biSizeImage);
    out.close(); return !!out;
}
