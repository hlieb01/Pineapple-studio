include(FetchContent)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/runtime/pineapple-kit.js" PINEAPPLE_KIT_SOURCE)
configure_file(src/runtime/kit_data.h.in generated/kit_data.h @ONLY)

set(PINEAPPLE_COMMON src/project.cpp src/webstack.cpp src/kit.cpp src/scene.cpp
    src/platform/linux/paint.cpp src/gpu_preview.cpp)

if(NOT PINEAPPLE_IMGUI)
    message(FATAL_ERROR "The Unix Studio requires PINEAPPLE_IMGUI=ON")
endif()
if(APPLE)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
        set(WGPU_ARCH aarch64)
        set(WGPU_HASH a5797a37b1adf720bcd5dcffb291edbbd5b7b14be0a3874c28e6393a655a7a3e)
    else()
        set(WGPU_ARCH x86_64)
        set(WGPU_HASH 8e2f7378548ddd0e2cf21e7d864dda46e953f0af724855a33778b85ead206d41)
    endif()
    set(WGPU_PLATFORM macos)
else()
    if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
        message(FATAL_ERROR "Linux Studio currently targets x86_64")
    endif()
    set(WGPU_PLATFORM linux)
    set(WGPU_ARCH x86_64)
    set(WGPU_HASH 95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a)
endif()
FetchContent_Declare(wgpu_native
    URL "https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.1.1/wgpu-${WGPU_PLATFORM}-${WGPU_ARCH}-release.zip"
    URL_HASH "SHA256=${WGPU_HASH}" DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(wgpu_native)
FetchContent_Declare(dear_imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.92.9b GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(dear_imgui)
if(APPLE)
    # The WebGPU backend includes Cocoa helpers written in Objective-C++.
    enable_language(OBJCXX)
    set_source_files_properties("${dear_imgui_SOURCE_DIR}/backends/imgui_impl_wgpu.cpp" PROPERTIES LANGUAGE OBJCXX)
endif()
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(sdl3 GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.2.28 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(sdl3)

if(APPLE)
    set(WGPU_LIBRARY "${wgpu_native_SOURCE_DIR}/lib/libwgpu_native.dylib")
else()
    set(WGPU_LIBRARY "${wgpu_native_SOURCE_DIR}/lib/libwgpu_native.so")
endif()
add_library(pineapple_webgpu SHARED IMPORTED)
set_target_properties(pineapple_webgpu PROPERTIES IMPORTED_LOCATION "${WGPU_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${wgpu_native_SOURCE_DIR}/include")
if(NOT APPLE)
    # The Linux release has no SONAME. Link by name so the packaged library is relocatable.
    set_target_properties(pineapple_webgpu PROPERTIES IMPORTED_NO_SONAME TRUE)
endif()
add_library(pineapple_imgui STATIC
    ${dear_imgui_SOURCE_DIR}/imgui.cpp ${dear_imgui_SOURCE_DIR}/imgui_draw.cpp
    ${dear_imgui_SOURCE_DIR}/imgui_tables.cpp ${dear_imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${dear_imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${dear_imgui_SOURCE_DIR}/backends/imgui_impl_wgpu.cpp)
target_include_directories(pineapple_imgui PUBLIC ${dear_imgui_SOURCE_DIR} ${dear_imgui_SOURCE_DIR}/backends)
target_compile_definitions(pineapple_imgui PUBLIC IMGUI_IMPL_WEBGPU_BACKEND_DAWN)
target_link_libraries(pineapple_imgui PUBLIC pineapple_webgpu SDL3::SDL3-static)
add_executable(Pineapple1x src/editor/ui/sdl_studio.cpp src/editor/sdl_webgpu.cpp src/editor/sdl_layout_window.cpp ${PINEAPPLE_COMMON})
target_compile_features(Pineapple1x PRIVATE cxx_std_17)
target_include_directories(Pineapple1x PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(Pineapple1x PRIVATE pineapple_imgui)
if(APPLE)
    set_target_properties(Pineapple1x PROPERTIES MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "Pineapple Studio" MACOSX_BUNDLE_GUI_IDENTIFIER "org.pineapple.studio"
        BUILD_RPATH "@executable_path/../Frameworks" INSTALL_RPATH "@executable_path/../Frameworks")
    target_link_libraries(Pineapple1x PRIVATE "-framework Cocoa" "-framework Metal" "-framework QuartzCore")
    add_custom_command(TARGET Pineapple1x POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:Pineapple1x>/Frameworks" "$<TARGET_BUNDLE_CONTENT_DIR:Pineapple1x>/Resources"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${WGPU_LIBRARY}" "$<TARGET_BUNDLE_CONTENT_DIR:Pineapple1x>/Frameworks"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/src/editor/ui/avatar.bmp" "$<TARGET_BUNDLE_CONTENT_DIR:Pineapple1x>/Resources")
else()
    set_target_properties(Pineapple1x PROPERTIES BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
    add_custom_command(TARGET Pineapple1x POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${WGPU_LIBRARY}" "$<TARGET_FILE_DIR:Pineapple1x>")
    add_custom_command(TARGET Pineapple1x POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/src/editor/ui/avatar.bmp" "$<TARGET_FILE_DIR:Pineapple1x>")
endif()
