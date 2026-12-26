#pragma once
#include <string>
#include <vector>

struct UiElement {
    std::string type="panel", text="Panel", image="", anchor="top-left";
    float x=40, y=40, width=200, height=90;
    float color[4]={0.15f,0.2f,0.28f,1};
};
struct UiLayout {
    int width=1280, height=720;
    std::vector<UiElement> elements;
};
std::string SaveUiLayout(const UiLayout& layout);
UiLayout ReadUiLayout(const std::string& text);
void UiAnchor(const std::string& anchor,float width,float height,float& x,float& y);
