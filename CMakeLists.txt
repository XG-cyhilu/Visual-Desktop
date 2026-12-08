# Copyright 2026 XGstudio
# SPDX-License-Identifier: Apache-2.0
#
# XG STUDIO Visual Desktop —— Windows 桌面层替代品
#
# 依赖：
#   third_party/xgui         XGStudio-cpp-UI-Pro 的 vendored fork（本仓库内，可改）
#   XGStudio-cpp-Core        XGstudio 公共组件（XGLOG / XGCFG / XGFS / XGSHELL / XGCRASH / XGTHREAD）
#                            优先用本地同级目录 ../cpploclib，找不到再从 GitHub 拉。
#
# 构建：
#   cmake -S . -B .build -G Ninja -DCMAKE_BUILD_TYPE=Release
#   cmake --build .build

cmake_minimum_required(VERSION 3.20)
project(VisualDesktop VERSION 26.1.1.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (NOT MSVC)
    message(FATAL_ERROR "Visual Desktop 只在 MSVC 工具链上构建（Direct2D / DirectComposition）。")
endif()

option(VD_BUILD_CHECK_TOOLS "构建离屏自检工具（vd_check）" ON)
option(VD_STATIC_RUNTIME "静态链接 MSVC 运行时（/MT）" OFF)

# ---------------------------------------------------------------------------
# XGStudio-cpp-Core
# ---------------------------------------------------------------------------
set(VD_CORE_SOURCE_DIR "" CACHE PATH "XGStudio-cpp-Core 源码目录；留空则自动探测 ../cpploclib")

if (NOT VD_CORE_SOURCE_DIR)
    set(_cand "${CMAKE_CURRENT_SOURCE_DIR}/../cpploclib")
    if (EXISTS "${_cand}/CMakeLists.txt")
        set(VD_CORE_SOURCE_DIR "${_cand}")
    endif()
endif()

# 只建桌面层要用的模块：日志 / 配置 / 文件 / 壳集成 / 崩溃转储 / 线程。
# NET 需要 libcurl（vcpkg），PROC/CRYPTO/PATCH/WATCH 本工程用不上，一律关掉。
set(CPPLOCLIB_BUILD_LOG    ON  CACHE BOOL "" FORCE)
set(CPPLOCLIB_BUILD_CFG    ON  CACHE BOOL "" FORCE)
set(CPPLOCLIB_BUILD_FS     ON  CACHE BOOL "" FORCE)
set(CPPLOCLIB_BUILD_SHELL  ON  CACHE BOOL "" FORCE)
set(CPPLOCLIB_BUILD_CRASH  ON  CACHE BOOL "" FORCE)
set(CPPLOCLIB_BUILD_THREAD ON  CACHE BOOL "" FORCE)
set(CPPLOCLIB_BUILD_CORE   ON  CACHE BOOL "" FORCE)
set(CPPLOCLIB_BUILD_PROC   OFF CACHE BOOL "" FORCE)
set(CPPLOCLIB_BUILD_CRYPTO OFF CACHE BOOL "" FORCE)
set(CPPLOCLIB_BUILD_PATCH  OFF CACHE BOOL "" FORCE)
set(CPPLOCLIB_BUILD_WATCH  OFF CACHE BOOL "" FORCE)
set(CPPLOCLIB_BUILD_NET    OFF CACHE BOOL "" FORCE)
set(CPPLOCLIB_BUILD_SECURE OFF CACHE BOOL "" FORCE)
set(CPPLOCLIB_BUILD_DEMOS  OFF CACHE BOOL "" FORCE)
set(CPPLOCLIB_BUILD_TESTS  OFF CACHE BOOL "" FORCE)

if (EXISTS "${VD_CORE_SOURCE_DIR}/CMakeLists.txt")
    message(STATUS "XGStudio-cpp-Core: ${VD_CORE_SOURCE_DIR}")
    add_subdirectory("${VD_CORE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/_core" EXCLUDE_FROM_ALL)
else()
    message(STATUS "XGStudio-cpp-Core: 本地未找到，从 GitHub 拉取")
    include(FetchContent)
    FetchContent_Declare(xgcore
        GIT_REPOSITORY https://gh-proxy.com/https://github.com/XG-cyhilu/XGStudio-cpp-Core.git
        GIT_TAG        main
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(xgcore)
endif()

# ---------------------------------------------------------------------------
# xgui（vendored fork）
# ---------------------------------------------------------------------------
set(XGUI_STATIC_RUNTIME ${VD_STATIC_RUNTIME} CACHE BOOL "" FORCE)
add_subdirectory(third_party/xgui)

# ---------------------------------------------------------------------------
# 公共编译选项
# ---------------------------------------------------------------------------
add_library(vd_common INTERFACE)
target_compile_definitions(vd_common INTERFACE
    UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
    # Windows 10 1709 起才有 PerMonitorV2 的部分 API，锁到 Win10 目标
    _WIN32_WINNT=0x0A00 WINVER=0x0A00)
target_compile_options(vd_common INTERFACE /utf-8 /W3 /permissive- /Zc:__cplusplus)
if (VD_STATIC_RUNTIME)
    target_compile_options(vd_common INTERFACE /MT)
endif()

# ---------------------------------------------------------------------------
# visualdesktop.exe
# ---------------------------------------------------------------------------
set(VD_SOURCES
    src/main.cpp
    src/App.cpp
    src/Paths.cpp
    src/Log.cpp
    src/Wallpaper.cpp
    src/Md3Theme.cpp
    src/DesktopHost.cpp
    src/DesktopView.cpp
    src/ShellIcons.cpp
    src/AppCatalog.cpp
    src/Settings.cpp
    src/SettingsWindow.cpp
    src/Shortcuts.cpp
    src/Tray.cpp
    src/Process.cpp)

add_executable(visualdesktop WIN32 ${VD_SOURCES})
target_include_directories(visualdesktop PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(visualdesktop PRIVATE
    vd_common
    XGUI::xgui
    XGUI::fluent2
    XGLOG::xglog
    XGCFG::xgcfg
    XGFS::xgfs
    XGSHELL::xgshell
    XGCRASH::xgcrash
    XGTHREAD::xgthread)
target_link_libraries(visualdesktop PRIVATE
    shell32 shlwapi ole32 oleaut32 uuid user32 gdi32 advapi32
    d2d1 dwrite windowscodecs propsys dwmapi)

if (VD_STATIC_RUNTIME)
    set_target_properties(visualdesktop PROPERTIES
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# 版本资源
set(VD_RC "${CMAKE_CURRENT_SOURCE_DIR}/resources/visualdesktop.rc")
if (EXISTS "${VD_RC}")
    target_sources(visualdesktop PRIVATE "${VD_RC}")
    target_include_directories(visualdesktop PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/resources")
    # 清单已经从 .rc 嵌进资源里了，链接器不要再生成一份
    target_link_options(visualdesktop PRIVATE /MANIFEST:NO)
endif()

# 输出统一放 bin/
set_target_properties(visualdesktop PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY         "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG   "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin")

# ---------------------------------------------------------------------------
# 离屏自检工具
# ---------------------------------------------------------------------------
if (VD_BUILD_CHECK_TOOLS)
    add_executable(vd_check tests/check_main.cpp src/Paths.cpp src/Log.cpp
                              src/Wallpaper.cpp src/Md3Theme.cpp src/DesktopView.cpp
                              src/ShellIcons.cpp src/AppCatalog.cpp src/Settings.cpp src/Process.cpp)
    target_include_directories(vd_check PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(vd_check PRIVATE
        vd_common XGUI::xgui XGUI::fluent2
        XGLOG::xglog XGCFG::xgcfg XGFS::xgfs XGSHELL::xgshell
        XGTHREAD::xgthread
        shell32 shlwapi ole32 uuid user32 gdi32 advapi32
        d2d1 dwrite windowscodecs propsys dwmapi)
    set_target_properties(vd_check PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY         "${CMAKE_BINARY_DIR}/bin"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG   "${CMAKE_BINARY_DIR}/bin"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin")
endif()
