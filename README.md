# Hex Guess 猜数字游戏

> 《程序设计基础课程设计》项目
>
> 使用 C 语言实现的 Windows 控制台猜数字游戏，包含基础任务、十六进制密码破译、闯关、双人对战、排行榜、成就系统和统一 TUI 界面。

[![Language](https://img.shields.io/badge/language-C99-2f80ed.svg)](https://en.wikipedia.org/wiki/C99)
[![Platform](https://img.shields.io/badge/platform-Windows-0078d4.svg)](https://www.microsoft.com/windows)
[![Repository](https://img.shields.io/badge/GitHub-hex--guess--course--design-181717.svg)](https://github.com/Xk233a/hex-guess-course-design)

## 项目简介

本项目围绕课程设计要求完成一个可交互的猜数字游戏。程序保留学生独立完成的基础代码 `base.c`，并在独立的扩展模块中实现课程要求的扩展功能和自选玩法。

项目采用 Windows 控制台 TUI。主菜单和游戏页面使用统一的深色街机风格，支持窗口自适应、方向键、鼠标点击、数字键、动画、音效和可选背景音乐。通过管道或自动化测试运行时，程序会自动切换到兼容的文本交互模式。

## 课程边界

| 文件或目录 | 内容 | 课程边界 |
|---|---|---|
| [`base.c`](base.c) | 0～9 猜数字、三位不重复十六进制密码、8 次机会与评分 | 学生独立完成的基础任务（1）～（3） |
| [`extension.c`](extension.c) | 主菜单、位置反馈、输入校验、闯关、双人对战等扩展功能 | AI 辅助完成的扩展部分 |
| [`tui_*.c`](.) | 控制台界面、动画、音效和页面布局 | 项目交互扩展 |
| [`build.ps1`](build.ps1) | 编译、资源处理和可选测试 | 工程辅助文件 |
| [`tests/`](tests) | 黑盒集成测试 | 验证程序功能 |
| [`docs/`](docs) | 课程设计和 AI 使用材料 | 提交材料 |

`base.c` 在提交版本中保持原样。扩展入口只通过 `-Dmain=base_original_main` 重命名基础入口，避免与扩展程序的 `main` 冲突，不修改基础源文件。

## 功能总览

| 菜单 | 功能 |
|---:|---|
| 1 | 0～9 经典猜数字，直接调用 `base.c` 基础功能 |
| 2 | 三位十六进制密码破译，可选择简单或困难难度 |
| 3 | 三关闯关模式，支持复活币和累计评分 |
| 4 | 双人对战，支持回合交接和赛后结算 |
| 5 | 查看 TOP 5 排行榜 |
| 6 | 查看十六进制、十进制和二进制对照表 |
| 7 | 查看帮助和完整规则 |
| 8 | 查看个人统计、段位和成就 |
| 9 | 基础版三位十六进制游戏，直接调用 `base.c` |
| 0 | 退出游戏 |

### 游戏机制

- 三位字符组成且字符不重复的十六进制密码。
- 反馈位置和字符都正确、字符正确但位置错误两类结果，并显示每位 `+ / o / -` 标记。
- 简单模式拥有 8 次机会和 2 次提示，困难模式拥有 5 次机会且不提供提示。
- 非法输入不会消耗机会，也不会写入历史记录。
- 支持 `HELP`、`TABLE`、`STATUS`、`HINT`、`RESTART` 和 `MENU` 指令。
- 重复猜测会被识别并按规则扣除机会和分数。
- 历史记录、生命条、排除法笔记、评分、段位、成就、个人档案和排行榜完整保留。
- 双人对战交接阶段隐藏玩家一的正确密码。双方都成功时按得分、使用机会数和用时依次比较，双方都失败时判定为平局。
- 闯关模式连续进行三关，失败后可以使用一枚复活币重试当前关。

## 界面设计

项目使用统一 TUI 框架组织所有页面。

- 深色背景配合青蓝和淡紫色渐变。
- 主菜单根据控制台宽度自动切换双列或单列布局。
- 主菜单支持鼠标点击、方向键、回车和数字键。
- 启动页、主菜单、游戏页、帮助页、排行榜和结算页使用统一的标题、卡片、进度条和装饰图案。
- 启动时提供解码进度动画，游戏中提供输入反馈、状态变化和结算动画。
- 音效来自项目音效资源，课堂背景音乐通过构建参数下载并嵌入本地程序。

## 程序结构

```mermaid
flowchart TD
    A[用户输入] --> B[TUI 页面层]
    B --> C[游戏流程层]
    C --> D[基础模式 base.c]
    C --> E[扩展模式 extension.c]
    C --> F[闯关与双人对战]
    C --> G[评分与成就]
    G --> H[个人档案与排行榜]
    B --> I[音效与动画]
    J[build.ps1] --> K[Windows 可执行文件]
```

主要模块如下。

| 模块 | 作用 |
|---|---|
| `base.c` | 基础课程任务 |
| `extension.c` | 游戏规则、扩展玩法、评分和数据管理 |
| `tui_app.c` | 程序入口、主循环和页面切换 |
| `tui_views.c` | 主菜单和通用视图 |
| `tui_pages.c` | 帮助、排行榜、档案、结算等页面 |
| `tui_arena.c` | 对局页面和历史记录显示 |
| `tui_terminal.c` | Windows 控制台输入、窗口和颜色 |
| `tui_art.c` | 终端像素图案和角色装饰 |
| `tui_sound.c` | 音效和背景音乐控制 |
| `classic_bridge.c` | 基础模式和 TUI 之间的交互桥接 |

## 编译与运行

### 环境要求

- Windows
- MinGW GCC，支持 C99
- Windows 多媒体库
- PowerShell
- Python 3 仅用于运行集成测试
- FFmpeg 和网络连接仅在需要课堂背景音乐时使用

### 快速运行

```powershell
.\build.ps1
.\build\hex_guess.exe
```

### 编译课堂配乐版本

```powershell
.\build.ps1 -ClassroomMusic
.\build\hex_guess.exe
```

课堂配乐会下载到被 Git 忽略的 `build` 目录，并嵌入生成的本地可执行文件。音频来源和授权信息见 [`assets/audio/sources.md`](assets/audio/sources.md)。

### 编译并测试

```powershell
.\build.ps1 -Test
```

如果系统禁止执行 PowerShell 脚本，可以使用：

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Test
```

如果程序仍在运行，Windows 可能锁定原来的 exe，构建脚本会自动输出 `build/hex_guess-new.exe`。

### 可选参数

```powershell
.\build\hex_guess.exe --seed 12345
.\build\hex_guess.exe --selftest
```

- `--seed` 固定随机种子，便于复现对局和测试。
- `--selftest` 运行扩展模块内置自检。

## 数据文件

程序默认在当前目录保存运行数据。

- `profile.txt` 保存玩家名称、局数、胜局、累计分、最高分和成就。
- `leaderboard.txt` 保存前 5 名排行榜记录。
- `tui-settings.txt` 保存界面设置，例如音效、音乐和动画选项。

这些文件属于运行时数据，已加入 `.gitignore`。可以通过环境变量 `HEXGUESS_DATA_DIR` 指定其他保存目录。

## 测试结果

当前项目已完成以下验证。

- 构建脚本可以完成基础模块、扩展模块、TUI 模块和音频资源的编译链接。
- 内置自检共 41 项，全部通过。
- 黑盒集成测试共 20 个场景，全部通过。
- 覆盖基础模式、输入校验、位置反馈、提示、重复猜测、闯关、复活币、双人对战、排行榜、个人档案、难度选择、`RESTART`、交接密码保护和双方失败平局。
- `base.c` 保持独立完成版本，提交材料中记录了其 SHA-256 用于完整性核对。

`base.c` 编译时存在原文件中的未使用变量 `temp` 警告。该文件按课程要求保持原样，没有为了消除警告而修改基础代码。

## 提交材料

- [`docs/提交说明材料.md`](docs/提交说明材料.md) 课程提交说明，可作为实践报告和答辩准备的内容底稿。
- [`猜数字游戏课程设计方案.md`](猜数字游戏课程设计方案.md) 课程设计方案。
- [`docs/控制台UI设计方案.md`](docs/控制台UI设计方案.md) TUI 界面设计说明。
- [`docs/AI使用声明.md`](docs/AI使用声明.md) AI 使用声明模板。
- [`docs/关键对话记录.md`](docs/关键对话记录.md) 关键提示词和对话记录。
- [`docs/AI修改声明.md`](docs/AI修改声明.md) AI 使用前后版本对比和修改声明。

提交前请在 AI 材料和提交说明中补全姓名、学号、班级、签名、日期以及本人实际修改记录。个人信息和本人未实际完成的内容不要直接照抄模板。

## GitHub

项目仓库地址为 [Xk233a/hex-guess-course-design](https://github.com/Xk233a/hex-guess-course-design)。
