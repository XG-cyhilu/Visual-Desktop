# Copyright 2026 XGstudio
# SPDX-License-Identifier: Apache-2.0
#
# xgui —— 从 XGStudio-cpp-UI-Pro 复制进来的库本体（vendored fork）。
#
# 与上游的差别：
#   1. 删掉上游的 demo / gallery / tools 目标，这里只构建库；
#   2. 上游的 CMakeLists 与本文件保持同一份源文件清单，便于日后逐行 diff 同步；
#   3. 本仓库对源码的改动一律在文件头用 "VD-FORK:" 注释标出（git log 可查）。
#
# 上游位置：D:\XGstudio\XGStudio-cpp-UI-Pro
# 上游仓库：https://github.com/XG-cyhilu/XGStudio-cpp-UI-Pro

cmake_minimum_required(VERSION 3.20)
project(xgui VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(XGUI_BUILD_SHARED "Build xgui as a shared library" OFF)
option(XGUI_STATIC_RUNTIME "Link the MSVC runtime statically (/MT)" OFF)

set(XGUI_SOURCES
    src/Gfx.cpp
    src/Paint.cpp
    src/Text.cpp
    src/Shadow.cpp
    src/Elevation.cpp
    src/Easing.cpp
    src/Theme.cpp
    src/Style.cpp
    src/Control.cpp
    src/Panel.cpp
    src/IconSet.cpp
    src/Palette.cpp
    src/Typography.cpp
    src/Bitmap.cpp
    # M3 地基组件
    src/components/Text.cpp
    src/components/Icon.cpp
    src/components/Divider.cpp
    src/components/Badge.cpp
    src/components/Tag.cpp
    src/components/Avatar.cpp
    src/components/Skeleton.cpp
    src/components/Spinner.cpp
    # M4 输入组件
    src/components/Button.cpp
    src/components/Link.cpp
    src/components/Checkbox.cpp
    src/components/Radio.cpp
    src/components/Switch.cpp
    src/components/Slider.cpp
    src/components/Input.cpp
    src/components/Buttons.cpp
    src/components/Fields.cpp
    src/components/Pickers.cpp
    src/components/Nav.cpp
    # 浮层与选择
    src/components/Menu.cpp
    src/components/ComboBox.cpp
    src/components/ToolTip.cpp
    src/components/MessageBar.cpp
    src/components/Dialog.cpp
    src/components/Popover.cpp
    # 命令条、进度、位图壳
    src/components/AppBar.cpp
    src/components/Progress.cpp
    src/components/Image.cpp
    # 滚动容器与虚拟化
    src/components/ScrollView.cpp
    src/components/VirtualList.cpp
    src/components/VirtualStack.cpp
    src/components/StackPanel.cpp
    src/components/Panels.cpp
    src/components/Expander.cpp
    src/components/BreadcrumbBar.cpp
    src/components/SelectorBar.cpp
    src/components/SectionPage.cpp
    # 窗口壳与分页
    src/components/TitleBar.cpp
    src/components/Paging.cpp
    src/components/MenuBar.cpp
    src/components/TabView.cpp
    src/components/CommandBarFlyout.cpp
    # 核心根级
    src/Popup.cpp
    # 材质
    src/Materials/Material.cpp
    src/Materials/Mica/Mica.cpp
    src/Materials/MicaAlt/MicaAlt.cpp
    src/Materials/Acrylic/Acrylic.cpp)

if (XGUI_BUILD_SHARED)
    add_library(xgui SHARED ${XGUI_SOURCES})
    target_compile_definitions(xgui PUBLIC XGUI_DLL)
    target_compile_definitions(xgui PRIVATE XGUI_EXPORTS)
    target_compile_options(xgui PRIVATE /wd4251)
else()
    add_library(xgui STATIC ${XGUI_SOURCES})
endif()

add_library(XGUI::xgui ALIAS xgui)

target_compile_features(xgui PUBLIC cxx_std_17)
target_include_directories(xgui PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

target_compile_definitions(xgui PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(xgui PRIVATE /utf-8 /W3 /permissive-)
if (XGUI_STATIC_RUNTIME)
    target_compile_options(xgui PRIVATE /MT)
endif()

target_link_libraries(xgui PUBLIC d2d1 d3d11 dxgi dxguid dwrite dcomp dwmapi windowscodecs imm32)

# ---- 设计语言预设包：与核心平级，可整包不链接 ----
add_library(xguifluent2 STATIC packs/fluent2/Pack.cpp)
add_library(XGUI::fluent2 ALIAS xguifluent2)
target_link_libraries(xguifluent2 PUBLIC XGUI::xgui)
target_include_directories(xguifluent2 PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_definitions(xguifluent2 PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(xguifluent2 PRIVATE /utf-8 /W3 /permissive-)

set_target_properties(xgui PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON)
