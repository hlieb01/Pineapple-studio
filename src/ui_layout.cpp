#include "ui_layout.h"
#include "data/json5.h"
#include <algorithm>
#include <stdexcept>

void UiAnchor(const std::string& anchor,float width,float height,float& x,float& y) {
    x=anchor.find("right")!=std::string::npos?width:anchor.find("center")!=std::string::npos?width*.5f:0;
    y=anchor.find("bottom")!=std::string::npos?height:anchor.find("middle")!=std::string::npos?height*.5f:0;
}
std::string SaveUiLayout(const UiLayout& layout) {
    Json5::Array elements;
    for(const auto& e:layout.elements) {
        Json5::Array color;
        for(float c:e.color) color.emplace_back((double)c);
        elements.emplace_back(Json5::Object{{"type",e.type},{"text",e.text},{"image",e.image},{"anchor",e.anchor},
            {"x",(double)e.x},{"y",(double)e.y},{"width",(double)e.width},{"height",(double)e.height},{"color",color}});
    }
    return WriteJson5(Json5::Object{{"format","pineapple-ui"},{"version",1.0},
        {"width",(double)layout.width},{"height",(double)layout.height},{"elements",elements}})+"\n";
}
UiLayout ReadUiLayout(const std::string& text) {
    auto json=ParseJson5(text);
    if(json.At("format").String()!="pineapple-ui" || json.At("version").Number()!=1)
        throw std::runtime_error("Unsupported UI layout");
    UiLayout layout;
    layout.width=(int)std::clamp(json.At("width").Number(1280),1.0,8192.0);
    layout.height=(int)std::clamp(json.At("height").Number(720),1.0,8192.0);
    for(const auto& item:json.At("elements").Items()) {
        UiElement e;
        e.type=item.At("type").String("panel"); e.text=item.At("text").String();
        e.image=item.At("image").String(); e.anchor=item.At("anchor").String("top-left");
        e.x=(float)item.At("x").Number(40); e.y=(float)item.At("y").Number(40);
        e.width=(float)std::max(1.0,item.At("width").Number(200));
        e.height=(float)std::max(1.0,item.At("height").Number(90));
        const auto& color=item.At("color").Items();
        if(color.size()==4) for(int i=0;i<4;++i) e.color[i]=(float)std::clamp(color[i].Number(),0.0,1.0);
        layout.elements.push_back(e);
    }
    return layout;
}
