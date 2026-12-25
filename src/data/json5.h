#pragma once
#include <map>
#include <string>
#include <variant>
#include <vector>

struct Json5 {
    using Array=std::vector<Json5>;
    using Object=std::map<std::string,Json5>;
    std::variant<std::nullptr_t,bool,double,std::string,Array,Object> value=nullptr;
    Json5()=default;
    Json5(const char* s):value(std::string(s)) {}
    Json5(std::string s):value(std::move(s)) {}
    Json5(double n):value(n) {}
    Json5(bool b):value(b) {}
    Json5(Array a):value(std::move(a)) {}
    Json5(Object o):value(std::move(o)) {}
    const Json5& At(const std::string& key) const;
    std::string String(const std::string& fallback={}) const;
    double Number(double fallback=0) const;
    const Array& Items() const;
    const Object& Fields() const;
};
Json5 ParseJson5(const std::string& source);
std::string WriteJson5(const Json5& value);
