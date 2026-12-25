#include "textures/image.h"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <string>
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

bool ReadTexture(const std::filesystem::path& file,int& w,int& h,std::vector<uint32_t>& pixels) {
    std::error_code ec;
    auto size=std::filesystem::file_size(file,ec);
    if(ec || size>64*1024*1024 || !size) return false;
    std::ifstream input(file,std::ios::binary);
    std::vector<unsigned char> data((size_t)size);
    input.read((char*)data.data(),(std::streamsize)size);
    if(!input) return false;
    int x=0,y=0,c=0;
    if(!stbi_info_from_memory(data.data(),(int)size,&x,&y,&c) || x<1 || y<1 || x>2048 || y>2048) return false;
    auto* image=stbi_load_from_memory(data.data(),(int)size,&x,&y,&c,4);
    if(!image) return false;
    std::vector<uint32_t> result((size_t)x*y);
    for(size_t i=0;i<result.size();++i) {
        auto* p=image+i*4; float a=p[3]/255.f;
        result[i]=((uint32_t)(p[0]*a+179*(1-a))<<16)|((uint32_t)(p[1]*a+179*(1-a))<<8)|(uint32_t)(p[2]*a+179*(1-a));
    }
    stbi_image_free(image); w=x;h=y;pixels=std::move(result);return true;
}
bool WriteTexture(const std::filesystem::path& file,int w,int h,const std::vector<uint32_t>& pixels) {
    if(w<1 || h<1 || w>2048 || h>2048 || pixels.size()!=(size_t)w*h) return false;
    auto ext=file.extension().u8string();
    std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return (char)std::tolower(c);});
    if(ext!=".png") return false;
    std::vector<unsigned char> rgb(pixels.size()*3), encoded;
    for(size_t i=0;i<pixels.size();++i) { auto p=pixels[i]; rgb[3*i]=(p>>16)&255;rgb[3*i+1]=(p>>8)&255;rgb[3*i+2]=p&255; }
    auto append=[](void* ctx,void* data,int size) { auto& out=*(std::vector<unsigned char>*)ctx; auto* p=(unsigned char*)data; out.insert(out.end(),p,p+size); };
    if(!stbi_write_png_to_func(append,&encoded,w,h,3,rgb.data(),w*3)) return false;
    std::ofstream output(file,std::ios::binary); output.write((char*)encoded.data(),(std::streamsize)encoded.size()); output.close(); return !!output;
}
