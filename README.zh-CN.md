# TrafficMonitor Taskbar

[English](README.md) · **简体中文**

在 Windows 11 任务栏中用两行显示网速、CPU 和内存占用率，以及对应的温度。鼠标悬停即可查看每条内存的温度。

![双排任务栏实机截图，显示上传下载速度、CPU 和内存占用率及温度，右侧为天气预报](docs/assets/taskbar.png)

**[截图同款图标预设 · taskbar-icons.ini](presets/taskbar-icons.ini)**　打开文件，点击右上角的下载按钮即可保存。

预设包含六个位置的图标字符、图标颜色、数值颜色、字体、间距和双排顺序。右侧天气由 [WeatherPro 插件](https://github.com/Haojia521/TMP-WeatherPro/releases) 单独提供。

本项目是 [zhongyang219/TrafficMonitor V1.86](https://github.com/zhongyang219/TrafficMonitor/tree/02a817a069bac6bf4d263b5209d9c1b07fe2f950) 的非官方衍生版，沿用上游[反 996 许可证](LICENSE_CN)。

## 任务栏布局

| 位置 | 网速 | 占用率 | 温度 |
| --- | --- | --- | --- |
| 上排 | ↑ 上传 | CPU 利用率 | CPU 温度 |
| 下排 | ↓ 下载 | 物理内存占用率 | 最热的一条内存的温度 |

程序取所有有效 DIMM 读数的最大值，再四舍五入到整数。没有有效读数时显示 `-- °C`。要停止采集内存温度，右键任务栏窗口，打开「显示设置」，取消勾选「内存温度（最高）」。

双击托盘图标可打开设置。插件排在六个内置项之后。Explorer 重启时，程序会尝试重新嵌入任务栏，等待期间保留托盘菜单。本版移除了桌面悬浮窗和皮肤编辑界面。

## 复现截图中的图标

首次启动前安装 [Maple Mono NF CN](https://github.com/subframe7536/maple-font)。字号为 **11 pt**，项目间距为 **14**，数值右对齐。每个图标都是一个字体字符，末尾留一个空格。缺少该字体时，程序会用 Arial 和文字标签代替。

| 位置 | 图标 | Unicode 码位 | 深色任务栏上的颜色 | 浅色任务栏上的颜色 |
| --- | --- | --- | --- | --- |
| 左上 · 上传 | 粗上箭头 | `U+F005E` | `#66E2C5` | `#00796A` |
| 左下 · 下载 | 粗下箭头 | `U+F0046` | `#84BEFF` | `#1462AD` |
| 中上 · CPU 占用 | 芯片 | `U+F4BC` | `#FFBE74` | `#985000` |
| 中下 · 内存占用 | 内存条 | `U+EFC5` | `#C3AAFF` | `#6F42B0` |
| 右上 · CPU 温度 | 温度计 | `U+F2C9` | `#FFBE74` | `#985000` |
| 右下 · 内存温度 | 温度计 | `U+F2C9` | `#C3AAFF` | `#6F42B0` |
| 全部六项 | 数值文字 | — | `#FFFFFF` | `#172332` |

**首次运行**时，程序默认使用内置的[任务栏图标预设](presets/taskbar-icons.ini)。如需自定义，可在首次启动前将修改后的 UTF-8 文件保存为 `taskbar-icons.ini`，放在 `TrafficMonitor.exe` 旁边。两组色值只对应六个图标和数值，文件不含窗口背景、透明度或插件配置。

**已经使用过的版本**会保留已存设置。打开「任务栏窗口设置 → 显示文本设置」，逐项粘贴预设中 `*_string` 双引号内的字符，包括末尾的空格。勾选「指定每个项目的颜色」，可分别设置标签和数值颜色。如果浏览器把图标显示成方框，可以用文件里标注的图标名称在 [Nerd Fonts 图标表](https://www.nerdfonts.com/cheat-sheet) 中查找。

## 构建与运行

使用 Visual Studio 2022 的 x64 Developer PowerShell，需要 MSVC v143、MFC、C++/CLI、含 C++/WinRT 的 Windows SDK 和 .NET Framework 4.8 开发工具。

1. 下载 [TrafficMonitor V1.86 x64 硬件监控完整版](https://github.com/zhongyang219/TrafficMonitor/releases/tag/V1.86)。在仓库同级新建干净的 `TrafficMonitor-runtime` 目录，将完整版解压到其中。Lite 版缺少所需的硬件库。
2. 在仓库根目录执行下方命令。
3. 退出正在运行的实例，将 `out\x64\TrafficMonitor.exe` 复制到解压后的运行目录，保留原版 DLL、语言文件和插件。硬件监控版启动时会请求管理员权限。

```powershell
$runtime = (Resolve-Path '..\TrafficMonitor-runtime').Path
.\Build-Taskbar.ps1 -RuntimeDir $runtime
```

**升级前请备份原 EXE 和配置。** 首次运行会应用双排布局、图标和文字颜色。回退时恢复旧 EXE 和需要的配置文件，保留最新的流量历史。

构建脚本读取上游硬件桥接库的导出表并生成导入库，不会安装程序或修改运行目录。仓库保留了原版桥接库的源码供参考，单独重建该库需要匹配的 LibreHardwareMonitorLib 程序集。

## 测试

在同一个 Developer PowerShell 中执行核心检查。

```powershell
.\tests\Test-Core.ps1
```

检查覆盖配置原子写入、网卡计数、长提示、DIMM 温度选择、日期切换和流量历史恢复。部分辅助函数由测试脚本直接从源码中提取。

可选的界面测试需要 Python 3.10 或更高版本和 pywin32。把 WeatherPro x64 DLL 放入干净运行目录的 `plugins` 文件夹。测试使用不含凭据的示例配置。

```powershell
.\Build-Taskbar.ps1 -RuntimeDir $runtime -Smoke
python .\tests\smoke.py --run
```

界面测试在独立桌面上模拟任务栏，检查内置与自定义图标预设、配置保留、透明设置、菜单、插件加载、任务栏恢复和正常退出。测试版关闭了真实硬件初始化，日常监控请使用正式构建。

## 实现与限制

- **网络流量**依靠接口标识匹配网卡，使用 64 位字节计数和单调时钟计算速率。
- **硬件监控**由事件唤醒 `MonitorWorker` 线程。`DimmBridge.cpp` 复用硬件库已有的 `Computer` 实例，只读取实时温度。可用性取决于硬件、驱动、权限和库版本，不依赖 FanControl。
- **配置和历史**通过同目录临时文件和原子替换保存。全局配置缺失或损坏时，优先使用程序目录已有的配置。
- **鼠标提示**合并插件信息后限制在 1,024 个 UTF-16 代码单元以内，避免截断代理对。

检查更新仍指向上游项目，安装上游版本会覆盖定制功能。版本检查、手动查询公网 IP 和可选插件可能访问相应的网络服务。

## 隐私与许可

请将运行目录与源码目录分开。提交前检查 `git diff --cached` 和 Git 提交邮箱，避免提交个人设置、插件凭据、位置信息、网卡标识、流量历史、日志、转储文件或包含隐私的截图。

原项目版权归 zhongyang219 和相应贡献者所有。分发衍生副本时请保留完整的 [LICENSE](LICENSE) 和 [LICENSE_CN](LICENSE_CN)。内嵌的 [TinyXML-2](https://github.com/leethomason/tinyxml2) 源码保留其许可声明。第三方运行库、插件和字体由各自项目提供。
