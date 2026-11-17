#----基础声明
cmake_minimum_required(VERSION 3.16)
project(EasyRenderer)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

#----静态运行库：单 exe 的前提
# MSVC 走 /MT，MinGW 走后面的 -static。
# 必须写在所有 target 之前，vendored/SDL 才会用同一份运行库，避免 CRT 混用。
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

#----vendored SDL3
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
add_subdirectory(vendored/SDL EXCLUDE_FROM_ALL)

#----收集源文件
file(GLOB_RECURSE RENDERER_SOURCES CONFIGURE_DEPENDS
	"src/*.cpp"
	"src/*.h"
	"include/*.h"
)

#----可执行文件
add_executable(EasyRenderer ${RENDERER_SOURCES})

#----无控制台窗口
# 切成 Windows 子系统（MSVC 是 /SUBSYSTEM:WINDOWS，MinGW 是 -mwindows）。
# SDL3 的 SDL_main.h 是单头库，已经把 WinMain 内联进 main.cpp 那个编译单元，
# 所以 src/main.cpp 的 main() 不用改名，也不需要 /ENTRY:mainCRTStartup 这类 hack。
set_target_properties(EasyRenderer PROPERTIES WIN32_EXECUTABLE TRUE)

#----链接静态SDL3
target_link_libraries(EasyRenderer PRIVATE SDL3::SDL3)

#----ImGui
set(IMGUI_DIR ${CMAKE_SOURCE_DIR}/vendored/imgui)

target_sources(EasyRenderer PRIVATE
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp
)

target_include_directories(EasyRenderer PRIVATE
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
)

#----Windows 资源：exe 图标
if(WIN32)
    target_sources(EasyRenderer PRIVATE ${CMAKE_SOURCE_DIR}/resources/app.rc)
endif()

#----OpenMP 多线程 + SIMD
if(MSVC)
    # /openmp:experimental 支持 #pragma omp simd，包含 /openmp 的功能
    target_compile_options(EasyRenderer PRIVATE /openmp:experimental)
else()
    target_compile_options(EasyRenderer PRIVATE -fopenmp)
    # 链接期直接给库名，不把 -fopenmp 传给链接器：后者会让 g++ 去读工具链里的
    # libgomp.spec，部分 Windows 环境（安全软件或权限拦截）会报
    # "cannot read spec file ... Permission denied"，而编译期一切正常。
    target_link_libraries(EasyRenderer PRIVATE gomp pthread)
endif()

#----头文件
target_include_directories(EasyRenderer PRIVATE
	include
	vendored/stb_image
)

# 源文件含中文注释，用 UTF-8 保存
if(MSVC)
    target_compile_options(EasyRenderer PRIVATE /utf-8)
endif()

#---单 exe：静态链接全部运行时
if(MINGW)
    # -static 会把 libstdc++ / libgcc / libgomp(OpenMP) / libwinpthread 全部静态链进来，
    # 后面两个显式项只是保险。结果是 exe 不依赖任何 MinGW 运行库 DLL。
    target_link_options(EasyRenderer PRIVATE
        -static
        -static-libgcc
        -static-libstdc++
    )
endif()

# GCC 8 及更早版本 std::filesystem 在单独的库里
if(MINGW AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9.0)
    target_link_libraries(EasyRenderer PRIVATE stdc++fs)
endif()

