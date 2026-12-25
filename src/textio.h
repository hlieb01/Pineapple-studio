#pragma once
#ifdef _WIN32
#include <windows.h>
#else
#include <codecvt>
#include <locale>
#endif
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

inline std::string ToUtf8(const std::wstring& s) {
#ifdef _WIN32
    if (s.empty()) return {};
    int n=WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0,nullptr,nullptr);
    std::string r(n,'\0');
    WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),r.data(),n,nullptr,nullptr);
    return r;
#else
    return std::wstring_convert<std::codecvt_utf8<wchar_t>>{}.to_bytes(s);
#endif
}
inline std::wstring FromUtf8(const std::string& s) {
#ifdef _WIN32
    if (s.empty()) return {};
    int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0);
    std::wstring r(n,L'\0');
    MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),r.data(),n);
    if (!r.empty() && r[0]==0xfeff) r.erase(0,1);
    return r;
#else
    auto r=std::wstring_convert<std::codecvt_utf8<wchar_t>>{}.from_bytes(s);
    if (!r.empty() && r[0]==0xfeff) r.erase(0,1);
    return r;
#endif
}
inline std::string ReadText(const std::filesystem::path& p) {
    std::ifstream f(p,std::ios::binary);
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
inline bool WriteText(const std::filesystem::path& p,const std::string& s) {
    std::ofstream f(p,std::ios::binary); f.write(s.data(),(std::streamsize)s.size());
    f.close(); return !!f;
}
inline std::string JsString(const std::string& s) {
    constexpr char hex[]="0123456789abcdef";
    std::string r="\"";
    for (unsigned char c:s) {
        if (c=='"' || c=='\\') { r+='\\'; r+=(char)c; }
        else if (c<32 || c=='<' || c=='>' || c=='&') {
            r+="\\u00"; r+=hex[c>>4]; r+=hex[c&15];
        } else r+=(char)c;
    }
    return r+'"';
}
