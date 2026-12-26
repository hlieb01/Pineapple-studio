#include "scene.h"
#include "textio.h"
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <limits>

namespace fs = std::filesystem;
namespace {
constexpr double pi = 3.14159265358979323846;
std::string Encode(const std::wstring& s) {
    return ToUtf8(s);
}
std::wstring Decode(const std::string& s) {
    return FromUtf8(s);
}
bool Finite(double n) { return std::isfinite(n) && std::abs(n) < 1e8; }
}
Vec3 SceneTransform(const SceneObject& o,Vec3 p) {
    p={p.x*o.scale*o.scaleAxes.x,p.y*o.scale*o.scaleAxes.y,p.z*o.scale*o.scaleAxes.z};
    double c=std::cos(o.rotationX),s=std::sin(o.rotationX);
    p={p.x,p.y*c-p.z*s,p.y*s+p.z*c};
    c=std::cos(o.rotation); s=std::sin(o.rotation);
    p={p.x*c-p.z*s,p.y,p.x*s+p.z*c};
    c=std::cos(o.rotationZ); s=std::sin(o.rotationZ);
    return {o.position.x+p.x*c-p.y*s,o.position.y+p.x*s+p.y*c,o.position.z+p.z};
}
Mesh MakeCube() {
    Mesh m;
    m.vertices = {{-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},
                  {-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1}};
    m.faces = {{0,3,2,1},{4,5,6,7},{0,1,5,4},{3,7,6,2},{0,4,7,3},{1,2,6,5}};
    return m;
}
Mesh MakePlane() {
    Mesh m;
    m.vertices = {{-1,0,-1},{1,0,-1},{1,0,1},{-1,0,1}};
    m.faces = {{0,3,2,1}};
    return m;
}
Mesh MakeSphere() {
    Mesh m;
    constexpr int rings = 12, segments = 20;
    for (int y=0; y<=rings; ++y) {
        double a = pi * y / rings;
        for (int x=0; x<segments; ++x) {
            double b = 2*pi*x/segments;
            m.vertices.push_back({std::sin(a)*std::cos(b), std::cos(a), std::sin(a)*std::sin(b)});
        }
    }
    for (int y=0; y<rings; ++y) for (int x=0; x<segments; ++x) {
        int a=y*segments+x, b=y*segments+(x+1)%segments;
        m.faces.push_back({a,b,b+segments,a+segments});
    }
    return m;
}
Mesh MakeCylinder(bool cone) {
    Mesh m; constexpr int n=24;
    for(int i=0;i<n;++i) {
        double a=2*pi*i/n; m.vertices.push_back({std::cos(a),-1,std::sin(a)});
    }
    if(cone) {
        m.vertices.push_back({0,1,0});
        for(int i=0;i<n;++i) m.faces.push_back({i,(i+1)%n,n});
    } else {
        for(int i=0;i<n;++i) { double a=2*pi*i/n; m.vertices.push_back({std::cos(a),1,std::sin(a)}); }
        for(int i=0;i<n;++i) m.faces.push_back({i,(i+1)%n,(i+1)%n+n,i+n});
        std::vector<int> top; for(int i=0;i<n;++i) top.push_back(i+n); m.faces.push_back(std::move(top));
    }
    std::vector<int> bottom; for(int i=n-1;i>=0;--i) bottom.push_back(i); m.faces.push_back(std::move(bottom));
    return m;
}
bool ReadObj(const fs::path& path, Mesh& mesh) {
    std::ifstream in(path);
    if (!in) return false;
    Mesh result;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        std::string tag; row >> tag;
        if (tag == "v") {
            Vec3 v;
            if (!(row >> v.x >> v.y >> v.z) || !Finite(v.x) || !Finite(v.y) || !Finite(v.z)) return false;
            result.vertices.push_back(v);
        } else if (tag == "f" || tag == "l") {
            std::vector<int> face;
            std::string token;
            while (row >> token) {
                if (token[0] == '#') break;
                try {
                    int i = std::stoi(token.substr(0, token.find('/')));
                    if (i < 0) i = (int)result.vertices.size() + i;
                    else --i;
                    if (i < 0 || i >= (int)result.vertices.size()) return false;
                    face.push_back(i);
                } catch (...) { return false; }
            }
            if (face.size() >= 2) result.faces.push_back(std::move(face));
        }
        if (result.vertices.size() > 1000000 || result.faces.size() > 1000000) return false;
    }
    if (result.vertices.empty()) return false;
    mesh = std::move(result); return true;
}
bool WriteObj(const fs::path& path, const Mesh& mesh) {
    std::ofstream out(path);
    out << "# Pineapple-1x OBJ\n";
    for (auto v : mesh.vertices) out << "v " << v.x << ' ' << v.y << ' ' << v.z << '\n';
    for (const auto& f : mesh.faces) {
        out << (f.size()==2 ? "l" : "f");
        for (int i : f) out << ' ' << i+1;
        out << '\n';
    }
    out.close(); return !!out;
}
bool SaveScene(const fs::path& path, const std::vector<SceneObject>& objects) {
    std::ofstream out(path, std::ios::binary);
    out << "PINEAPPLE_SCENE 3\n" << objects.size() << '\n' << std::setprecision(17);
    for (const auto& o : objects) {
        out << std::quoted(Encode(o.name)) << ' ' << std::quoted(Encode(o.image.wstring())) << ' '
            << std::quoted(Encode(o.shader.wstring())) << '\n';
        out << o.position.x << ' ' << o.position.y << ' ' << o.position.z << ' ' << o.rotation << ' ' << o.scale << '\n';
        out << o.rotationX << ' ' << o.rotationZ << ' ' << o.scaleAxes.x << ' ' << o.scaleAxes.y << ' ' << o.scaleAxes.z << '\n';
        out << o.mesh.vertices.size() << ' ' << o.mesh.faces.size() << '\n';
        for (auto v : o.mesh.vertices) out << v.x << ' ' << v.y << ' ' << v.z << '\n';
        for (const auto& f : o.mesh.faces) {
            out << f.size();
            for (int i : f) out << ' ' << i;
            out << '\n';
        }
    }
    out.close(); return !!out;
}
bool ReadScene(const fs::path& path, std::vector<SceneObject>& objects) {
    std::ifstream in(path, std::ios::binary);
    std::string magic; int version; size_t count;
    if (!(in >> magic >> version >> count) || magic != "PINEAPPLE_SCENE" || (version < 1 || version > 3) || count > 10000) return false;
    std::vector<SceneObject> result;
    for (size_t n=0; n<count; ++n) {
        SceneObject o; std::string name, image, shader; size_t nv, nf;
        if (!(in >> std::quoted(name) >> std::quoted(image))) return false;
        if (version >= 2 && !(in >> std::quoted(shader))) return false;
        if (!(in >> o.position.x >> o.position.y >> o.position.z
              >> o.rotation >> o.scale) ||
              !Finite(o.position.x) || !Finite(o.position.y) || !Finite(o.position.z) || !Finite(o.rotation) || !Finite(o.scale)) return false;
        if(version>=3 && (!(in >> o.rotationX >> o.rotationZ >> o.scaleAxes.x >> o.scaleAxes.y >> o.scaleAxes.z) ||
            !Finite(o.rotationX) || !Finite(o.rotationZ) || !Finite(o.scaleAxes.x) || !Finite(o.scaleAxes.y) || !Finite(o.scaleAxes.z))) return false;
        if(!(in >> nv >> nf) || nv>1000000 || nf>1000000) return false;
        o.name = Decode(name); o.image = Decode(image); o.shader = Decode(shader);
        for (size_t i=0; i<nv; ++i) {
            Vec3 v;
            if (!(in >> v.x >> v.y >> v.z) || !Finite(v.x) || !Finite(v.y) || !Finite(v.z)) return false;
            o.mesh.vertices.push_back(v);
        }
        for (size_t i=0; i<nf; ++i) {
            size_t k; if (!(in >> k) || k < 2 || k > 10000) return false;
            std::vector<int> f;
            for (size_t j=0; j<k; ++j) {
                int index; if (!(in >> index) || index < 0 || index >= (int)nv) return false;
                f.push_back(index);
            }
            o.mesh.faces.push_back(std::move(f));
        }
        result.push_back(std::move(o));
    }
    objects = std::move(result); return true;
}
bool ExportSceneJson(const fs::path& path,const std::vector<SceneObject>& objects) {
    std::ostringstream out; out << std::setprecision(9) << "{\"version\":1,\"objects\":[";
    bool first=true;
    for(const auto& o:objects) {
        if(!first) out << ','; first=false;
        out << "{\"name\":" << JsString(ToUtf8(o.name))
            << ",\"image\":" << JsString(ToUtf8(o.image.generic_wstring()))
            << ",\"shader\":" << JsString(ToUtf8(o.shader.generic_wstring()))
            << ",\"position\":[" << o.position.x << ',' << o.position.y << ',' << o.position.z
            << "],\"rotationY\":" << o.rotation << ",\"rotationX\":" << o.rotationX << ",\"rotationZ\":" << o.rotationZ
            << ",\"scale\":" << o.scale << ",\"scaleAxes\":[" << o.scaleAxes.x << ',' << o.scaleAxes.y << ',' << o.scaleAxes.z << "],\"vertices\":[";
        for(size_t i=0;i<o.mesh.vertices.size();++i) {
            if(i) out << ',';
            auto v=o.mesh.vertices[i]; out << '[' << v.x << ',' << v.y << ',' << v.z << ']';
        }
        out << "],\"faces\":[";
        for(size_t i=0;i<o.mesh.faces.size();++i) {
            if(i) out << ',';
            out << '[';
            for(size_t j=0;j<o.mesh.faces[i].size();++j) { if(j) out << ','; out << o.mesh.faces[i][j]; }
            out << ']';
        }
        out << "]}";
    }
    out << "]}\n";
    return WriteText(path,out.str());
}
