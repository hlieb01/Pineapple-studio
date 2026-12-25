#include "data/json5.h"
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <stdexcept>

const Json5& Json5::At(const std::string& k) const {
    static const Json5 empty;
    auto p=std::get_if<Object>(&value); if(!p) return empty;
    auto it=p->find(k); return it==p->end()?empty:it->second;
}
std::string Json5::String(const std::string& fallback) const {
    auto p=std::get_if<std::string>(&value); return p?*p:fallback;
}
double Json5::Number(double fallback) const { auto p=std::get_if<double>(&value); return p?*p:fallback; }
const Json5::Array& Json5::Items() const { static const Array empty; auto p=std::get_if<Array>(&value); return p?*p:empty; }
const Json5::Object& Json5::Fields() const { static const Object empty; auto p=std::get_if<Object>(&value); return p?*p:empty; }

namespace {
void Utf8(std::string& s,unsigned n) {
    if(n<=0x7f) s+=(char)n;
    else if(n<=0x7ff) { s+=(char)(0xc0|(n>>6)); s+=(char)(0x80|(n&63)); }
    else if(n<=0xffff) { s+=(char)(0xe0|(n>>12)); s+=(char)(0x80|((n>>6)&63)); s+=(char)(0x80|(n&63)); }
    else { s+=(char)(0xf0|(n>>18)); s+=(char)(0x80|((n>>12)&63)); s+=(char)(0x80|((n>>6)&63)); s+=(char)(0x80|(n&63)); }
}
struct Parser {
    const std::string& s; size_t p=0;
    [[noreturn]] void Fail() const { throw std::runtime_error("Invalid JSON5 at byte "+std::to_string(p)); }
    char Peek() const { return p<s.size()?s[p]:0; }
    void Skip() {
        for(;;) {
            while(std::isspace((unsigned char)Peek())) ++p;
            if(Peek()=='/' && p+1<s.size() && s[p+1]=='/') { p+=2; while(Peek() && Peek()!='\n') ++p; }
            else if(Peek()=='/' && p+1<s.size() && s[p+1]=='*') {
                p+=2; auto end=s.find("*/",p); if(end==std::string::npos) Fail(); p=end+2;
            } else break;
        }
    }
    bool Eat(char c) { Skip(); if(Peek()!=c) return false; ++p; return true; }
    unsigned Hex(int count) {
        unsigned n=0;
        for(int i=0;i<count;++i) { char c=Peek(); unsigned x;
            if(c>='0' && c<='9') x=c-'0'; else if(c>='a' && c<='f') x=c-'a'+10;
            else if(c>='A' && c<='F') x=c-'A'+10; else Fail();
            ++p; n=n*16+x;
        } return n;
    }
    std::string String() {
        char quote=Peek(); ++p; std::string out;
        while(Peek() && Peek()!=quote) {
            char c=s[p++]; if(c=='\n' || c=='\r') Fail();
            if(c!='\\') { out+=c; continue; }
            c=Peek(); if(!c) Fail(); ++p;
            switch(c) {
            case 'n': out+='\n'; break; case 'r': out+='\r'; break; case 't': out+='\t'; break;
            case 'b': out+='\b'; break; case 'f': out+='\f'; break; case 'v': out+='\v'; break;
            case '\n': break; case '\r': if(Peek()=='\n') ++p; break;
            case 'x': Utf8(out,Hex(2)); break;
            case 'u': { unsigned n=Hex(4); if(n>=0xd800 && n<=0xdbff) {
                if(Peek()!='\\' || p+1>=s.size() || s[p+1]!='u') Fail(); p+=2; unsigned l=Hex(4);
                if(l<0xdc00 || l>0xdfff) Fail(); n=0x10000+((n-0xd800)<<10)+(l-0xdc00);
            } else if(n>=0xdc00 && n<=0xdfff) Fail(); Utf8(out,n); break; }
            default: out+=c; break;
            }
        }
        if(Peek()!=quote) Fail(); ++p; return out;
    }
    std::string Identifier() {
        size_t start=p;
        if(!(std::isalpha((unsigned char)Peek()) || Peek()=='_' || Peek()=='$')) Fail();
        ++p; while(std::isalnum((unsigned char)Peek()) || Peek()=='_' || Peek()=='$') ++p;
        return s.substr(start,p-start);
    }
    Json5 Value(int depth) {
        if(depth>64) Fail(); Skip(); char c=Peek();
        if(c=='\'' || c=='"') return String();
        if(Eat('{')) {
            Json5::Object o; if(Eat('}')) return o;
            for(;;) { Skip(); auto k=(Peek()=='\'' || Peek()=='"')?String():Identifier();
                if(!Eat(':')) Fail(); o[k]=Value(depth+1); if(Eat('}')) break;
                if(!Eat(',')) Fail(); if(Eat('}')) break;
            } return o;
        }
        if(Eat('[')) {
            Json5::Array a; if(Eat(']')) return a;
            for(;;) { a.push_back(Value(depth+1)); if(Eat(']')) break; if(!Eat(',')) Fail(); if(Eat(']')) break; }
            return a;
        }
        if(std::isalpha((unsigned char)c)) {
            auto id=Identifier(); if(id=="true") return true; if(id=="false") return false; if(id=="null") return {}; Fail();
        }
        if(c=='-' || c=='+' || c=='.' || std::isdigit((unsigned char)c)) {
            const char* start=s.c_str()+p; char* end=nullptr; double n=std::strtod(start,&end);
            if(end==start || !std::isfinite(n)) Fail(); p+=(size_t)(end-start); return n;
        }
        Fail();
    }
};
std::string Quote(const std::string& s) {
    std::ostringstream o; o << '"';
    for(unsigned char c:s) { if(c=='"' || c=='\\') o << '\\' << (char)c;
        else if(c<32) o << "\\u" << std::hex << std::setw(4) << std::setfill('0') << (int)c << std::dec;
        else o << (char)c; }
    return o.str()+'"';
}
}
Json5 ParseJson5(const std::string& s) { Parser p{s}; auto v=p.Value(0); p.Skip(); if(p.p!=s.size()) p.Fail(); return v; }
std::string WriteJson5(const Json5& v) {
    if(std::holds_alternative<std::nullptr_t>(v.value)) return "null";
    if(auto p=std::get_if<bool>(&v.value)) return *p?"true":"false";
    if(auto p=std::get_if<double>(&v.value)) { if(!std::isfinite(*p)) return "null"; std::ostringstream s; s << std::setprecision(17) << *p; return s.str(); }
    if(auto p=std::get_if<std::string>(&v.value)) return Quote(*p);
    if(auto p=std::get_if<Json5::Array>(&v.value)) { std::string s="["; bool first=true;
        for(auto& x:*p) { if(!first) s+=","; first=false; s+=WriteJson5(x); } return s+"]"; }
    std::string s="{"; bool first=true;
    for(auto& x:std::get<Json5::Object>(v.value)) { if(!first) s+=","; first=false; s+=Quote(x.first)+":"+WriteJson5(x.second); }
    return s+"}";
}
