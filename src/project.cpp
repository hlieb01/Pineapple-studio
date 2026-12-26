#include "project.h"
#include "webstack.h"
#include "kit.h"
#include "tools/languages.h"
#include "tools/language_catalog.h"
#include "textio.h"
#include <algorithm>
#include <cwctype>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;
namespace {
std::string Utf8(const std::wstring& value)
{
    return ToUtf8(value);
}
std::wstring Wide(const std::string& value)
{
    return FromUtf8(value);
}
bool ValidUrl(const std::wstring& url)
{
    if (url.empty()) return true;
    if (url.rfind(L"https://", 0) != 0 || url.size() <= 8 || url[8] == L'/') return false;
    return std::none_of(url.begin(), url.end(), [](wchar_t c) {
        return std::iswspace(c) || c < 32 || c == L'"' || c == L'\'' || c == L'<' || c == L'>' || c == L'\\';
    });
}
std::string Html(const std::wstring& value)
{
    std::string out;
    for (char c : Utf8(value)) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else out += c;
    }
    return out;
}
void Write(const fs::path& path, const std::string& content)
{
    std::ofstream file(path, std::ios::binary);
    file << content;
    file.close();
    if (!file) throw std::runtime_error("Write failed");
}
std::string Loader(const ProjectSettings& s)
{
    std::string code = R"JS((function () {
    "use strict";
    async function loadWasm(url, imports = {}) {
        const response = await fetch(url);
        if (!response.ok) throw new Error("Wasm HTTP " + response.status);
        const result = await WebAssembly.instantiate(await response.arrayBuffer(), imports);
        return result.instance.exports;
    }
    function loadScript(url) {
        return new Promise((resolve, reject) => {
            const script = document.createElement("script");
            script.src = url;
            script.onload = () => resolve(true);
            script.onerror = () => reject(new Error("Cannot load script: " + url));
            document.head.appendChild(script);
        });
    }
    const api = { loadWasm, library: Promise.resolve(null) };
    window.Pineapple = api;
)JS";
    if (!s.customUrl.empty()) {
        code += "    const url = \"" + Utf8(s.customUrl) + "\";\n";
        if (s.customType == 0) code += "    api.library = loadScript(url);\n";
        else if (s.customType == 1) code += "    api.library = import(url);\n";
        else code += "    api.library = loadWasm(url);\n";
        code += "    api.library.catch(error => console.error(\"Pineapple library:\", error));\n";
    }
    code += "})();\n";
    return code;
}
}

