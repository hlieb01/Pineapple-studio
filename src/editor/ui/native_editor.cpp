#include "editor.h"
#include "scene.h"
#include "paint.h"
#include "textures/image.h"
#include "gpu_preview.h"
#include "textio.h"
#include "resource.h"
#ifdef PINEAPPLE_WITH_IMGUI
#include "imgui_studio.h"
#include <memory>
#endif
#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <cwctype>
#include <string>
#include <vector>

namespace fs=std::filesystem;
namespace {
enum Mode { Code, Assets, Scene, Paint, Shader };
enum Cmd {
    NewText=4000, OpenText, Save, Find, Run, Import, AddAsset, NewPaint, OpenPaint,
    Color, Smaller, Larger, Cube, Sphere, Plane, Remove, Duplicate, Vertices, NextVertex,
    Export, AssignShader, Preview, NewShader, OpenScene, Undo, Refresh, Folder, ResetView, BuildProject,
    NewScene, SaveSceneAs, RenameObject, ResetTransform, ExportScene
};
struct Action { const wchar_t* label; int id; };
struct State {
    fs::path root, textFile, imageFile, sceneFile;
    HWND window=nullptr, list=nullptr, edit=nullptr, view=nullptr, status=nullptr;
    HWND tabs[5]{}, actions[8]{};
    Mode mode=Code;
    bool setting=false, textDirty=false, paintDirty=false, sceneDirty=false, vertexMode=false;
    bool drawing=false, orbit=false, dragging=false;
    int selected=-1, vertex=0, brush=8, lastX=0, lastY=0;
    double yaw=.55, pitch=.38, zoom=1;
    std::uint32_t color=0x202020;
    PaintImage image;
    std::vector<SceneObject> objects;
    std::vector<std::vector<SceneObject>> sceneUndo;
    std::vector<std::uint32_t> paintUndo;
    std::vector<fs::path> entries;
    HFONT mono=nullptr;
#ifdef PINEAPPLE_WITH_IMGUI
    std::unique_ptr<ImGuiStudio> studio;
#endif
};
#ifdef PINEAPPLE_WITH_IMGUI
void OpenStudio(State& s);
#endif
std::wstring WindowText(HWND w) {
    int n=GetWindowTextLengthW(w);
    std::wstring s(n+1,L'\0'); GetWindowTextW(w,s.data(),n+1); s.resize(n); return s;
}
void Status(State& s,const std::wstring& text) { SetWindowTextW(s.status,text.c_str()); }
void Warn(State& s,const wchar_t* msg) { MessageBoxW(s.window,msg,L"Pineapple-1x",MB_OK|MB_ICONWARNING); }
std::wstring Lower(std::wstring s) {
    for(auto& c:s) c=(wchar_t)std::towlower(c);
    return s;
}
fs::path Dialog(State& s,bool save,const wchar_t* filter,const wchar_t* ext,const fs::path& initial={}) {
    wchar_t path[32768]{};
    if (!initial.empty() && initial.native().size()<32768) wcscpy_s(path,initial.c_str());
    OPENFILENAMEW d{}; d.lStructSize=sizeof(d); d.hwndOwner=s.window;
    d.lpstrFile=path; d.nMaxFile=32768; d.lpstrFilter=filter; d.lpstrDefExt=ext;
    d.lpstrInitialDir=s.root.c_str();
    d.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if (!(save?GetSaveFileNameW(&d):GetOpenFileNameW(&d))) return {};
    return fs::path(path);
}
constexpr wchar_t textFilter[]=L"Текстовые файлы\0*.ts;*.tsx;*.js;*.jsx;*.mjs;*.json;*.html;*.css;*.wgsl;*.md\0Все файлы\0*.*\0\0";
constexpr wchar_t imageFilter[]=L"Изображение BMP\0*.bmp\0Все файлы\0*.*\0\0";
constexpr wchar_t shaderFilter[]=L"WGSL шейдеры\0*.wgsl\0Все файлы\0*.*\0\0";
constexpr wchar_t sceneFilter[]=L"Сцены Pineapple\0*.scene\0\0";
constexpr wchar_t objFilter[]=L"Модели OBJ\0*.obj\0\0";
bool SaveActive(State& s);
bool SaveSceneFile(State& s,bool saveAs=false) {
    try {
        fs::create_directories(s.root/L"scenes");
        fs::path p=s.sceneFile;
        if(p.empty() || saveAs) p=Dialog(s,true,sceneFilter,L"scene",s.root/L"scenes"/L"main.scene");
        if(p.empty()) return false;
        if(!SaveScene(p,s.objects)) { Warn(s,L"Не удалось сохранить сцену."); return false; }
        s.sceneFile=p; s.sceneDirty=false; Status(s,L"Сцена сохранена: "+p.wstring()); return true;
    } catch (...) { Warn(s,L"Ошибка сохранения сцены."); return false; }
}
bool Confirm(State& s,bool dirty) {
    if (!dirty) return true;
    int result=MessageBoxW(s.window,L"Сохранить изменения?",L"Pineapple-1x",MB_YESNOCANCEL|MB_ICONQUESTION);
    if (result==IDCANCEL) return false;
    return result==IDNO || SaveActive(s);
}
bool SaveTextFile(State& s) {
    fs::path p=s.textFile;
    if (p.empty()) {
        if(s.mode==Shader) fs::create_directories(s.root/L"shaders");
        p=Dialog(s,true,s.mode==Shader?shaderFilter:textFilter,s.mode==Shader?L"wgsl":L"ts",
                 s.mode==Shader?s.root/L"shaders"/L"basic.wgsl":fs::path{});
    }
    if (p.empty()) return false;
    if (!WriteText(p,ToUtf8(WindowText(s.edit)))) { Warn(s,L"Не удалось сохранить файл."); return false; }
    s.textFile=p; s.textDirty=false; Status(s,L"Сохранено: "+p.wstring()); return true;
}
bool SaveActive(State& s) {
    try {
        if (s.mode==Code || s.mode==Shader) return SaveTextFile(s);
        if (s.mode==Paint) {
            fs::path p=s.imageFile;
            if (p.empty()) {
                fs::create_directories(s.root/L"assets");
                p=Dialog(s,true,imageFilter,L"bmp",s.root/L"assets"/L"drawing.bmp");
            }
            if (p.empty()) return false;
            if (!s.image.Save(p)) { Warn(s,L"Не удалось сохранить BMP."); return false; }
            s.imageFile=p; s.paintDirty=false; Status(s,L"Изображение сохранено."); return true;
        }
        if (s.mode==Scene) {
            return SaveSceneFile(s);
        }
    } catch (...) { Warn(s,L"Ошибка сохранения."); }
    return false;
}
void SetEditor(State& s,const std::string& text,const fs::path& file,bool dirty=false) {
    s.setting=true; s.textFile=file; SetWindowTextW(s.edit,FromUtf8(text).c_str());
    SendMessageW(s.edit,EM_EMPTYUNDOBUFFER,0,0); s.setting=false; s.textDirty=dirty;
}
bool IsText(const fs::path& p) {
    auto ext=Lower(p.extension().wstring());
    return ext==L".ts"||ext==L".tsx"||ext==L".js"||ext==L".jsx"||ext==L".mjs"||
        ext==L".json"||ext==L".html"||ext==L".css"||ext==L".md"||ext==L".wgsl"||ext==L".cpp"||ext==L".h";
}
void FillList(State& s) {
    SendMessageW(s.list,LB_RESETCONTENT,0,0); s.entries.clear();
    if (s.mode==Scene) {
        for (size_t i=0;i<s.objects.size();++i) SendMessageW(s.list,LB_ADDSTRING,0,(LPARAM)s.objects[i].name.c_str());
        if (s.selected>=0 && s.selected<(int)s.objects.size()) SendMessageW(s.list,LB_SETCURSEL,s.selected,0);
        return;
    }
    fs::path base=s.mode==Assets?s.root/L"assets":s.root;
    std::error_code ec;
    if (!fs::is_directory(base,ec)) return;
    fs::recursive_directory_iterator it(base,fs::directory_options::skip_permission_denied,ec), end;
    for (;it!=end && s.entries.size()<5000;it.increment(ec)) {
        if(ec) { ec.clear(); continue; }
        auto p=it->path(); auto name=Lower(p.filename().wstring());
        if (it->is_directory(ec)) {
            if(name==L"node_modules"||name==L"build"||name==L"dist"||name==L".git"||name==L".pineapple"||name==L".next")
                it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec)) continue;
        if ((s.mode==Code && !IsText(p)) || (s.mode==Shader && Lower(p.extension().wstring())!=L".wgsl") ||
            (s.mode==Paint && Lower(p.extension().wstring())!=L".bmp")) continue;
        s.entries.push_back(p);
    }
    std::sort(s.entries.begin(),s.entries.end());
    for (const auto& p:s.entries) {
        auto rel=p.lexically_relative(base).wstring();
        SendMessageW(s.list,LB_ADDSTRING,0,(LPARAM)rel.c_str());
    }
}
void Layout(State& s) {
    RECT r{}; GetClientRect(s.window,&r); int w=r.right,h=r.bottom;
    for(int i=0;i<5;++i) MoveWindow(s.tabs[i],8+i*111,8,106,30,TRUE);
    for(int i=0;i<8;++i) MoveWindow(s.actions[i],8+i*112,45,108,28,TRUE);
    int side=230;
    MoveWindow(s.list,8,82,side,std::max(10,h-115),TRUE);
    MoveWindow(s.edit,side+16,82,std::max(10,w-side-24),std::max(10,h-115),TRUE);
    MoveWindow(s.view,side+16,82,std::max(10,w-side-24),std::max(10,h-115),TRUE);
    MoveWindow(s.status,8,h-27,std::max(10,w-16),22,TRUE);
}
void SetActions(State& s) {
    static const std::vector<Action> all[]={
        {{L"Новый",NewText},{L"Открыть",OpenText},{L"Сохранить",Save},{L"Найти",Find},{L"Запуск",Run},{L"Отменить",Undo}},
        {{L"Импорт",Import},{L"На сцену",AddAsset},{L"Рисовать",NewPaint},{L"Папка",Folder},{L"Обновить",Refresh}},
        {{L"Куб",Cube},{L"Сфера",Sphere},{L"Плоскость",Plane},{L"Удалить",Remove},{L"Копия",Duplicate},
         {L"Вершины",Vertices},{L"След. точка",NextVertex},{L"WebGPU",Preview}},
        {{L"Новый",NewPaint},{L"Открыть",OpenPaint},{L"Сохранить",Save},{L"Цвет",Color},{L"Кисть −",Smaller},{L"Кисть +",Larger},{L"Отменить",Undo}},
        {{L"Новый",NewShader},{L"Открыть",OpenText},{L"Сохранить",Save},{L"WebGPU",Preview},{L"Найти",Find},{L"Отменить",Undo}}
    };
    const auto& a=all[s.mode];
    for(int i=0;i<8;++i) {
        bool visible=i<(int)a.size();
        ShowWindow(s.actions[i],visible?SW_SHOW:SW_HIDE);
        if(visible) { SetWindowTextW(s.actions[i],a[i].label); SetWindowLongPtrW(s.actions[i],GWLP_ID,a[i].id); }
    }
}
bool SwitchMode(State& s,Mode m) {
    if(s.mode==m) return true;
    if ((s.mode==Code||s.mode==Shader) && !Confirm(s,s.textDirty)) return false;
    if (s.mode==Paint && !Confirm(s,s.paintDirty)) return false;
    if (s.mode==Paint && s.paintDirty) {
        if(s.imageFile.empty() || !s.image.Load(s.imageFile)) { s.image.Reset(); s.imageFile.clear(); }
        s.paintDirty=false;
    }
    s.mode=m;
    bool text=m==Code||m==Shader;
    ShowWindow(s.edit,text?SW_SHOW:SW_HIDE);
    ShowWindow(s.view,(m==Scene||m==Paint||m==Assets)?SW_SHOW:SW_HIDE);
    for(int i=0;i<5;++i) EnableWindow(s.tabs[i],i!=(int)m);
    SetActions(s); FillList(s);
    if(text) {
        fs::path p=m==Shader?s.root/L"shaders"/L"basic.wgsl":s.root/L"src"/L"main.ts";
        if(fs::is_regular_file(p)) SetEditor(s,ReadText(p),p);
        else if(m==Shader) SetEditor(s,DefaultShader(),{},true);
        else SetEditor(s,"",{});
    }
    Status(s,m==Scene?L"Выберите объект. Стрелки перемещают, Q/E меняют глубину, R вращает, +/- масштаб. ПКМ вращает вид.":
        m==Paint?L"Рисуйте мышью. Цвет и размер кисти доступны сверху.":
        m==Assets?L"Импортируйте OBJ или BMP. Двойной щелчок открывает изображение или модель.":
        m==Shader?L"WGSL: vs_main принимает location(0) vec3, fs_main возвращает цвет. WebGPU открывает предпросмотр.":
        L"Двойной щелчок по файлу открывает его. Ctrl+S сохраняет.");
#ifdef PINEAPPLE_WITH_IMGUI
    if(m==Scene) OpenStudio(s);
#endif
    InvalidateRect(s.view,nullptr,FALSE); return true;
}
void Remember(State& s) {
    if(s.sceneUndo.size()==16) s.sceneUndo.erase(s.sceneUndo.begin());
    s.sceneUndo.push_back(s.objects);
}
POINT Project(const State& s,const RECT& r,Vec3 v) {
    double cy=std::cos(s.yaw), sy=std::sin(s.yaw), cp=std::cos(s.pitch), sp=std::sin(s.pitch);
    double x=v.x*cy-v.z*sy, z=v.x*sy+v.z*cy;
    double y=v.y*cp-z*sp, k=std::min(r.right-r.left,r.bottom-r.top)*.15*s.zoom;
    return {(LONG)((r.left+r.right)/2+x*k),(LONG)((r.top+r.bottom)/2-y*k)};
}
Vec3 World(const SceneObject& o,Vec3 v) {
    double c=std::cos(o.rotation), t=std::sin(o.rotation);
    return {o.position.x+(v.x*c-v.z*t)*o.scale,o.position.y+v.y*o.scale,
            o.position.z+(v.x*t+v.z*c)*o.scale};
}
RECT ImageRect(const RECT& r,const PaintImage& image) {
    double k=std::min((double)(r.right-r.left)/image.width,(double)(r.bottom-r.top)/image.height);
    int w=(int)(image.width*k), h=(int)(image.height*k);
    int x=(r.right-w)/2, y=(r.bottom-h)/2;
    return {x,y,x+w,y+h};
}
void DrawScene(State& s,HDC dc,const RECT& r) {
    HBRUSH bg=CreateSolidBrush(RGB(27,31,37)); FillRect(dc,&r,bg); DeleteObject(bg);
    HPEN grid=CreatePen(PS_SOLID,1,RGB(47,54,62)), axis=CreatePen(PS_SOLID,1,RGB(81,97,113));
    HGDIOBJ old=SelectObject(dc,grid);
    auto line=[&](Vec3 a,Vec3 b) {
        POINT p=Project(s,r,a), q=Project(s,r,b);
        MoveToEx(dc,p.x,p.y,nullptr); LineTo(dc,q.x,q.y);
    };
    for(int i=-20;i<=20;++i) {
        SelectObject(dc,i==0?axis:grid);
        line({(double)i,0,-20},{(double)i,0,20});
        line({-20,0,(double)i},{20,0,(double)i});
    }
    HPEN normal=CreatePen(PS_SOLID,1,RGB(117,174,205)), selected=CreatePen(PS_SOLID,2,RGB(77,222,154));
    for(size_t n=0;n<s.objects.size();++n) {
        const auto& o=s.objects[n];
        std::vector<POINT> points; points.reserve(o.mesh.vertices.size());
        for(auto v:o.mesh.vertices) points.push_back(Project(s,r,World(o,v)));
        if(!o.image.empty() && points.size()>=4) {
            HBITMAP bmp=(HBITMAP)LoadImageW(nullptr,(s.root/o.image).c_str(),IMAGE_BITMAP,0,0,LR_LOADFROMFILE|LR_CREATEDIBSECTION);
            if(bmp) {
                BITMAP b{}; GetObjectW(bmp,sizeof(b),&b);
                HDC mem=CreateCompatibleDC(dc); auto prior=SelectObject(mem,bmp);
                POINT dest[]={points[0],points[1],points[3]};
                PlgBlt(dc,dest,mem,0,0,b.bmWidth,b.bmHeight,nullptr,0,0);
                SelectObject(mem,prior); DeleteDC(mem); DeleteObject(bmp);
            }
        }
        SelectObject(dc,(int)n==s.selected?selected:normal);
        for(const auto& face:o.mesh.faces) for(size_t j=0;j<face.size();++j) {
            int a=face[j], b=face[(j+1)%face.size()];
            if(a<0||b<0||a>=(int)points.size()||b>=(int)points.size()) continue;
            MoveToEx(dc,points[a].x,points[a].y,nullptr); LineTo(dc,points[b].x,points[b].y);
        }
        if((int)n==s.selected && s.vertexMode) {
            for(size_t j=0;j<points.size();++j) {
                HBRUSH b=CreateSolidBrush((int)j==s.vertex?RGB(255,190,50):RGB(77,222,154));
                RECT dot{points[j].x-3,points[j].y-3,points[j].x+4,points[j].y+4};
                FillRect(dc,&dot,b); DeleteObject(b);
            }
        }
    }
    SelectObject(dc,old);
    DeleteObject(grid); DeleteObject(axis); DeleteObject(normal); DeleteObject(selected);
}
void DrawView(State& s,HDC dc,const RECT& r) {
#ifdef PINEAPPLE_WITH_IMGUI
    if(s.mode==Scene) {
        FillRect(dc,&r,(HBRUSH)(COLOR_WINDOW+1));
        const wchar_t* text=L"Сцена отображается в окне ImGui Studio через WebGPU.";
        TextOutW(dc,12,12,text,(int)wcslen(text)); return;
    }
#endif
    if(s.mode==Scene) { DrawScene(s,dc,r); return; }
    HBRUSH bg=CreateSolidBrush(RGB(38,43,49)); FillRect(dc,&r,bg); DeleteObject(bg);
    if(s.mode==Paint && !s.image.pixels.empty()) {
        RECT dest=ImageRect(r,s.image);
        BITMAPINFO bi{}; bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth=s.image.width; bi.bmiHeader.biHeight=-s.image.height;
        bi.bmiHeader.biPlanes=1; bi.bmiHeader.biBitCount=32; bi.bmiHeader.biCompression=BI_RGB;
        SetStretchBltMode(dc,COLORONCOLOR);
        StretchDIBits(dc,dest.left,dest.top,dest.right-dest.left,dest.bottom-dest.top,
            0,0,s.image.width,s.image.height,s.image.pixels.data(),&bi,DIB_RGB_COLORS,SRCCOPY);
    } else if(s.mode==Assets) {
        int i=(int)SendMessageW(s.list,LB_GETCURSEL,0,0);
        SetBkMode(dc,TRANSPARENT); SetTextColor(dc,RGB(225,230,235));
        std::wstring text=i>=0 && i<(int)s.entries.size()?s.entries[i].filename().wstring():L"Выберите ассет слева.";
        TextOutW(dc,18,18,text.c_str(),(int)text.size());
        if(i>=0 && i<(int)s.entries.size() && Lower(s.entries[i].extension().wstring())==L".bmp") {
            PaintImage image;
            if(image.Load(s.entries[i])) {
                RECT area=r; area.top+=48; RECT d=ImageRect(area,image);
                BITMAPINFO bi{}; bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth=image.width;
                bi.bmiHeader.biHeight=-image.height; bi.bmiHeader.biPlanes=1; bi.bmiHeader.biBitCount=32;
                StretchDIBits(dc,d.left,d.top,d.right-d.left,d.bottom-d.top,0,0,image.width,image.height,
                    image.pixels.data(),&bi,DIB_RGB_COLORS,SRCCOPY);
            }
        }
    }
}
bool PaintPoint(State& s,int x,int y,int& px,int& py) {
    RECT r{}; GetClientRect(s.view,&r); RECT d=ImageRect(r,s.image);
    if(x<d.left||x>=d.right||y<d.top||y>=d.bottom||d.right==d.left||d.bottom==d.top) return false;
    px=(x-d.left)*s.image.width/(d.right-d.left); py=(y-d.top)*s.image.height/(d.bottom-d.top); return true;
}
void SelectAt(State& s,int x,int y) {
    RECT r{}; GetClientRect(s.view,&r);
    double best=45*45; int obj=-1, vertex=0;
    for(size_t n=0;n<s.objects.size();++n) {
        if(s.vertexMode && (int)n!=s.selected) continue;
        const auto& o=s.objects[n];
        if(s.vertexMode) {
            for(size_t j=0;j<o.mesh.vertices.size();++j) {
                POINT p=Project(s,r,World(o,o.mesh.vertices[j]));
                double d=(p.x-x)*(double)(p.x-x)+(p.y-y)*(double)(p.y-y);
                if(d<best) { best=d; obj=(int)n; vertex=(int)j; }
            }
        } else {
            POINT p=Project(s,r,o.position);
            double d=(p.x-x)*(double)(p.x-x)+(p.y-y)*(double)(p.y-y);
            if(d<best) { best=d; obj=(int)n; }
            for(auto v:o.mesh.vertices) {
                p=Project(s,r,World(o,v));
                d=(p.x-x)*(double)(p.x-x)+(p.y-y)*(double)(p.y-y);
                if(d<best) { best=d; obj=(int)n; }
            }
        }
    }
    if(obj>=0) { s.selected=obj; s.vertex=vertex; FillList(s); }
}
LRESULT CALLBACK ViewProc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    auto* s=(State*)GetWindowLongPtrW(w,GWLP_USERDATA);
    if(msg==WM_NCCREATE) {
        s=(State*)((CREATESTRUCTW*)lp)->lpCreateParams;
        SetWindowLongPtrW(w,GWLP_USERDATA,(LONG_PTR)s);
    }
    if(!s) return DefWindowProcW(w,msg,wp,lp);
