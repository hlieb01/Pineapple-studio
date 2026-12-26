#pragma once
#include <regex>
#include <string>

// Accept WGSL copied from formatted chat messages as well as plain source.
inline std::string NormalizeWgsl(std::string s) {
    auto replace=[&](const std::string& from,const std::string& to) {
        for(size_t p=0;(p=s.find(from,p))!=std::string::npos;p+=to.size()) s.replace(p,from.size(),to);
    };
    replace("&#x20;"," "); replace("&#32;"," "); replace("&lt;","<"); replace("&gt;",">"); replace("&amp;","&");
    replace("\\<","<"); replace("\\>",">"); replace("\\*","*");
    static const std::regex lineEscape(R"(\\[ \t]*(\r?\n))");
    s=std::regex_replace(s,lineEscape,"$1");
    static const std::regex structEnd(R"((\bstruct\s+\w+\s*\{[^}]*\})\s*;)");
    s=std::regex_replace(s,structEnd,"$1");
    static const std::regex glow(R"(0\.01\s*/\s*d\b)");
    return std::regex_replace(s,glow,"0.01 / max(d, 0.0001)");
}
