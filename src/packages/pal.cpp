#include "packages/pal.h"
#include "tools/language_catalog.h"
#include "data/json5.h"
#include "textio.h"
#include <miniz.h>
#include <algorithm>
#include <cctype>
#include <memory>
#include <set>
#include <stdexcept>

namespace fs=std::filesystem;
namespace {
constexpr size_t MaxArchive=512ull*1024*1024, MaxFile=128ull*1024*1024;
void Require(bool ok,const std::string& message) { if(!ok) throw std::runtime_error(message); }
std::string Language(const std::string& s) {
    if(s=="js" || s=="javascript") return "javascript";
    if(s=="ts" || s=="typescript") return "typescript";
    if(s=="rescr" || s=="rescript") return "rescript";
    if(auto l=FindLanguage(s); l && *l->packageExtension) return l->name;
    throw std::runtime_error("Unknown package language");
}
std::string Extension(const std::string& s) {
    if(auto l=FindLanguage(s); l && *l->packageExtension) return l->packageExtension;
    throw std::runtime_error("Unknown package language");
}
bool SafeName(std::string name) {
    if(name.empty() || name[0]=='/' || name.find('\\')!=std::string::npos || name.find(':')!=std::string::npos) return false;
    fs::path p=fs::u8path(name);
    for(const auto& part:p) if(part==".." || part==".") return false;
    return !p.is_absolute();
}
Json5 Manifest(const std::string& text,const fs::path& archive) {
    auto m=ParseJson5(text);
    Require(m.At("format").String()=="pineapple-package" && m.At("version").Number()==1,"Unsupported manifest format/version");
    auto lang=Language(m.At("language").String());
    if(!archive.empty()) Require(archive.extension()==".pineapple" || archive.extension()==Extension(lang),
                                "Package extension does not match manifest language");
    auto entry=m.At("entry").String(); Require(SafeName(entry) && entry.rfind("Code/",0)==0,"Manifest entry must be inside Code/");
    return m;
}
std::vector<unsigned char> Bytes(const fs::path& p) {
    auto size=fs::file_size(p); Require(size<=MaxArchive,"Archive is too large");
    std::ifstream f(p,std::ios::binary); std::vector<unsigned char> b((size_t)size);
    if(size) f.read((char*)b.data(),(std::streamsize)size);
    Require(!!f,"Cannot read "+p.u8string()); return b;
}
struct Reader {
    mz_zip_archive zip{}; std::vector<unsigned char> data;
    explicit Reader(const fs::path& file):data(Bytes(file)) {
        Require(mz_zip_reader_init_mem(&zip,data.data(),data.size(),0),"Invalid ZIP package");
    }
    ~Reader() { mz_zip_reader_end(&zip); }
    std::string Extract(mz_uint index) {
        mz_zip_archive_file_stat stat{}; Require(mz_zip_reader_file_stat(&zip,index,&stat) && stat.m_uncomp_size<=MaxFile,"Package file too large");
        size_t size=0; void* p=mz_zip_reader_extract_to_heap(&zip,index,&size,0);
        std::unique_ptr<void,decltype(&mz_free)> mem(p,mz_free);
        Require(p || size==0,"Cannot extract package file");
        return size?std::string((char*)p,size):std::string{};
    }
    std::string Name(mz_uint i) {
        auto n=mz_zip_reader_get_filename(&zip,i,nullptr,0); Require(n>1 && n<65536,"Invalid package entry name");
        std::vector<char> b(n); mz_zip_reader_get_filename(&zip,i,b.data(),n); return b.data();
    }
    Json5 Check(const fs::path& file) {
        int index=mz_zip_reader_locate_file(&zip,"manifest.json5",nullptr,0);
        Require(index>=0,"Missing manifest.json5"); return Manifest(Extract(index),file);
    }
};
}
std::string PalLanguage(const std::string& extension) {
    if(extension==".paljs") return "javascript"; if(extension==".palts") return "typescript";
    if(extension==".palrescr") return "rescript";
    if(auto l=FindLanguage(extension); l && *l->packageExtension) return l->name;
    throw std::runtime_error("Unknown Pineapple package extension");
}
void InitPal(const fs::path& folder,const std::string& language) {
    auto lang=Language(language); Require(!fs::exists(folder) || (fs::is_directory(folder) && fs::is_empty(folder)),"Destination must be empty");
    for(auto dir:{"Code","Compiled","Assets","Lib","ASsembly","prefabs"}) fs::create_directories(folder/dir);
    const auto* info=FindLanguage(lang);
    Require(info!=nullptr,"Unknown language");
    std::string entry=info->entry;
    Json5::Object m{{"format","pineapple-package"},{"version",1.0},{"language",lang},{"entry",entry},
        {"type",lang=="python"?"mod":"package"},{"runtime",info->runtime},
        {"compiled",lang=="typescript"?"Compiled/main.js":""},
        {"exports",Json5::Array{}},{"dependencies",Json5::Array{}},{"provides",Json5::Array{}}};
    Require(WriteText(folder/"manifest.json5",WriteJson5(m)+"\n"),"Cannot write manifest");
    std::string source=info->example;
    Require(WriteText(folder/entry,source),"Cannot write entry point");
    if(lang=="javascript" || lang=="typescript") {
        std::string name=folder.filename().u8string();
        std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c) {
            return (char)(std::isalnum(c)?std::tolower(c):'-');
        });
        if(name.empty() || name[0]=='-') name="pineapple-module";
        Json5::Object pkg{{"name",name},{"version","0.1.0"},{"type","module"},
            {"exports",lang=="typescript"?"./Compiled/main.js":"./Code/main.js"}};
        if(lang=="typescript") {
            pkg["scripts"]=Json5::Object{{"build","tsc"}};
            pkg["devDependencies"]=Json5::Object{{"typescript","^5.8.3"}};
            Require(WriteText(folder/"tsconfig.json",R"JSON({"compilerOptions":{"target":"ES2020","module":"ES2020","rootDir":"Code","outDir":"Compiled","declaration":true},"include":["Code/**/*.ts"]}
)JSON"),"Cannot write TypeScript configuration");
        }
        Require(WriteText(folder/"package.json",WriteJson5(pkg)+"\n"),"Cannot write npm package metadata");
    }
}
void PackPal(const fs::path& folder,const fs::path& archive) {
    auto m=Manifest(ReadText(folder/"manifest.json5"),archive);
    Require(fs::is_regular_file(folder/fs::u8path(m.At("entry").String())),"Entry point is missing");
    Require(!fs::exists(archive),"Output already exists");
    mz_zip_archive zip{}; Require(mz_zip_writer_init_heap(&zip,0,0),"Cannot create ZIP");
    try {
        size_t total=0;
        for(auto& item:fs::recursive_directory_iterator(folder)) {
            Require(!item.is_symlink(),"Symbolic links cannot be packed");
            auto name=fs::relative(item.path(),folder).generic_u8string(); Require(SafeName(name),"Invalid package path");
            if(item.is_directory()) { name+="/"; Require(mz_zip_writer_add_mem(&zip,name.c_str(),nullptr,0,0),"Cannot add directory"); }
            else if(item.is_regular_file()) {
                auto size=fs::file_size(item.path()); Require(size<=MaxFile && total+size<=MaxArchive,"Package too large"); total+=(size_t)size;
                auto bytes=Bytes(item.path()); Require(mz_zip_writer_add_mem(&zip,name.c_str(),bytes.data(),bytes.size(),6),"Cannot add file");
            }
        }
        void* data=nullptr; size_t size=0; Require(mz_zip_writer_finalize_heap_archive(&zip,&data,&size),"Cannot finish ZIP");
        std::unique_ptr<void,decltype(&mz_free)> mem(data,mz_free);
        std::ofstream out(archive,std::ios::binary); out.write((char*)data,(std::streamsize)size); out.close(); Require(!!out,"Cannot write archive");
        mz_zip_writer_end(&zip);
    } catch(...) { mz_zip_writer_end(&zip); throw; }
}
std::string InspectPal(const fs::path& archive) { Reader r(archive); return WriteJson5(r.Check(archive))+"\n"; }
void UnpackPal(const fs::path& archive,const fs::path& folder) {
    Reader r(archive); auto m=r.Check(archive);
    Require(!fs::exists(folder) || (fs::is_directory(folder) && fs::is_empty(folder)),"Destination must be empty");
    std::set<std::string> names; size_t total=0; bool entry=false;
    for(mz_uint i=0;i<mz_zip_reader_get_num_files(&r.zip);++i) {
        auto name=r.Name(i); Require(SafeName(name) && names.insert(name).second,"Invalid or duplicate ZIP entry");
        mz_zip_archive_file_stat st{}; Require(mz_zip_reader_file_stat(&r.zip,i,&st) && st.m_is_supported && st.m_uncomp_size<=MaxFile && total+st.m_uncomp_size<=MaxArchive,"Unsupported or oversized ZIP entry");
        total+=(size_t)st.m_uncomp_size; if(name==m.At("entry").String()) entry=true;
    }
    Require(entry,"Entry point is missing from archive"); fs::create_directories(folder);
    for(mz_uint i=0;i<mz_zip_reader_get_num_files(&r.zip);++i) {
        auto path=folder/fs::u8path(r.Name(i));
        if(mz_zip_reader_is_file_a_directory(&r.zip,i)) { fs::create_directories(path); continue; }
        fs::create_directories(path.parent_path()); Require(WriteText(path,r.Extract(i)),"Cannot write extracted file");
    }
}
