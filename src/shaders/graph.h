#pragma once
#include <filesystem>
#include <string>
#include <vector>
struct ShaderNode {
    int id=0; std::string type="color"; float x=40,y=40;
    float color[3]={.22f,.72f,.46f}; int a=-1,b=-1,weight=-1;
};
struct ShaderGraph { std::vector<ShaderNode> nodes; int output=-1; };
ShaderGraph DefaultGraph();
std::string SaveGraph(const ShaderGraph& graph);
ShaderGraph ReadGraph(const std::string& text);
std::string GraphWgsl(const ShaderGraph& graph);
std::string GraphGlsl(const ShaderGraph& graph);
std::string GraphGlslVertex();
ShaderGraph ImportGlsl(const std::string& source);
std::vector<std::string> GraphNodeTypes();
