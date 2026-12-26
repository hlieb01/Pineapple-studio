#include "scene_layout_export.h"
#include "scene_view_data.h"
#include "textio.h"
#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace fs=std::filesystem;
namespace {
void Put(const fs::path& path,const std::string& text) {
    if(!WriteText(path,text)) throw std::runtime_error("Cannot write "+path.u8string());
}
std::string Component(const std::string& name,bool ts) {
    return "\"use client\";\nimport { useEffect, useRef } from \"react\";\n"
        "import { startScene } from \"./scene-view.js\";\n\n"
        "export default function SceneLayout"+std::string(ts?"TS":"JS")+
        (ts?"({ sceneUrl = \"/scene-layout/"+name+"/scene.json\" }: { sceneUrl?: string })":
            "({ sceneUrl = \"/scene-layout/"+name+"/scene.json\" })")+
        " {\n  const canvas = useRef"+std::string(ts?"<HTMLCanvasElement>(null)":"(null)")+";\n"
        "  useEffect(() => {\n    const element = canvas.current;\n    if (!element) return;\n"
        "    const controller = new AbortController();\n    let stop"+std::string(ts?": (() => void) | undefined":"")+";\n"
        "    startScene(element, sceneUrl, controller.signal).then(cleanup => {\n"
        "      if (controller.signal.aborted) cleanup(); else stop = cleanup;\n"
        "    }).catch(error => { if (!controller.signal.aborted) console.error(error); });\n"
        "    return () => { controller.abort(); stop?.(); };\n  }, [sceneUrl]);\n"
        "  return <canvas ref={canvas} style={{ width: \"100%\", height: \"100%\", minHeight: 360, display: \"block\" }} />;\n}\n";
}
}
std::string ExportSceneLayout(const fs::path& project,const std::string& name,const std::vector<SceneObject>& objects,bool overwrite) {
    try {
        if(!fs::is_directory(project) || name.empty() || name.size()>64 ||
           !std::all_of(name.begin(),name.end(),[](unsigned char c){return std::isalnum(c) || c=='-' || c=='_';}))
            return "Use a project folder and a name containing letters, digits, - or _";
        auto source=project/"scene-layout"/name, assets=project/"public"/"scene-layout"/name;
        if(!overwrite && (fs::exists(source) || fs::exists(assets))) return "Export already exists. Enable overwrite to replace generated files.";
        auto copy=objects;
        for(size_t i=0;i<copy.size();++i) for(auto* field:{&copy[i].image,&copy[i].shader}) {
            if(field->empty()) continue;
            auto input=project / *field;
            if(!fs::is_regular_file(input)) throw std::runtime_error("Missing asset: "+input.u8string());
            auto relative=fs::path("assets")/(std::to_string(i)+(field==&copy[i].image?"-image":"-shader")+input.extension().u8string());
            fs::create_directories((assets/relative).parent_path());
            fs::copy_file(input,assets/relative,fs::copy_options::overwrite_existing);
            *field=relative;
        }
        fs::create_directories(source); fs::create_directories(assets);
        if(!ExportSceneJson(assets/"scene.json",copy)) throw std::runtime_error("Cannot write scene JSON");
        Put(source/"scene-view.js",SceneViewSource);
        Put(source/"scene-view.d.ts","export function startScene(canvas: HTMLCanvasElement, sceneUrl: string, signal?: AbortSignal): Promise<() => void>;\n");
        Put(source/"SceneLayoutJS.jsx",Component(name,false));
        Put(source/"SceneLayoutTS.tsx",Component(name,true));
        return {};
    } catch(const std::exception& e) { return e.what(); }
}
