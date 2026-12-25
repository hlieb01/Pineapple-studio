#include "paint.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>

void PaintImage::Reset(int w,int h) {
    width=w; height=h; pixels.assign((size_t)w*h,0x00ffffff);
}
void PaintImage::Stroke(int x0,int y0,int x1,int y1,int radius,std::uint32_t color) {
    int steps=std::max(std::abs(x1-x0),std::abs(y1-y0));
    for(int i=0;i<=steps;++i) {
        double t=steps?(double)i/steps:0;
        int x=(int)std::round(x0+(x1-x0)*t),y=(int)std::round(y0+(y1-y0)*t);
        for(int dy=-radius;dy<=radius;++dy) for(int dx=-radius;dx<=radius;++dx) {
            int xx=x+dx,yy=y+dy;
            if(dx*dx+dy*dy<=radius*radius && xx>=0 && yy>=0 && xx<width && yy<height)
                pixels[(size_t)yy*width+xx]=color&0xffffff;
        }
    }
}
bool PaintImage::Load(const std::filesystem::path& path) {
    std::ifstream in(path,std::ios::binary);
    auto read=[&](unsigned n) -> uint32_t {
        uint32_t value=0;
        for(unsigned i=0;i<n;++i) { int b=in.get(); if(b<0) return 0; value|=(uint32_t)b<<(8*i); }
        return value;
    };
    if(read(2)!=0x4d42) return false;
    read(4); read(4); uint32_t offset=read(4), header=read(4);
    if(header<40) return false;
    int32_t w=(int32_t)read(4),h=(int32_t)read(4);
    auto planes=read(2),bits=read(2),compression=read(4);
    if(!in || w<=0 || w>4096 || h==0 || h < -4096 || h>4096 || planes!=1 ||
       (bits!=24 && bits!=32) || compression!=0) return false;
    int rows=std::abs(h); size_t stride=((size_t)w*bits+31)/32*4;
    std::vector<unsigned char> row(stride);
    std::vector<uint32_t> data((size_t)w*rows);
    in.seekg(offset);
    for(int y=0;y<rows;++y) {
        in.read((char*)row.data(),row.size()); if(!in) return false;
        int dest=h<0?y:rows-1-y;
        for(int x=0;x<w;++x) {
            size_t i=(size_t)x*(bits/8);
            data[(size_t)dest*w+x]=row[i]|((uint32_t)row[i+1]<<8)|((uint32_t)row[i+2]<<16);
        }
    }
    width=w; height=rows; pixels=std::move(data); return true;
}
bool PaintImage::Save(const std::filesystem::path& path) const {
    if(width<=0 || height<=0 || width>4096 || height>4096 || pixels.size()!=(size_t)width*height) return false;
    std::ofstream out(path,std::ios::binary);
    auto put=[&](uint32_t v,unsigned n) { for(unsigned i=0;i<n;++i) out.put((char)(v>>(8*i))); };
    uint32_t size=(uint32_t)pixels.size()*4;
    put(0x4d42,2); put(54+size,4); put(0,4); put(54,4);
    put(40,4); put(width,4); put((uint32_t)-height,4); put(1,2); put(32,2);
    put(0,4); put(size,4); for(int i=0;i<4;++i) put(0,4);
    for(auto p:pixels) put(p,4);
    out.close(); return !!out;
}
