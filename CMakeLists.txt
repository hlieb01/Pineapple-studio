cmake_minimum_required(VERSION 3.24)
project(Pineapple1x VERSION 0.3.0 LANGUAGES C CXX)

option(PINEAPPLE_IMGUI "Build the Dear ImGui Studio panel" ON)

if(WIN32)
enable_language(RC)
add_executable(Pineapple1x WIN32 src/main.cpp src/editor/ui/launcher.cpp src/project.cpp src/editor/ui/launcher.rc
    src/editor/ui/native_editor.cpp src/scene.cpp src/paint.cpp src/gpu_preview.cpp src/webstack.cpp src/kit.cpp src/runtime/kit.rc
    src/editor/ui/branding.rc)
target_include_directories(Pineapple1x PRIVATE src)
target_compile_features(Pineapple1x PRIVATE cxx_std_17)
target_compile_definitions(Pineapple1x PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(Pineapple1x PRIVATE user32 gdi32 shell32 ole32 uuid comdlg32)
target_compile_options(Pineapple1x PRIVATE $<$<AND:$<CXX_COMPILER_ID:MSVC>,$<COMPILE_LANGUAGE:CXX>>:/utf-8>)

if(PINEAPPLE_IMGUI)
    include(FetchContent)
    FetchContent_Declare(dear_imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG v1.92.9b
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(dear_imgui)
    if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "Native WebGPU Studio currently requires 64-bit Windows")
    endif()
    FetchContent_Declare(wgpu_native
        URL https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.1.1/wgpu-windows-x86_64-msvc-release.zip
        URL_HASH SHA256=7e67d7445c42aeb85e30f88930fd8d7d83ee769e3390aeb1ada75ebf3cf78132
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(wgpu_native)
    add_library(pineapple_webgpu SHARED IMPORTED)
    set_target_properties(pineapple_webgpu PROPERTIES
        IMPORTED_IMPLIB "${wgpu_native_SOURCE_DIR}/lib/wgpu_native.dll.lib"
        IMPORTED_LOCATION "${wgpu_native_SOURCE_DIR}/lib/wgpu_native.dll"
        INTERFACE_INCLUDE_DIRECTORIES "${wgpu_native_SOURCE_DIR}/include")
    add_library(pineapple_imgui STATIC
        ${dear_imgui_SOURCE_DIR}/imgui.cpp
        ${dear_imgui_SOURCE_DIR}/imgui_draw.cpp
        ${dear_imgui_SOURCE_DIR}/imgui_tables.cpp
        ${dear_imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${dear_imgui_SOURCE_DIR}/imgui_demo.cpp
        ${dear_imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
        ${dear_imgui_SOURCE_DIR}/backends/imgui_impl_wgpu.cpp)
    target_include_directories(pineapple_imgui PUBLIC
        ${dear_imgui_SOURCE_DIR} ${dear_imgui_SOURCE_DIR}/backends)
    # wgpu-native 29 uses the modern C API names handled by ImGui's Dawn mode.
    target_compile_definitions(pineapple_imgui PUBLIC IMGUI_IMPL_WEBGPU_BACKEND_DAWN)
    target_compile_definitions(pineapple_imgui PRIVATE UNICODE _UNICODE NOMINMAX)
    target_link_libraries(pineapple_imgui PUBLIC pineapple_webgpu dwmapi windowscodecs)
    target_sources(Pineapple1x PRIVATE src/editor/ui/imgui_studio.cpp src/editor/webgpu_renderer.cpp)
    target_include_directories(Pineapple1x PRIVATE src src/editor src/editor/ui)
    target_compile_definitions(Pineapple1x PRIVATE PINEAPPLE_WITH_IMGUI=1)
    target_link_libraries(Pineapple1x PRIVATE pineapple_imgui)
    add_custom_command(TARGET Pineapple1x POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:pineapple_webgpu> $<TARGET_FILE_DIR:Pineapple1x>)
endif()

elseif(UNIX)
    include(cmake/UnixStudio.cmake)
else()
    message(FATAL_ERROR "Supported platforms are Windows, Linux and macOS")
endif()

add_library(pineapple_miniz STATIC third_party/miniz/miniz.c third_party/miniz/miniz_tdef.c
    third_party/miniz/miniz_tinfl.c third_party/miniz/miniz_zip.c)
target_include_directories(pineapple_miniz PUBLIC third_party/miniz)
add_library(pineapple_tools STATIC src/data/json5.cpp src/packages/pal.cpp src/tools/dependencies.cpp src/textures/image.cpp
    src/tools/languages.cpp src/tools/commands.cpp src/shaders/graph.cpp)
target_include_directories(pineapple_tools PUBLIC src)
target_include_directories(pineapple_tools PRIVATE third_party/stb)
target_compile_features(pineapple_tools PUBLIC cxx_std_17)
target_link_libraries(pineapple_tools PUBLIC pineapple_miniz)
if(MSVC)
    target_compile_options(pineapple_tools PRIVATE /utf-8)
endif()
target_link_libraries(Pineapple1x PRIVATE pineapple_tools)
if(UNIX OR PINEAPPLE_IMGUI)
    target_sources(Pineapple1x PRIVATE src/editor/ui/studio_tools.cpp src/editor/ui/texture_tools.cpp)
endif()

foreach(tool PineappleCLI PineappleDebugConsole)
    add_executable(${tool} src/cli/main.cpp src/project.cpp src/webstack.cpp src/kit.cpp)
    target_link_libraries(${tool} PRIVATE pineapple_tools)
    target_compile_features(${tool} PRIVATE cxx_std_17)
    if(WIN32)
        target_sources(${tool} PRIVATE src/runtime/kit.rc)
        target_link_libraries(${tool} PRIVATE shell32)
        target_compile_definitions(${tool} PRIVATE UNICODE _UNICODE NOMINMAX)
        target_compile_options(${tool} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
    else()
        target_include_directories(${tool} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    endif()
endforeach()
target_compile_definitions(PineappleDebugConsole PRIVATE PINEAPPLE_DEBUG_CONSOLE=1)

include(CTest)
if(BUILD_TESTING)
    add_executable(PineappleProjectTest tests/project_test.cpp src/project.cpp src/webstack.cpp src/kit.cpp
        src/scene.cpp src/gpu_preview.cpp)
    if(WIN32)
        target_sources(PineappleProjectTest PRIVATE src/paint.cpp src/runtime/kit.rc)
        target_link_libraries(PineappleProjectTest PRIVATE user32 gdi32)
    else()
        target_sources(PineappleProjectTest PRIVATE src/platform/linux/paint.cpp)
        target_include_directories(PineappleProjectTest PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    endif()
    target_include_directories(PineappleProjectTest PRIVATE src)
    target_link_libraries(PineappleProjectTest PRIVATE pineapple_tools)
    target_compile_features(PineappleProjectTest PRIVATE cxx_std_17)
    target_compile_definitions(PineappleProjectTest PRIVATE UNICODE _UNICODE NOMINMAX)
    add_test(NAME project_templates COMMAND PineappleProjectTest "${CMAKE_CURRENT_BINARY_DIR}/test-projects")
    add_executable(PineappleToolsTest tests/studio_tools_test.cpp src/project.cpp src/webstack.cpp src/kit.cpp)
    target_link_libraries(PineappleToolsTest PRIVATE pineapple_tools)
    target_compile_features(PineappleToolsTest PRIVATE cxx_std_17)
    if(WIN32)
        target_sources(PineappleToolsTest PRIVATE src/runtime/kit.rc)
        target_compile_definitions(PineappleToolsTest PRIVATE UNICODE _UNICODE NOMINMAX)
    else()
        target_include_directories(PineappleToolsTest PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    endif()
    add_test(NAME studio_tools COMMAND PineappleToolsTest "${CMAKE_CURRENT_BINARY_DIR}/test-tools")
    find_program(PINEAPPLE_NODE node)
    if(PINEAPPLE_NODE)
        add_test(NAME game_api COMMAND "${PINEAPPLE_NODE}" --test "${CMAKE_CURRENT_SOURCE_DIR}/tests/kit.test.mjs")
        add_test(NAME generated_syntax COMMAND "${PINEAPPLE_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/generated.test.mjs" "${CMAKE_CURRENT_BINARY_DIR}/test-projects")
        set_tests_properties(generated_syntax PROPERTIES DEPENDS project_templates)
    endif()
endif()