#ifdef PINEAPPLE_WITH_IMGUI
    if(s->mode==Scene && (msg==WM_LBUTTONDOWN || msg==WM_RBUTTONDOWN || msg==WM_MOUSEMOVE || msg==WM_MOUSEWHEEL))
        return DefWindowProcW(w,msg,wp,lp);
#endif
    int x=GET_X_LPARAM(lp), y=GET_Y_LPARAM(lp);
    switch(msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{}; HDC dc=BeginPaint(w,&ps); RECT r{}; GetClientRect(w,&r);
        if(r.right>0&&r.bottom>0) {
            HDC mem=CreateCompatibleDC(dc); HBITMAP bmp=CreateCompatibleBitmap(dc,r.right,r.bottom);
            auto old=SelectObject(mem,bmp); DrawView(*s,mem,r); BitBlt(dc,0,0,r.right,r.bottom,mem,0,0,SRCCOPY);
            SelectObject(mem,old); DeleteObject(bmp); DeleteDC(mem);
        }
        EndPaint(w,&ps); return 0;
    }
    case WM_LBUTTONDOWN:
        SetFocus(w);
        if(s->mode==Paint) {
            int px,py;
            if(PaintPoint(*s,x,y,px,py)) {
                s->paintUndo=s->image.pixels; s->image.Stroke(px,py,px,py,s->brush,s->color);
                s->lastX=px; s->lastY=py; s->drawing=true; s->paintDirty=true; SetCapture(w);
            }
        } else if(s->mode==Scene) {
            SelectAt(*s,x,y);
            if(s->selected>=0) { Remember(*s); s->dragging=true; s->lastX=x; s->lastY=y; SetCapture(w); }
        }
        InvalidateRect(w,nullptr,FALSE); return 0;
    case WM_RBUTTONDOWN:
        if(s->mode==Scene) { s->orbit=true; s->lastX=x; s->lastY=y; SetCapture(w); }
        return 0;
    case WM_MOUSEMOVE:
        if(s->drawing) {
            int px,py;
            if(PaintPoint(*s,x,y,px,py)) {
                s->image.Stroke(s->lastX,s->lastY,px,py,s->brush,s->color);
                s->lastX=px; s->lastY=py;
            }
        } else if(s->orbit) {
            s->yaw+=(x-s->lastX)*.01; s->pitch=std::clamp(s->pitch+(y-s->lastY)*.01,-1.5,1.5);
            s->lastX=x; s->lastY=y;
        } else if(s->dragging && s->selected>=0) {
            RECT r{}; GetClientRect(w,&r);
            double k=std::max(1.0,std::min(r.right-r.left,r.bottom-r.top)*.15*s->zoom);
            double dx=(x-s->lastX)/k, dy=-(y-s->lastY)/k;
            auto& o=s->objects[s->selected];
            if(s->vertexMode && s->vertex<(int)o.mesh.vertices.size() && o.scale!=0) {
                auto& v=o.mesh.vertices[s->vertex]; v.x+=dx/o.scale; v.y+=dy/o.scale;
            } else { o.position.x+=dx*std::cos(s->yaw); o.position.z-=dx*std::sin(s->yaw); o.position.y+=dy; }
            s->sceneDirty=true; s->lastX=x; s->lastY=y;
        }
        InvalidateRect(w,nullptr,FALSE); return 0;
    case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_CAPTURECHANGED:
        s->drawing=s->dragging=s->orbit=false;
        if(msg!=WM_CAPTURECHANGED && GetCapture()==w) ReleaseCapture();
        return 0;
    case WM_MOUSEWHEEL:
        if(s->mode==Scene) { s->zoom=std::clamp(s->zoom*std::pow(1.15,GET_WHEEL_DELTA_WPARAM(wp)/120.0),.1,8.0); InvalidateRect(w,nullptr,FALSE); }
        return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}