#----资源内嵌：把 scenes/ 和 resources/ 打进 exe，做到真·单文件
# asset_packer 是构建期宿主工具（控制台程序），不参与 WIN32_EXECUTABLE。
#
# tools/ 目录可能被裁剪（比如只保留渲染器本体）。缺少源文件时跳过资源打包，
# 由 AssetArchive 回退到工作目录里的 scenes/，避免 CMake 在配置阶段直接失败。
set(ASSET_PACKER_SOURCE ${CMAKE_SOURCE_DIR}/tools/asset_packer.cpp)
if(EXISTS ${ASSET_PACKER_SOURCE})
    add_executable(asset_packer ${ASSET_PACKER_SOURCE})
    target_compile_features(asset_packer PRIVATE cxx_std_17)

    # 构建期宿主工具也静态链接：PATH 里同时装了多个 MinGW 时，动态加载的
    # libstdc++-6.dll 可能来自另一个版本，运行打包命令会报 0xC0000139。
    if(MINGW)
        target_link_options(asset_packer PRIVATE -static)
    endif()

    if(MINGW AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9.0)
        target_link_libraries(asset_packer PRIVATE stdc++fs)
    endif()

    set(ASSET_PAK ${CMAKE_BINARY_DIR}/assets.pak)

    # 不打进 exe 的资源目录（按「相对 scenes/ 或 resources/ 的第一级子目录名」匹配）。
    # multipleMesh 是参考项目留下的旧格式资源，app 的 scene1~5 都不加载它；
    # shoes 是网上下载的 130MB 高模，没有场景引用。只保留给论文基准脚本直接读仓库用。
    # 从这里去掉就能把它们重新打包进去。
    set(ASSET_EXCLUDES multipleMesh shoes)

    set(ASSET_EXCLUDE_ARGS "")
    foreach(name IN LISTS ASSET_EXCLUDES)
        list(APPEND ASSET_EXCLUDE_ARGS "--exclude=${name}")
    endforeach()

    file(GLOB_RECURSE ASSET_FILES CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/scenes/*"
        "${CMAKE_SOURCE_DIR}/resources/*"
    )

    # 资源没变就不重打包（asset_packer 内部比较时间戳，会直接跳过）
    add_custom_command(
        OUTPUT ${ASSET_PAK}
        COMMAND asset_packer pack ${ASSET_PAK}
                ${CMAKE_SOURCE_DIR}/scenes
                ${CMAKE_SOURCE_DIR}/resources
                ${ASSET_EXCLUDE_ARGS}
        DEPENDS asset_packer ${ASSET_FILES}
        COMMENT "打包 scenes/ 与 resources/ 为 assets.pak"
        VERBATIM
    )

    # attach 本身幂等：exe 刚重新链接过、或 pak 内容变了才会真正写入载荷，
    # 其余情况只读 32 字节尾标记就跳过，所以放进 ALL 也不会拖慢日常构建。
    add_custom_target(EasyRendererAssets ALL
        COMMAND asset_packer attach $<TARGET_FILE:EasyRenderer> ${ASSET_PAK}
        DEPENDS ${ASSET_PAK}
        COMMENT "把资源载荷附加到 EasyRenderer.exe 末尾"
        VERBATIM
    )

    # 必须等 exe 链接完成才谈得上附加
    add_dependencies(EasyRendererAssets EasyRenderer)
else()
    message(WARNING "tools/asset_packer.cpp 不存在，跳过资源打包：exe 不带内嵌资源，"
                    "运行时需要工作目录里有 scenes/ 与 resources/")
endif()

#----可选的离线工具：不建窗口，直接把一帧渲染成图片
# 默认关闭，不影响正常构建：
#   cmake -S . -B build-tools -DEASYRENDERER_BUILD_TOOLS=ON
#   cmake --build build-tools -j
#   ./build-tools/render_shot.exe scenes/scene1.txt shot.ppm
option(EASYRENDERER_BUILD_TOOLS "构建离线截图工具 render_shot" OFF)
if(EASYRENDERER_BUILD_TOOLS)
    set(RENDER_SHOT_SOURCE ${CMAKE_SOURCE_DIR}/tools/render_shot.cpp)
    if(EXISTS ${RENDER_SHOT_SOURCE})
        add_executable(render_shot
            ${RENDER_SHOT_SOURCE}
            src/OBJLoader.cpp
            src/stb_image.cpp
        )
        target_compile_features(render_shot PRIVATE cxx_std_17)
        target_include_directories(render_shot PRIVATE include vendored/stb_image)
        target_link_libraries(render_shot PRIVATE SDL3::SDL3)

        if(MINGW)
            target_link_options(render_shot PRIVATE -static)
        endif()

        if(MSVC)
            target_compile_options(render_shot PRIVATE /openmp:experimental /utf-8)
        else()
            target_compile_options(render_shot PRIVATE -fopenmp)
            target_link_libraries(render_shot PRIVATE gomp pthread)
        endif()
    else()
        message(WARNING "tools/render_shot.cpp 不存在，跳过 render_shot")
    endif()
endif()
