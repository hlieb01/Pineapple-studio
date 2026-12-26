#include "kit.h"
#include "textio.h"
#ifndef _WIN32
#include "kit_data.h"
#include "ui_data.h"
#endif
bool WriteGameKit(const std::filesystem::path& root) {
#ifdef _WIN32
    HRSRC resource=FindResourceW(nullptr,MAKEINTRESOURCEW(201),RT_RCDATA);
    if(!resource) return false;
    HGLOBAL loaded=LoadResource(nullptr,resource);
    const char* bytes=(const char*)LockResource(loaded);
    DWORD size=SizeofResource(nullptr,resource);
    if(!bytes || !size) return false;
    if (!WriteText(root/L"src"/L"pineapple-kit.js",std::string(bytes,size))) return false;
    HRSRC ui=FindResourceW(nullptr,MAKEINTRESOURCEW(202),RT_RCDATA);
    if(!ui) return false;
    const char* uiBytes=(const char*)LockResource(LoadResource(nullptr,ui));
    DWORD uiSize=SizeofResource(nullptr,ui);
    if(!uiBytes || !uiSize || !WriteText(root/L"src"/L"pineapple-ui.js",std::string(uiBytes,uiSize))) return false;
#else
    if (!WriteText(root/L"src"/L"pineapple-kit.js",PineappleKitData)) return false;
    if (!WriteText(root/L"src"/L"pineapple-ui.js",PineappleUiData)) return false;
#endif
    return WriteText(root/L"PINEAPPLE_API.md",R"DOC(# Pineapple game API

The module src/pineapple-kit.js contains 254 exported functions.
Use an HTTP development server to load ES modules.

From src/main.ts or src/main.js:

    import { vec2, v2Add, clamp, createClock, tickClock } from "./pineapple-kit.js";
    const p = v2Add(vec2(1, 2), vec2(3, 4));
    const speed = clamp(12, 0, 10);

From a classic script, use dynamic import:

    import("./pineapple-kit.js").then(kit => console.log(kit.vec2(1, 2)));

React files inside src can use the same relative import. Next app/page files
can import from ../src/pineapple-kit.js.

## Groups

- Scalar math, interpolation, angles and curves
- 2D and 3D vectors
- Rectangles, circles, polygons and bounds
- Collision queries and closest points
- RGB, HSV, hex and linear color conversion
- Easing functions and seeded random numbers
- Array and collection utilities
- Canvas 2D drawing and camera coordinates
- Frame clocks, timers and fixed-step updates
- Signals and entity/component storage
- Keyboard and pointer input with disposal
- Kinematics, steering and asset loading

Read the exported functions in src/pineapple-kit.js for argument conventions.
Call endInputFrame after processing input and disposeInput when removing it.
)DOC");
}