std::wstring CreateProject(const fs::path& parent, const ProjectSettings& s, fs::path& projectFile)
{
    const auto markup=MarkupName(s);
    if(markup!="html5" && markup!="html" && markup!="htm" && markup!="xhtml" && markup!="html3" && markup!="html4")
        return L"Неизвестная разметка.";
    if((!s.language.empty() && s.language!="javascript" && s.language!="typescript" && !ExtraLanguage(s.language)) ||
       (ExtraLanguage(s.language) && (s.runtime || s.framework || s.webgpu || markup!="html5" ||
                                     !s.threeUrl.empty() || !s.phaserUrl.empty() || !s.customUrl.empty())))
        return L"Для этого языка выберите HTML5 без веб-фреймворка и WebGPU.";
    if(ExtraLanguage(s.language)) {
        const auto* info=FindLanguage(s.language);
        if(info && !ValidateLanguageRuntime(s.language,info->runtime).empty()) return L"Несовместимая среда выполнения.";
    }
    if (s.name.empty() || s.name.size() > 80 || s.name == L"." || s.name == L".." ||
        s.name.back() == L'.' || s.name.back() == L' ' ||
        s.name.find_first_of(L"<>:\"/\\|?*") != std::wstring::npos ||
        std::any_of(s.name.begin(), s.name.end(), [](wchar_t c) { return c < 32; }))
        return L"Введите допустимое имя папки Windows.";
    if (!ValidUrl(s.threeUrl) || !ValidUrl(s.phaserUrl) || !ValidUrl(s.customUrl) ||
        s.customType < 0 || s.customType > 2)
        return L"Адреса CDN должны начинаться с https:// и не содержать пробелов или кавычек.";
    if (s.runtime < 0 || s.runtime > 3 || s.framework < 0 || s.framework > 2 ||
        (s.runtime && markup!="html5") || ((s.framework || s.webgpu) && (!s.runtime || markup!="html5")))
        return L"Некорректные настройки веб-проекта.";
    try {
        if (!fs::is_directory(parent)) return L"Выберите существующую папку проектов.";
        fs::path root = parent / s.name;
        if (!fs::create_directory(root)) return L"Папка с таким именем уже существует.";
        fs::create_directory(root / L"src");
        if (!WriteGameKit(root)) throw std::runtime_error("Game API unavailable");
        if (ExtraLanguage(s.language)) {
            WriteLanguageProject(root,s);
        } else if (s.runtime || s.framework || s.webgpu) {
            if (!CreateWebStack(root, s, Loader(s))) throw std::runtime_error("Web stack generation failed");
        } else {
        std::string html = "<!doctype html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n";
        html += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>" + Html(s.name) + "</title>\n";
        html += "<style>html,body{margin:0;width:100%;height:100%;background:#000;color:#fff}canvas{display:block;width:100%;height:100%}</style>\n";
        if (!s.threeUrl.empty()) {
            html += "<script type=\"importmap\">\n{\"imports\":{\"three\":\"" + Utf8(s.threeUrl) + "\"}}\n</script>\n";
        }
        if (!s.phaserUrl.empty()) html += "<script src=\"" + Html(s.phaserUrl) + "\"></script>\n";
        html += "</head>\n<body>\n";
        if (s.html5) html += "<canvas id=\"game\" width=\"1280\" height=\"720\"></canvas>\n";
        html += "<script src=\"src/pineapple-loader.js\"></script>\n";
        html += "<script src=\"" + std::string(s.typescript ? "dist/main.js" : "src/main.js") + "\"></script>\n</body>\n</html>\n";
        Write(root / MarkupFile(s), FormatMarkup(html,s));
        Write(root / L"src" / L"pineapple-loader.js", Loader(s));
        std::string source = s.html5 && (!s.threeUrl.empty() || !s.phaserUrl.empty())
            ? "const canvas = document.querySelector(\"canvas\");\n"
            : s.html5
            ? "const canvas = document.querySelector(\"canvas\");\nif (canvas) {\n    const context = canvas.getContext(\"2d\");\n    if (context) {\n        context.fillStyle = \"#000000\";\n        context.fillRect(0, 0, canvas.width, canvas.height);\n    }\n}\n"
            : "// Pineapple-1x project entry point.\n";
        if (s.html5 && !s.phaserUrl.empty()) {
            source += "\nif (canvas) {\n    new Phaser.Game({ type: Phaser.AUTO, canvas, width: 1280, height: 720, backgroundColor: \"#000000\" });\n}\n";
        }
        if (!s.threeUrl.empty()) {
            source += "\nimport(\"three\").then((three) => {\n";
            if (s.html5 && s.phaserUrl.empty())
                source += "    if (canvas) {\n        const renderer = new three.WebGLRenderer({ canvas, antialias: true });\n        renderer.setSize(1280, 720, false);\n        renderer.setClearColor(0x000000);\n        renderer.render(new three.Scene(), new three.PerspectiveCamera());\n    }\n";
            else source += "    console.info(\"Three.js revision:\", three.REVISION);\n";
            source += "});\n";
        }
        Write(root / L"src" / (s.typescript ? L"main.ts" : L"main.js"), source);
        if (s.typescript) {
            fs::create_directory(root / L"dist");
            Write(root / L"dist" / L"main.js", source);
            Write(root / L"src" / L"pineapple.d.ts",
                "interface Window {\n  Pineapple: {\n    loadWasm(url: string, imports?: WebAssembly.Imports): Promise<WebAssembly.Exports>;\n    library: Promise<unknown>;\n  };\n}\n");
            std::string package = "{\n  \"private\": true,\n  \"scripts\": { \"build\": \"tsc\", \"watch\": \"tsc --watch\" },\n  \"devDependencies\": {\n    \"typescript\": \"^5.8.3\"";
            if (!s.threeUrl.empty())
                package += ",\n    \"three\": \"0.182.0\",\n    \"@types/three\": \"^0.182.0\"";
            if (!s.phaserUrl.empty()) {
                package += ",\n    \"phaser\": \"3.90.0\"";
                Write(root / L"src" / L"phaser.d.ts", "/// <reference types=\"phaser\" />\n");
            }
            package += "\n  }\n}\n";
            Write(root / L"package.json", package);
            Write(root / L"tsconfig.json", "{\n  \"compilerOptions\": {\n    \"target\": \"ES2020\", \"module\": \"ES2020\", \"moduleResolution\": \"node\", \"strict\": true,\n    \"allowJs\": true, \"skipLibCheck\": true, \"rootDir\": \"src\", \"outDir\": \"dist\"\n  }, \"include\": [\"src/**/*\"]\n}\n");
        }
        }
        std::ostringstream meta;
        meta << "PINEAPPLE 4\n" << std::quoted(Utf8(s.name)) << '\n'
             << s.html5 << ' ' << s.typescript << '\n'
             << std::quoted(Utf8(s.threeUrl)) << '\n' << std::quoted(Utf8(s.phaserUrl)) << '\n'
             << std::quoted(Utf8(s.customUrl)) << ' ' << s.customType << '\n'
             << s.runtime << ' ' << s.framework << ' ' << s.webgpu << '\n'
             << std::quoted(markup) << ' ' << std::quoted(s.language) << '\n';
        projectFile = root / (s.name + L".pineapple");
        Write(projectFile, meta.str());
        return {};
    } catch (const std::exception&) {
        return L"Не удалось создать проект. Проверьте имя и права на папку. Частично созданные файлы могли остаться.";
    }
}

