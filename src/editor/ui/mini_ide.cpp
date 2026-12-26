#include "editor/ui/mini_ide.h"
#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>
#include <unordered_set>

namespace {
const std::unordered_set<std::string> keywords={
    "as","async","await","break","case","catch","class","const","continue","def","default",
    "do","else","enum","export","extends","extern","false","fn","for","from","function","if",
    "impl","import","in","interface","let","match","module","namespace","new","null","object",
    "package","private","public","return","static","struct","switch","this","throw","trait",
    "true","type","use","using","var","void","while","yield","fun","val","when","data",
    "print","printfn","func","local","end","then","require","with","open","mutable","rec",
    "pub","mod","self","static","int","float","double","string","bool","i32","u32","f32",
    "return","echo","sub","my","namespace","using","from","None","True","False"
};
void Highlight(const char* text) {
    auto* draw=ImGui::GetWindowDrawList();
    auto origin=ImGui::GetCursorScreenPos();
    const float lineHeight=ImGui::GetTextLineHeightWithSpacing();
    const float width=ImGui::GetFontSize();
    const auto normal=IM_COL32(218,223,231,255), word=IM_COL32(106,175,255,255);
    const auto literal=IM_COL32(154,207,138,255), number=IM_COL32(238,183,112,255);
    const auto comment=IM_COL32(130,143,153,255), gutter=IM_COL32(110,125,140,255);
    size_t len=std::strlen(text), pos=0;
    int row=0;
    float maxX=0;
    do {
        char label[24]; std::snprintf(label,sizeof(label),"%4d ",row+1);
        float y=origin.y+row*lineHeight;
        draw->AddText({origin.x,y},gutter,label);
        float x=origin.x+ImGui::CalcTextSize("00000 ").x;
        size_t end=pos; while(end<len && text[end]!='\n') ++end;
        while(pos<end) {
            size_t start=pos; ImU32 color=normal;
            unsigned char c=(unsigned char)text[pos];
            if((c=='/' && pos+1<end && text[pos+1]=='/') || c=='#' ||
               (c=='-' && pos+1<end && text[pos+1]=='-')) {
                pos=end; color=comment;
            } else if(c=='"' || c=='\'') {
                ++pos; while(pos<end) { if(text[pos]=='\\' && pos+1<end) {pos+=2;continue;} if(text[pos++]==c) break; }
                color=literal;
            } else if(std::isalpha(c) || c=='_') {
                ++pos; while(pos<end && (std::isalnum((unsigned char)text[pos]) || text[pos]=='_')) ++pos;
                if(keywords.count(std::string(text+start,pos-start))) color=word;
            } else if(std::isdigit(c)) {
                ++pos; while(pos<end && (std::isalnum((unsigned char)text[pos]) || text[pos]=='.')) ++pos;
                color=number;
            } else ++pos;
            std::string token(text+start,pos-start);
            if(token=="\t") token="    ";
            draw->AddText({x,y},color,token.c_str());
            x+=ImGui::CalcTextSize(token.c_str()).x;
        }
        maxX=std::max(maxX,x-origin.x);
        ++row; pos=end+1;
    } while(pos<=len);
    ImGui::Dummy({std::max(maxX,width),row*lineHeight});
}
}
void DrawCodeEditor(char* buffer,size_t capacity) {
    auto size=ImGui::GetContentRegionAvail();
    if(size.y<60) return;
    ImGui::TextUnformatted("Edit");
    ImGui::InputTextMultiline("##mini-ide-edit",buffer,capacity,{size.x,std::max(35.f,size.y*.48f)},
                              ImGuiInputTextFlags_AllowTabInput);
    ImGui::TextUnformatted("Syntax preview");
    if(ImGui::BeginChild("##mini-ide-highlight",{0,0},ImGuiChildFlags_Borders,
                         ImGuiWindowFlags_HorizontalScrollbar)) Highlight(buffer);
    ImGui::EndChild();
}
