#include "shaders/graph.h"
#include "data/json5.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <iomanip>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>

std::vector<std::string> GraphNodeTypes() { return {"color","position","uv","add","multiply","mix","sine","clamp"}; }
ShaderGraph DefaultGraph() { ShaderGraph g; ShaderNode n; n.id=1; g.nodes.push_back(n); g.output=1; return g; }
namespace {
void Need(bool b,const char* msg) { if(!b) throw std::runtime_error(msg); }
std::string Num(float n) { std::ostringstream s; s << std::fixed << std::setprecision(6) << (std::isfinite(n)?n:0); return s.str(); }
std::string Expression(const ShaderGraph& g,bool wgsl) {
    std::map<int,const ShaderNode*> nodes; for(auto& n:g.nodes) Need(nodes.emplace(n.id,&n).second,"Duplicate shader node ID");
    std::set<int> visiting; std::map<int,std::string> cache;
    std::function<std::string(int)> visit=[&](int id)->std::string {
        if(id<0) return wgsl?"vec3<f32>(0.0)":"vec3(0.0)";
        if(cache.count(id)) return cache[id];
        Need(nodes.count(id)!=0,"Shader connection points to a missing node");
        Need(visiting.insert(id).second,"Shader graph contains a cycle");
        auto& n=*nodes[id]; auto a=[&](){return visit(n.a);}; auto b=[&](){return visit(n.b);};
        std::string v=wgsl?"vec3<f32>":"vec3", out;
        if(n.type=="color") out=v+"("+Num(n.color[0])+","+Num(n.color[1])+","+Num(n.color[2])+")";
        else if(n.type=="position") out="p";
        else if(n.type=="uv") out=v+"(p.xy,0.0)";
        else if(n.type=="add") out="("+a()+"+"+b()+")";
        else if(n.type=="multiply") out="("+a()+"*"+b()+")";
        else if(n.type=="mix") out="mix("+a()+","+b()+","+visit(n.weight)+")";
        else if(n.type=="sine") out="sin("+a()+")";
        else if(n.type=="clamp") out="clamp("+a()+","+v+"(0.0),"+v+"(1.0))";
        else throw std::runtime_error("Unknown shader node: "+n.type);
        Need(out.size()<=262144,"Shader expression is too large");
        visiting.erase(id); cache[id]=out; return out;
    };
    Need(g.output>=0,"Connect an output node"); auto result=visit(g.output);
    Need(result.size()<1024*1024,"Shader expression is too large"); return result;
}
}
std::string SaveGraph(const ShaderGraph& g) {
    Json5::Array a;
    for(auto& n:g.nodes) a.push_back(Json5::Object{{"id",(double)n.id},{"type",n.type},{"x",(double)n.x},{"y",(double)n.y},
        {"color",Json5::Array{(double)n.color[0],(double)n.color[1],(double)n.color[2]}},
        {"a",(double)n.a},{"b",(double)n.b},{"weight",(double)n.weight}});
    return WriteJson5(Json5::Object{{"format","pineapple-shader-graph"},{"version",1.0},{"output",(double)g.output},{"nodes",a}})+"\n";
}
ShaderGraph ReadGraph(const std::string& s) {
    auto j=ParseJson5(s); Need(j.At("format").String()=="pineapple-shader-graph" && j.At("version").Number()==1,"Unsupported .jam graph");
    ShaderGraph g; g.output=(int)j.At("output").Number(-1); auto& nodes=j.At("nodes").Items(); Need(nodes.size()<=256,"Too many shader nodes");
    for(auto& v:nodes) {
        ShaderNode n; n.id=(int)v.At("id").Number(-1); n.type=v.At("type").String(); n.x=(float)v.At("x").Number(); n.y=(float)v.At("y").Number();
        n.a=(int)v.At("a").Number(-1); n.b=(int)v.At("b").Number(-1); n.weight=(int)v.At("weight").Number(-1);
        auto& c=v.At("color").Items(); if(c.size()==3) for(int i=0;i<3;++i) n.color[i]=(float)c[i].Number();
        Need(n.id>=0,"Invalid node ID"); g.nodes.push_back(n);
    }
    return g;
}
std::string GraphWgsl(const ShaderGraph& g) {
    return "struct V { @builtin(position) pos: vec4<f32>, @location(0) p: vec3<f32> };\n"
           "@vertex fn vs_main(@location(0) p: vec3<f32>) -> V { var v: V; v.pos=vec4<f32>(p,1.0); v.p=p; return v; }\n"
           "@fragment fn fs_main(v: V) -> @location(0) vec4<f32> { let p=v.p; return vec4<f32>("+Expression(g,true)+",1.0); }\n";
}
std::string GraphGlsl(const ShaderGraph& g) {
    return "#version 330 core\nin vec3 p;\nout vec4 fragColor;\nvoid main() { fragColor=vec4("+Expression(g,false)+",1.0); }\n";
}
std::string GraphGlslVertex() {
    return "#version 330 core\nlayout(location=0) in vec3 position;\nout vec3 p;\n"
           "void main() { p=position; gl_Position=vec4(position,1.0); }\n";
}
ShaderGraph ImportGlsl(const std::string& source) {
    // Import constant-color fragments. Other GLSL requires a dedicated translator.
    const std::regex assignment(R"((?:gl_FragColor|fragColor)\s*=\s*vec4\s*\(\s*([-+0-9.eE]+)\s*,\s*([-+0-9.eE]+)\s*,\s*([-+0-9.eE]+)\s*,\s*[-+0-9.eE]+\s*\)\s*;)" );
    std::smatch m; if(!std::regex_search(source,m,assignment)) throw std::runtime_error("GLSL import supports constant vec4 fragment colors");
    auto g=DefaultGraph(); for(int i=0;i<3;++i) g.nodes[0].color[i]=std::clamp(std::stof(m[i+1].str()),0.f,1.f); return g;
}
