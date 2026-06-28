# AGENTS.md

面向 AI 助手与开发者的项目说明。最终用户使用说明见 [README.md](README.md)。

## 项目定位

Windows 后台自动截屏工具：定时截屏、无界面运行、可配置开机启动、自动清理过期截图。单文件 C++ 实现，编译为独立 `AutoScreenShot.exe`。

## 目录结构

```
AutoScreenShot/
├── AutoScreenShot.cpp   # 全部业务逻辑（单文件）
├── build.ps1            # Cygwin g++ 编译脚本
├── config.ini           # 运行时配置（与 exe 同目录）
├── README.md            # 用户使用说明
└── AGENTS.md            # 本文档
```

运行时生成（相对 exe 或配置路径）：

- `AutoScreenShot.exe` — 编译产物
- `debug.log` / `startup_test.txt` — 启动调试日志（exe 工作目录）
- `{SavePath}/screenshot_*.bmp` — 截图
- `{SavePath}/screenshot.log` — 运行日志

## 技术栈

| 项 | 选择 |
|---|---|
| 语言 | C++17 |
| 平台 | Windows 10/11，Win32 API |
| 编译器 | Cygwin `g++` |
| 链接库 | shell32, user32, gdi32, ole32, uuid |
| 入口 | `WinMain`，`-mwindows`（无控制台） |

## 架构概览

```
WinMain
  ├─ InitDpiAwareness()
  ├─ 单实例 Mutex ("AutoScreenShot_SingleInstance")
  ├─ LoadConfig() → 解析 config.ini
  ├─ 相对 SavePath 基于 exe 目录展开
  ├─ SHCreateDirectoryEx 创建保存目录
  ├─ 注册隐藏窗口类 + CreateWindow (SW_HIDE)
  ├─ ApplyAutoStartSetting() → 注册表 Run 项
  ├─ CleanupOldScreenshots()
  ├─ StartScreenshot() → 立即截屏 + SetTimer
  └─ 消息循环 (GetMessage)
```

### 核心模块

| 模块 | 实现要点 |
|---|---|
| 截屏 | `TakeScreenshot()`：虚拟屏幕 `BitBlt` + `CAPTUREBLT`，失败时 `PrintWindow`；保存 24-bit BMP |
| 定时 | `SetTimer(hWnd, timerId, intervalSeconds * 1000)`；`WM_TIMER` 触发截屏 |
| 清理 | `CleanupOldScreenshots()`：`FindFirstFile("screenshot_*.bmp")`，按 `ftLastWriteTime` 删除；启动时一次 + 每 24h 定时器 |
| 开机启动 | `HKCU\SOFTWARE\Microsoft\Windows\CurrentVersion\Run`，键名 `AutoScreenShot`，值为 exe 全路径 |
| 配置 | 手写 INI 解析（`key=value`，`#` 注释）；`UnescapePath()` 处理 `\\` |
| 日志 | `LogMessage()` 追加到 `{SavePath}\screenshot.log` |
| 单实例 | 已存在则静默退出（return 0） |

### 全局状态

```cpp
intervalSeconds      // 默认 30
autoStartEnabled     // 默认 true
cleanupRetentionDays // 默认 90；0 = 禁用清理
savePath / logPath / configPath
timerId = 1, cleanupTimerId = 2
```

## 配置项（config.ini）

| 键 | 类型 | 默认 | 说明 |
|---|---|---|---|
| `SavePath` | 路径 | `Documents\AutoScreenShot` | 支持相对路径（相对 exe 目录）与绝对路径 |
| `IntervalSeconds` | int | `30` | 截屏间隔（秒），最小 1 |
| `AutoStart` | `1`/`0` | `1` | 启动时写入/移除注册表 Run 项 |
| `CleanupRetentionDays` | int | `90` | 保留天数；`0` 关闭自动清理 |

首次无配置文件时，`LoadConfig` 失败会调用 `SaveConfig()` 写入默认值。

## 编译

```powershell
.\build.ps1
```

等价命令：

```powershell
g++ -std=c++17 -O2 -mwindows AutoScreenShot.cpp -o AutoScreenShot.exe -lshell32 -luser32 -lgdi32 -lole32 -luuid
```

要求：Cygwin g++ 在 PATH 中。

## 开发约定

1. **保持单文件结构** — 除非功能明显膨胀，否则不拆模块文件。
2. **最小改动** — 匹配现有风格：中文日志消息、简单 try/catch、无过度抽象。
3. **无 UI** — 程序完全隐藏；不要引入托盘、设置窗口，除非明确要求。
4. **配置驱动** — 新行为优先加 `config.ini` 键并在 `LoadConfig`/`SaveConfig` 中处理。
5. **路径** — 相对路径必须基于 exe 目录解析（见 `WinMain` 中 `exeDir` 逻辑）。
6. **截图命名** — 保持 `screenshot_yyyyMMdd_HHmmss.bmp`，清理逻辑依赖此前缀。
7. **权限** — 普通用户权限即可；开机启动写 HKCU，不需管理员。

## 常见修改入口

| 需求 | 位置 |
|---|---|
| 截屏逻辑/格式 | `TakeScreenshot()`, `SaveBitmapToFile()` |
| 间隔与定时 | `StartScreenshot()`, `LoadConfig()` |
| 开机启动 | `SetAutoStart()`, `RemoveAutoStart()`, `ApplyAutoStartSetting()` |
| 旧文件清理 | `CleanupOldScreenshots()` |
| 新配置项 | `LoadConfig()`, `SaveConfig()`, `config.ini` |
| DPI/多显示器 | `InitDpiAwareness()`, `TakeScreenshot()` 中 virtual screen metrics |

## 已知事实与过时信息

- **无系统托盘** — 旧文档曾描述托盘菜单，当前代码未实现；仅隐藏窗口 + 任务管理器可见。
- **无 config.ps1 / test.ps1** — 配置直接编辑 `config.ini`。
- **调试文件** — `debug.log`、`startup_test.txt` 写于进程当前工作目录，生产环境可考虑移除或改为可选。
- **StopScreenshot()** — 已实现但无外部调用入口（无 UI/命令行参数）。

## 安全与隐私

- 截图仅存本地，无上传逻辑。
- 注册表仅写当前用户 Run 项。
- 内网/企业环境：勿添加公网传输、内网穿透等功能。