std::wstring LoadProject(const fs::path& path, ProjectSettings& settings)
{
    try {
        std::ifstream file(path, std::ios::binary);
        std::string header, name, three, phaser, custom;
        int html5, typescript, customType = 0, runtime = 0, framework = 0, webgpu = 0;
        std::getline(file, header);
        if ((header != "PINEAPPLE 1" && header != "PINEAPPLE 2" && header != "PINEAPPLE 3" && header != "PINEAPPLE 4") ||
            !(file >> std::quoted(name) >> html5 >> typescript >> std::quoted(three) >> std::quoted(phaser)) ||
            (html5 != 0 && html5 != 1) || (typescript != 0 && typescript != 1))
            return L"Неверный или неподдерживаемый файл проекта.";
        if (header != "PINEAPPLE 1" &&
            (!(file >> std::quoted(custom) >> customType) || customType < 0 || customType > 2))
            return L"Некорректные настройки библиотеки.";
        if ((header == "PINEAPPLE 3" || header == "PINEAPPLE 4") &&
            (!(file >> runtime >> framework >> webgpu) || runtime < 0 || runtime > 3 ||
             framework < 0 || framework > 2 || webgpu < 0 || webgpu > 1))
            return L"Некорректные настройки веб-стека.";
        ProjectSettings loaded{Wide(name), html5 != 0, typescript != 0, Wide(three), Wide(phaser), Wide(custom), customType,
                               runtime, framework, webgpu != 0};
        if(header=="PINEAPPLE 4" && !(file >> std::quoted(loaded.markup) >> std::quoted(loaded.language)))
            return L"Некорректные настройки языка или разметки.";
        if (!ValidUrl(loaded.threeUrl) || !ValidUrl(loaded.phaserUrl) || !ValidUrl(loaded.customUrl))
            return L"Некорректный адрес CDN в проекте.";
        if (!fs::is_regular_file(path.parent_path() / MarkupFile(loaded)) &&
            !(loaded.framework == 2 && fs::is_regular_file(path.parent_path() / L"app" /
               (loaded.typescript ? L"page.tsx" : L"page.jsx"))))
            return L"Рядом с файлом проекта отсутствует index.html.";
        settings = std::move(loaded);
        return {};
    } catch (const std::exception&) {
        return L"Не удалось прочитать проект.";
    }
}