struct InputValue { std::wstring value; const wchar_t* prompt; };
INT_PTR CALLBACK InputProc(HWND w,UINT m,WPARAM wp,LPARAM lp) {
    if(m==WM_INITDIALOG) {
        SetWindowLongPtrW(w,DWLP_USER,lp);
        auto* data=(InputValue*)lp; SetDlgItemTextW(w,IDC_PROMPT,data->prompt);
        SetWindowTextW(w,L"Ввод");
        SetDlgItemTextW(w,IDC_INPUT,data->value.c_str()); return TRUE;
    }
    if(m==WM_COMMAND && LOWORD(wp)==IDOK) {
        auto* value=(InputValue*)GetWindowLongPtrW(w,DWLP_USER);
        value->value=WindowText(GetDlgItem(w,IDC_INPUT)); EndDialog(w,IDOK); return TRUE;
    }
    if(m==WM_COMMAND && LOWORD(wp)==IDCANCEL) { EndDialog(w,IDCANCEL); return TRUE; }
    return FALSE;
}
void OpenTextFile(State& s,const fs::path& p) {
    if(p.empty() || !fs::is_regular_file(p) || !Confirm(s,s.textDirty)) return;
    SetEditor(s,ReadText(p),p); Status(s,p.wstring()); FillList(s);
}
void AddObject(State& s,SceneObject o) {
    Remember(s);
    if(o.name.empty()) o.name=L"Объект "+std::to_wstring(s.objects.size()+1);
    s.objects.push_back(std::move(o)); s.selected=(int)s.objects.size()-1;
    s.vertex=0; s.sceneDirty=true; FillList(s); InvalidateRect(s.view,nullptr,FALSE);
}
void AddAssetFile(State& s,const fs::path& path) {
    if(path.empty()) return;
    SceneObject o; o.name=path.stem().wstring();
    auto ext=Lower(path.extension().wstring());
    if(ext==L".obj") {
        if(!ReadObj(path,o.mesh)) { Warn(s,L"Не удалось прочитать OBJ."); return; }
    } else if(ext==L".bmp" || ext==L".png" || ext==L".jpg" || ext==L".jpeg") {
        PaintImage image;
        if(!ReadTexture(path,image.width,image.height,image.pixels)) { Warn(s,L"Не удалось прочитать изображение."); return; }
        double ratio=(double)image.width/image.height;
        o.mesh.vertices={{-ratio,1,0},{ratio,1,0},{ratio,-1,0},{-ratio,-1,0}};
        o.mesh.faces={{0,1,2,3}};
        std::error_code ec; o.image=fs::relative(path,s.root,ec);
        if(ec) o.image=path;
    } else { Warn(s,L"На сцену можно добавить OBJ, PNG, JPEG или BMP."); return; }
    if(SwitchMode(s,Scene)) AddObject(s,std::move(o));
}
void OpenSelection(State& s) {
    int i=(int)SendMessageW(s.list,LB_GETCURSEL,0,0);
    if(i<0||i>=(int)s.entries.size()) return;
    auto p=s.entries[i]; auto ext=Lower(p.extension().wstring());
    if(s.mode==Assets && (ext==L".obj"||ext==L".bmp"||ext==L".png"||ext==L".jpg"||ext==L".jpeg")) { AddAssetFile(s,p); return; }
    if(s.mode==Paint || ext==L".bmp") {
        if(!SwitchMode(s,Paint) || !Confirm(s,s.paintDirty)) return;
        PaintImage image;
        if(!image.Load(p)) { Warn(s,L"Не удалось открыть BMP."); return; }
        s.image=std::move(image); s.imageFile=p; s.paintDirty=false; s.paintUndo.clear();
        InvalidateRect(s.view,nullptr,FALSE); return;
    }
    if((s.mode==Code||s.mode==Shader) && IsText(p)) OpenTextFile(s,p);
}
void Command(State& s,int id) {
    switch(id) {
    case NewText: case NewShader:
        if(!Confirm(s,s.textDirty)) return;
        SetEditor(s,id==NewShader?DefaultShader():"",{},true); SetFocus(s.edit); break;
    case OpenText: {
        auto p=Dialog(s,false,s.mode==Shader?shaderFilter:textFilter,nullptr);
        if(!p.empty()) OpenTextFile(s,p); break;
    }
    case Save: SaveActive(s); break;
    case Undo:
        if(s.mode==Code||s.mode==Shader) SendMessageW(s.edit,EM_UNDO,0,0);
        else if(s.mode==Paint && !s.paintUndo.empty()) {
            s.image.pixels.swap(s.paintUndo); s.paintUndo.clear(); s.paintDirty=true; InvalidateRect(s.view,nullptr,FALSE);
        } else if(s.mode==Scene && !s.sceneUndo.empty()) {
            s.objects=std::move(s.sceneUndo.back()); s.sceneUndo.pop_back();
            s.selected=s.objects.empty()?-1:std::min(s.selected,(int)s.objects.size()-1);
            s.sceneDirty=true; FillList(s); InvalidateRect(s.view,nullptr,FALSE);
        }
        break;
    case Find: {
        InputValue input{{},L"Текст для поиска"};
        if(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_INPUT),s.window,InputProc,(LPARAM)&input)!=IDOK || input.value.empty()) break;
        auto needle=input.value;
        auto hay=Lower(WindowText(s.edit)); needle=Lower(needle);
        DWORD start=0,end=0; SendMessageW(s.edit,EM_GETSEL,(WPARAM)&start,(LPARAM)&end);
        size_t at=hay.find(needle,end); if(at==std::wstring::npos) at=hay.find(needle);
        if(at==std::wstring::npos) Status(s,L"Текст не найден.");
        else { SetFocus(s.edit); SendMessageW(s.edit,EM_SETSEL,at,at+needle.size()); SendMessageW(s.edit,EM_SCROLLCARET,0,0); }
        break;
    }
    case Run: case BuildProject: {
        auto script=s.root/(id==Run?L"pineapple-run.cmd":L"pineapple-build.cmd");
        if(fs::exists(script)) ShellExecuteW(s.window,L"open",script.c_str(),nullptr,s.root.c_str(),SW_SHOWNORMAL);
        else if(id==Run && fs::exists(s.root/L"index.html"))
            ShellExecuteW(s.window,L"open",(s.root/L"index.html").c_str(),nullptr,nullptr,SW_SHOWNORMAL);
        else Warn(s,L"Для сборки выберите среду Node.js, Bun или Deno при создании проекта.");
        break;
    }
    case Import: {
        auto p=Dialog(s,false,L"Все файлы\0*.*\0\0",nullptr);
        if(p.empty()) break;
        try {
            fs::create_directories(s.root/L"assets");
            if(!fs::copy_file(p,s.root/L"assets"/p.filename(),fs::copy_options::none)) Warn(s,L"Файл уже существует.");
            FillList(s);
        } catch (...) { Warn(s,L"Не удалось импортировать. Проверьте, нет ли файла с таким именем."); }
        break;
    }
    case AddAsset: {
        int i=(int)SendMessageW(s.list,LB_GETCURSEL,0,0);
        if(s.mode==Assets && i>=0 && i<(int)s.entries.size()) AddAssetFile(s,s.entries[i]);
        else { auto p=Dialog(s,false,L"Модели и изображения\0*.obj;*.bmp;*.png;*.jpg;*.jpeg\0\0",nullptr); AddAssetFile(s,p); }
        break;
    }
    case Folder:
        try { fs::create_directories(s.root/L"assets"); ShellExecuteW(s.window,L"open",(s.root/L"assets").c_str(),nullptr,nullptr,SW_SHOWNORMAL); }
        catch (...) { Warn(s,L"Не удалось открыть папку."); }
        break;
    case Refresh: FillList(s); break;
    case NewPaint:
        if(!SwitchMode(s,Paint) || !Confirm(s,s.paintDirty)) break;
        s.image.Reset(); s.imageFile.clear(); s.paintDirty=false; s.paintUndo.clear(); InvalidateRect(s.view,nullptr,FALSE); break;
    case OpenPaint: {
        auto p=Dialog(s,false,imageFilter,nullptr);
        if(p.empty() || !Confirm(s,s.paintDirty)) break;
        PaintImage image;
        if(!image.Load(p)) { Warn(s,L"Не удалось открыть BMP."); break; }
        s.image=std::move(image); s.imageFile=p; s.paintDirty=false; s.paintUndo.clear(); InvalidateRect(s.view,nullptr,FALSE); break;
    }
    case Color: {
        static COLORREF custom[16]{};
        CHOOSECOLORW c{}; c.lStructSize=sizeof(c); c.hwndOwner=s.window; c.lpCustColors=custom;
        c.rgbResult=RGB((s.color>>16)&255,(s.color>>8)&255,s.color&255); c.Flags=CC_FULLOPEN|CC_RGBINIT;
        if(ChooseColorW(&c)) s.color=(GetRValue(c.rgbResult)<<16)|(GetGValue(c.rgbResult)<<8)|GetBValue(c.rgbResult);
        break;
    }
    case Smaller: s.brush=std::max(1,s.brush-2); Status(s,L"Размер кисти: "+std::to_wstring(s.brush)); break;
    case Larger: s.brush=std::min(100,s.brush+2); Status(s,L"Размер кисти: "+std::to_wstring(s.brush)); break;
    case Cube: case Sphere: case Plane: {
        SceneObject o; o.name=id==Cube?L"Куб":id==Sphere?L"Сфера":L"Плоскость";
        o.mesh=id==Cube?MakeCube():id==Sphere?MakeSphere():MakePlane();
        AddObject(s,std::move(o)); break;
    }
    case Remove:
        if(s.selected>=0 && s.selected<(int)s.objects.size()) {
            Remember(s); s.objects.erase(s.objects.begin()+s.selected);
            s.selected=s.objects.empty()?-1:std::min(s.selected,(int)s.objects.size()-1);
            s.sceneDirty=true; FillList(s); InvalidateRect(s.view,nullptr,FALSE);
        }
        break;
    case Duplicate:
        if(s.selected>=0 && s.selected<(int)s.objects.size()) {
            auto o=s.objects[s.selected]; o.name+=L" копия"; o.position.x+=2.5; AddObject(s,std::move(o));
        }
        break;
    case Vertices:
        s.vertexMode=!s.vertexMode; s.vertex=0;
        Status(s,s.vertexMode?L"Редактирование вершин. Выберите точку или нажмите «След. точка».":L"Режим объектов.");
        InvalidateRect(s.view,nullptr,FALSE); break;
    case NextVertex:
        if(s.selected>=0 && s.selected<(int)s.objects.size() && !s.objects[s.selected].mesh.vertices.empty()) {
            s.vertexMode=true; s.vertex=(s.vertex+1)%(int)s.objects[s.selected].mesh.vertices.size();
            Status(s,L"Вершина "+std::to_wstring(s.vertex+1)); InvalidateRect(s.view,nullptr,FALSE);
        }
        break;
    case Export:
        if(s.selected>=0 && s.selected<(int)s.objects.size()) {
            auto p=Dialog(s,true,objFilter,L"obj");
            if(!p.empty() && !WriteObj(p,s.objects[s.selected].mesh)) Warn(s,L"Не удалось сохранить OBJ.");
        }
        break;
    case AssignShader:
        if(s.selected>=0 && s.selected<(int)s.objects.size()) {
            auto p=Dialog(s,false,shaderFilter,nullptr);
            if(!p.empty()) {
                std::error_code ec; auto rel=fs::relative(p,s.root,ec);
                Remember(s); s.objects[s.selected].shader=ec?p:rel; s.sceneDirty=true;
                Status(s,L"Шейдер назначен: "+p.wstring());
            }
        }
        break;
    case OpenScene: {
        auto p=Dialog(s,false,sceneFilter,nullptr);
        if(p.empty()) break;
        std::vector<SceneObject> objects;
        if(!ReadScene(p,objects)) { Warn(s,L"Не удалось прочитать сцену."); break; }
        if(s.sceneDirty) {
            int answer=MessageBoxW(s.window,L"Сохранить текущую сцену?",L"Pineapple-1x",MB_YESNOCANCEL|MB_ICONQUESTION);
            if(answer==IDCANCEL || (answer==IDYES && !SaveSceneFile(s))) break;
        }
        s.objects=std::move(objects); s.sceneFile=p; s.sceneDirty=false; s.selected=-1; s.sceneUndo.clear();
        FillList(s); InvalidateRect(s.view,nullptr,FALSE); break;
    }
    case ResetView: s.yaw=.55; s.pitch=.38; s.zoom=1; InvalidateRect(s.view,nullptr,FALSE); break;
    case Preview: {
#ifdef PINEAPPLE_WITH_IMGUI
        OpenStudio(s);
        if(s.studio && s.mode==Shader) s.studio->ShowShader(ToUtf8(WindowText(s.edit)));
        break;
#else
        std::filesystem::path output;
        std::vector<SceneObject> objects=s.objects; std::string shader;
        if(s.mode==Shader) { SceneObject o; o.mesh=MakeCube(); objects={o}; shader=ToUtf8(WindowText(s.edit)); }
        if(!WriteGpuPreview(s.root,objects,shader,output)) Warn(s,L"Не удалось создать предпросмотр.");
        else ShellExecuteW(s.window,L"open",output.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
        break;
#endif
    }
    case NewScene:
        if(s.sceneDirty) {
            int answer=MessageBoxW(s.window,L"Сохранить текущую сцену?",L"Pineapple-1x",MB_YESNOCANCEL|MB_ICONQUESTION);
            if(answer==IDCANCEL || (answer==IDYES && !SaveSceneFile(s))) break;
        }
        s.objects.clear(); s.sceneUndo.clear(); s.sceneFile.clear(); s.selected=-1;
        s.sceneDirty=false; FillList(s); InvalidateRect(s.view,nullptr,FALSE); break;
    case SaveSceneAs: SaveSceneFile(s,true); break;
    case RenameObject:
        if(s.selected>=0 && s.selected<(int)s.objects.size()) {
            InputValue input{s.objects[s.selected].name,L"Название объекта"};
            if(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_INPUT),s.window,InputProc,(LPARAM)&input)==IDOK && !input.value.empty()) {
                Remember(s); s.objects[s.selected].name=input.value; s.sceneDirty=true; FillList(s);
            }
        }
        break;
    case ResetTransform:
        if(s.selected>=0 && s.selected<(int)s.objects.size()) {
            Remember(s); auto& o=s.objects[s.selected]; o.position={}; o.rotation=0; o.scale=1;
            s.sceneDirty=true; InvalidateRect(s.view,nullptr,FALSE);
        }
        break;
    case ExportScene: {
        auto p=Dialog(s,true,L"JSON сцены\0*.json\0\0",L"json",s.root/L"scene.json");
        if(!p.empty() && !ExportSceneJson(p,s.objects)) Warn(s,L"Не удалось экспортировать сцену.");
        break;
    }
    }
}
HMENU EditorMenu() {
    HMENU bar=CreateMenu();
    auto group=[&](const wchar_t* title,std::initializer_list<Action> actions) {
        HMENU m=CreatePopupMenu();
        for(auto a:actions) AppendMenuW(m,MF_STRING,a.id,a.label);
        AppendMenuW(bar,MF_POPUP,(UINT_PTR)m,title);
    };
    group(L"Файл",{{L"Новый текст",NewText},{L"Открыть",OpenText},{L"Сохранить\tCtrl+S",Save},
          {L"Отменить\tCtrl+Z",Undo},{L"Найти\tCtrl+F",Find},{L"Запуск проекта",Run},{L"Сборка проекта",BuildProject}});
    group(L"Ассеты",{{L"Импортировать",Import},{L"Добавить на сцену",AddAsset},{L"Новый рисунок",NewPaint},
          {L"Открыть папку",Folder},{L"Обновить",Refresh}});
    group(L"Сцена",{{L"Новая сцена",NewScene},{L"Сохранить сцену как...",SaveSceneAs},{L"Экспорт JSON",ExportScene},
          {L"Переименовать объект",RenameObject},{L"Сбросить трансформацию",ResetTransform},
          {L"Куб",Cube},{L"Сфера",Sphere},{L"Плоскость",Plane},{L"Удалить объект",Remove},
          {L"Дублировать",Duplicate},{L"Редактировать вершины",Vertices},{L"Следующая вершина",NextVertex},
          {L"Экспорт OBJ",Export},{L"Назначить шейдер",AssignShader},{L"Открыть сцену",OpenScene},
          {L"Сбросить вид",ResetView},{L"Предпросмотр WebGPU",Preview}});
    group(L"Рисование",{{L"Новый рисунок",NewPaint},{L"Открыть BMP",OpenPaint},{L"Цвет кисти",Color},
          {L"Уменьшить кисть",Smaller},{L"Увеличить кисть",Larger}});
    group(L"Шейдер",{{L"Новый WGSL",NewShader}});
#ifdef PINEAPPLE_WITH_IMGUI
    HMENU studio=CreatePopupMenu();
    AppendMenuW(studio,MF_STRING,3300,L"Открыть Scene Layout Maker");
    AppendMenuW(bar,MF_POPUP,(UINT_PTR)studio,L"ImGui");
#endif
    return bar;
}
bool SceneKey(State& s,WPARAM key) {
    if(s.mode!=Scene) return false;
    if(s.selected<0 || s.selected>=(int)s.objects.size()) return false;
    auto& o=s.objects[s.selected];
    double dx=0,dy=0,dz=0;
    switch(key) {
    case VK_LEFT: dx=-.1; break; case VK_RIGHT: dx=.1; break;
    case VK_UP: dy=.1; break; case VK_DOWN: dy=-.1; break;
    case 'Q': dz=-.1; break; case 'E': dz=.1; break;
    case 'R': case VK_ADD: case VK_SUBTRACT: case VK_OEM_PLUS: case VK_OEM_MINUS: break;
    default: return false;
    }
    Remember(s);
    if(s.vertexMode && s.vertex<(int)o.mesh.vertices.size() && (dx||dy||dz)) {
        auto& v=o.mesh.vertices[s.vertex]; v.x+=dx; v.y+=dy; v.z+=dz;
    } else {
        o.position.x+=dx; o.position.y+=dy; o.position.z+=dz;
        if(key=='R') o.rotation+=.15;
        if(key==VK_ADD||key==VK_OEM_PLUS) o.scale*=1.1;
        if(key==VK_SUBTRACT||key==VK_OEM_MINUS) o.scale=std::max(.01,o.scale/1.1);
    }
    s.sceneDirty=true; InvalidateRect(s.view,nullptr,FALSE); return true;
}
bool CloseEditor(State& s) {
    if((s.mode==Code||s.mode==Shader) && !Confirm(s,s.textDirty)) return false;
    if(s.mode==Paint && !Confirm(s,s.paintDirty)) return false;
    if(s.sceneDirty) {
        int a=MessageBoxW(s.window,L"Сохранить сцену?",L"Pineapple-1x",MB_YESNOCANCEL|MB_ICONQUESTION);
        if(a==IDCANCEL) return false;
        if(a==IDYES) {
            if(!SaveSceneFile(s)) return false;
        }
    }
    return true;
}
#ifdef PINEAPPLE_WITH_IMGUI
void OpenStudio(State& s) {
    if(s.studio) {
        if(s.studio->IsOpen()) { s.studio->Open(s.window,s.root); return; }
        s.studio.reset();
    }
    auto sync=[&s]() {
        if(s.mode==Scene) FillList(s);
        InvalidateRect(s.view,nullptr,FALSE);
    };
    auto action=[&s](StudioAction a) {
        if(a==StudioAction::Tools) { ShowWindow(s.window,SW_RESTORE); SetForegroundWindow(s.window); return; }
        if(a==StudioAction::Save) { SaveSceneFile(s); return; }
        if(!SwitchMode(s,Scene)) return;
        switch(a) {
        case StudioAction::Cube: Command(s,Cube); break;
        case StudioAction::Sphere: Command(s,Sphere); break;
        case StudioAction::Plane: Command(s,Plane); break;
        case StudioAction::Delete: Command(s,Remove); break;
        case StudioAction::Duplicate: Command(s,Duplicate); break;
        case StudioAction::Undo: Command(s,Undo); break;
        case StudioAction::Shader: Command(s,AssignShader); break;
        default: break;
        }
    };
    s.studio=std::make_unique<ImGuiStudio>(s.objects,s.selected,
        [&s](){ Remember(s); },
        [&s,sync](){ s.sceneDirty=true; sync(); },sync,action,
        [&s](){ auto p=Dialog(s,false,shaderFilter,nullptr); return p.empty()?std::string{}:ReadText(p); },
        [&s](const std::string& source) {
            auto p=Dialog(s,true,shaderFilter,L"wgsl",s.root/L"shaders"/L"basic.wgsl");
            if(!p.empty() && !WriteText(p,source)) Warn(s,L"Не удалось сохранить WGSL.");
        });
    if(!s.studio->Open(s.window,s.root)) {
        s.studio.reset(); Warn(s,L"Не удалось запустить ImGui Studio с WebGPU.");
    }
}
#endif
LRESULT CALLBACK EditorProc(HWND w,UINT m,WPARAM wp,LPARAM lp) {
    auto* s=(State*)GetWindowLongPtrW(w,GWLP_USERDATA);
    if(m==WM_NCCREATE) {
        s=(State*)((CREATESTRUCTW*)lp)->lpCreateParams; s->window=w;
        SetWindowLongPtrW(w,GWLP_USERDATA,(LONG_PTR)s);
    }
    if(!s) return DefWindowProcW(w,m,wp,lp);
    switch(m) {
    case WM_CREATE: {
        auto child=[&](const wchar_t* cls,const wchar_t* label,DWORD style,int id) {
            HWND c=CreateWindowExW(0,cls,label,WS_CHILD|WS_VISIBLE|style,0,0,10,10,w,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
            SendMessageW(c,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),TRUE); return c;
        };
        const wchar_t* names[]={L"Код",L"Ассеты",L"Сцена",L"Рисование",L"Шейдеры"};
        for(int i=0;i<5;++i) s->tabs[i]=child(L"BUTTON",names[i],WS_TABSTOP|BS_PUSHBUTTON,3000+i);
#ifdef PINEAPPLE_WITH_IMGUI
        HWND studio=child(L"BUTTON",L"ImGui Studio",WS_TABSTOP|BS_PUSHBUTTON,3300);
        MoveWindow(studio,570,8,130,30,TRUE);
#endif
        for(int i=0;i<8;++i) s->actions[i]=child(L"BUTTON",L"",WS_TABSTOP|BS_PUSHBUTTON,3100+i);
        s->list=child(L"LISTBOX",L"",WS_TABSTOP|WS_BORDER|WS_VSCROLL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,3200);
        s->edit=child(L"EDIT",L"",WS_TABSTOP|WS_BORDER|WS_HSCROLL|WS_VSCROLL|ES_MULTILINE|ES_AUTOVSCROLL|ES_AUTOHSCROLL|ES_WANTRETURN,3201);
        s->mono=CreateFontW(17,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,FIXED_PITCH,L"Consolas");
        if(s->mono) SendMessageW(s->edit,WM_SETFONT,(WPARAM)s->mono,TRUE);
        SendMessageW(s->edit,EM_SETLIMITTEXT,8*1024*1024,0);
        s->view=CreateWindowExW(WS_EX_CLIENTEDGE,L"PineappleView",L"",WS_CHILD|WS_TABSTOP,
            0,0,10,10,w,nullptr,GetModuleHandleW(nullptr),s);
        s->status=child(L"STATIC",L"",SS_LEFT,3202);
        s->image.Reset();
        auto scene=s->root/L"scenes"/L"main.scene";
        if(fs::is_regular_file(scene) && ReadScene(scene,s->objects)) s->sceneFile=scene;
        auto p=s->root/L"src"/L"main.ts";
        if(!fs::is_regular_file(p)) p=s->root/L"src"/L"main.js";
        if(fs::is_regular_file(p)) SetEditor(*s,ReadText(p),p);
        ShowWindow(s->view,SW_HIDE);
        for(int i=0;i<5;++i) EnableWindow(s->tabs[i],i!=Code);
        SetActions(*s); FillList(*s); Layout(*s);
        Status(*s,L"Двойной щелчок по файлу открывает его. Ctrl+S сохраняет.");
        return 0;
    }
    case WM_GETMINMAXINFO: {
        auto* info=(MINMAXINFO*)lp; info->ptMinTrackSize={970,560}; return 0;
    }
    case WM_SIZE: if(s->status) Layout(*s); return 0;
    case WM_COMMAND: {
        int id=LOWORD(wp), notify=HIWORD(wp);
#ifdef PINEAPPLE_WITH_IMGUI
        if(id==3300) { OpenStudio(*s); return 0; }
#endif
        if(id>=3000 && id<3005) { SwitchMode(*s,(Mode)(id-3000)); return 0; }
        if(id==3201 && notify==EN_CHANGE && !s->setting && (s->mode==Code||s->mode==Shader)) {
            s->textDirty=true; return 0;
        }
        if(id==3200) {
            if(notify==LBN_DBLCLK) OpenSelection(*s);
            if(notify==LBN_SELCHANGE) {
                if(s->mode==Scene) {
                    s->selected=(int)SendMessageW(s->list,LB_GETCURSEL,0,0); s->vertex=0;
                }
                InvalidateRect(s->view,nullptr,FALSE);
            }
            return 0;
        }
        if((id>=NewText && id<=ExportScene)) {
            if(id==NewText && s->mode!=Code && !SwitchMode(*s,Code)) return 0;
            if(id>=Cube && id<=ResetView && id!=NewShader && id!=Preview && id!=Undo &&
                id!=Refresh && id!=Folder && s->mode!=Scene && !SwitchMode(*s,Scene)) return 0;
            if(id>=NewScene && id<=ExportScene && s->mode!=Scene && !SwitchMode(*s,Scene)) return 0;
            if(id==NewShader && s->mode!=Shader && !SwitchMode(*s,Shader)) return 0;
            if((id==OpenPaint||id==Color||id==Smaller||id==Larger) && s->mode!=Paint && !SwitchMode(*s,Paint)) return 0;
            if(id==Find && s->mode!=Code && s->mode!=Shader) return 0;
            if(id==OpenText && s->mode!=Code && s->mode!=Shader && !SwitchMode(*s,Code)) return 0;
            if(id==Preview && s->mode!=Shader && s->mode!=Scene && !SwitchMode(*s,Scene)) return 0;
            if(id==Import && s->mode!=Assets) SwitchMode(*s,Assets);
            Command(*s,id); return 0;
        }
        break;
    }
    case WM_CLOSE: if(CloseEditor(*s)) DestroyWindow(w); return 0;
    case WM_DESTROY: if(s->mono) DeleteObject(s->mono); return 0;
    }
    return DefWindowProcW(w,m,wp,lp);
}
}
void RunEditor(HWND owner,const fs::path& root) {
    HINSTANCE instance=GetModuleHandleW(nullptr);
    WNDCLASSW view{}; view.lpfnWndProc=ViewProc; view.hInstance=instance; view.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    view.lpszClassName=L"PineappleView"; RegisterClassW(&view);
    WNDCLASSW cls{}; cls.lpfnWndProc=EditorProc; cls.hInstance=instance; cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    cls.hbrBackground=(HBRUSH)(COLOR_WINDOW+1); cls.lpszClassName=L"PineappleEditor"; RegisterClassW(&cls);
    State s; s.root=root;
    HWND w=CreateWindowExW(0,cls.lpszClassName,(L"Pineapple-1x Studio — "+root.filename().wstring()).c_str(),
        WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,1200,780,owner,EditorMenu(),instance,&s);
    if(!w) { MessageBoxW(owner,L"Не удалось открыть редактор.",L"Pineapple-1x",MB_OK|MB_ICONWARNING); return; }
    EnableWindow(owner,FALSE); ShowWindow(w,SW_SHOW); UpdateWindow(w);
#ifdef PINEAPPLE_WITH_IMGUI
    OpenStudio(s);
#endif
    MSG msg{};
    auto dispatch=[&](MSG& msg) {
        if(msg.message==WM_KEYDOWN && (msg.hwnd==w || IsChild(w,msg.hwnd))) {
            bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
            if(ctrl && (msg.wParam=='S'||msg.wParam=='Z'||msg.wParam=='F')) {
                int id=msg.wParam=='S'?Save:msg.wParam=='Z'?Undo:Find;
                if(id!=Find || s.mode==Code||s.mode==Shader) Command(s,id);
                return;
            }
            if(s.mode==Scene && !ctrl && SceneKey(s,msg.wParam)) return;
        }
        if((msg.hwnd!=w && !IsChild(w,msg.hwnd)) || !IsDialogMessageW(w,&msg)) {
            TranslateMessage(&msg); DispatchMessageW(&msg);
        }
    };
    bool quit=false;
    while(IsWindow(w) && !quit) {
#ifdef PINEAPPLE_WITH_IMGUI
        if(s.studio && !s.studio->IsOpen()) s.studio.reset();
        if(s.studio) {
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                if(msg.message==WM_QUIT) { PostQuitMessage((int)msg.wParam); quit=true; break; }
                dispatch(msg);
            }
            if(!IsWindow(w) || quit) break;
            if(s.studio && s.studio->IsOpen()) {
                s.studio->Render();
                if(s.studio->IsWindowIconic()) MsgWaitForMultipleObjects(0,nullptr,FALSE,50,QS_ALLINPUT);
            }
            continue;
        }
#endif
        int result=GetMessageW(&msg,nullptr,0,0);
        if(result<=0) { if(result==0) PostQuitMessage((int)msg.wParam); break; }
        dispatch(msg);
    }
#ifdef PINEAPPLE_WITH_IMGUI
    s.studio.reset();
#endif
    if(IsWindow(w)) DestroyWindow(w);
    EnableWindow(owner,TRUE); SetForegroundWindow(owner);
}
