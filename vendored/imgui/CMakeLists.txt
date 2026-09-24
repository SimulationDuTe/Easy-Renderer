# Dear ImGui 最小构建：只编核心 + SDL3 / SDLRenderer3 后端。
# 供上级 EasyRenderer 的 add_subdirectory(vendored/imgui EXCLUDE_FROM_ALL) 使用。
cmake_minimum_required(VERSION 3.10)
project(imgui CXX)

add_library(imgui STATIC
    imgui.cpp
    imgui_draw.cpp
    imgui_tables.cpp
    imgui_widgets.cpp
    backends/imgui_impl_sdl3.cpp
    backends/imgui_impl_sdlrenderer3.cpp
)

target_include_directories(imgui PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/backends
)

# 后端要 include <SDL3/SDL.h>；如果父项目已经定义了 SDL3::SDL3 目标就链上
if(TARGET SDL3::SDL3)
    target_link_libraries(imgui PUBLIC SDL3::SDL3)
endif()
