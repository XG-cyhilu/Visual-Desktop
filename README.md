# Visual Desktop

XG STUDIO 的 Windows 桌面层替代品：把 Android 平板式的桌面形态（横向分页主屏 + 应用抽屉 + 底部 dock）
搬到 Windows 上，**寄生 explorer 的壁纸层（WorkerW）**，不替换 shell。

设计决策见 `D:\dev\docs\Visual-Desktop\决策记录.md`。

## 当前状态

一期（桌面层）已跑通：

- 挂载 WorkerW、隐藏原生图标列表、退出时恢复；
- explorer 重启后自动重建窗口并重新挂载；
- 壁纸取 `IDesktopWallpaper`（每屏路径）→ `SPI_GETDESKWALLPAPER` → 截屏 → 纯色，四级降级；
- MD3 主题：壁纸提取 seed → OKLCH 色阶 → 色彩角色，支持自动 / 自定义二选一；
- 横向分页：空白处拖拽跟手 + 甩动翻页 + 吸附；
- dock：磨砂玻璃底（裁剪壁纸对应区域模糊）+ 页指示器。

还没做的：应用抽屉、收件箱、小组件、任务栏、开始菜单。

## 构建

要求 Visual Studio 2022（MSVC 19.4x）+ CMake 3.20+。不需要 vcpkg。

依赖：

- `third_party/xgui` —— `XGStudio-cpp-UI-Pro` 的 vendored fork，本仓库内，可直接改；
- `XGStudio-cpp-Core` —— 优先用同级目录 `../cpploclib`，找不到再从 GitHub 拉。

```powershell
cmake -S . -B .build -G "Visual Studio 17 2022" -A x64
cmake --build .build --config Release
```

产物在 `.build/bin/`。

## 运行

| 命令 | 作用 |
| --- | --- |
| `visualdesktop.exe` | 正常启动，接管桌面层 |
| `visualdesktop.exe --oneshot 5` | 跑 5 秒自动退出（真机验证用） |
| `visualdesktop.exe --probe` | 只打印 Progman / WorkerW / DefView 结构，不动桌面 |
| `visualdesktop.exe --restore` | 把原生桌面图标恢复出来（不改注册表） |

出问题时的退路：先 `--restore`，再按 `Ctrl+Shift+Esc` 结束 `visualdesktop.exe`。

## 离屏自检

不做可见窗口验证，视觉确认全部走离屏渲染：

```powershell
.build\bin\vd_check.exe --size 1920x1080 --out output\desktop-light.png
.build\bin\vd_check.exe --size 1920x1080 --dark --out output\desktop-dark.png
```

## 目录

```
include/vd/      公开头文件（Paths / Log / Wallpaper / Md3Theme / DesktopView / DesktopHost / App）
src/             实现
third_party/     xgui（vendored fork）
resources/       manifest + VERSIONINFO
tests/           vd_check 离屏自检
output/          渲染产物（不入库）
```

## 已知问题

1. 桌面装了 Fences 类分组软件时，`SysListView32` 的隐藏不影响它的分组窗口，会出现两套图标并存。
2. dock 与原生任务栏视觉重叠（一期不做任务栏，符合分期约定）。
3. explorer 被杀期间的重建会连续失败几次，日志里成对出现"找不到 Progman / 渲染器初始化失败"。
