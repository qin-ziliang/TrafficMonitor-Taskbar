# TrafficMonitor Taskbar

面向 Windows 11 x64 的双排任务栏监控工具。上排看上传、CPU 占用和 CPU 温度，下排看下载、物理内存占用和内存条温度。鼠标悬停可查看每条内存的读数。

本项目是 [zhongyang219/TrafficMonitor V1.86](https://github.com/zhongyang219/TrafficMonitor/tree/02a817a069bac6bf4d263b5209d9c1b07fe2f950) 的非官方衍生版，沿用上游 [反 996 许可证](LICENSE_CN)。仓库提供源码与构建脚本，运行库请从 [上游发行页](https://github.com/zhongyang219/TrafficMonitor/releases/tag/V1.86) 获取。

## 任务栏布局

下表使用示例数值。箭头表示流量方向，温度与对应的占用率在同一行。

| 网速 | 占用率 | 温度 |
|:---|:---|:---|
| ↑ 2.4 M/s | CPU 16% | CPU 57 °C |
| ↓ 18.6 M/s | RAM 42% | DIMM 43 °C |

- **内存温度**取所有有效 DIMM 读数的最大值，再四舍五入到整数。没有有效传感器时显示 `-- °C`。在「显示设置」中取消「内存温度（最高）」即可停用该传感器组。
- **字体**优先使用 [Maple Mono NF CN](https://github.com/subframe7536/maple-font) 的箭头、芯片、内存条和温度计图标。没有该字体时使用 Arial 和文字标签。
- **插件**排在六个内置项之后。保留原版插件接口，天气插件可选。双击托盘图标打开设置，右键任务栏窗口可调整显示项和排序。
- **界面**只显示任务栏窗口，移除了桌面悬浮窗、皮肤和预览页面。Explorer 重建任务栏时，程序尝试重新嵌入，暂时无法嵌入时保留托盘入口。

## 从源码构建

需要 Visual Studio 2022 的 MSVC v143 x64、MFC、C++/CLI、含 C++/WinRT 的 Windows SDK 和 .NET Framework 4.8 开发工具。

1. 下载并解压 [TrafficMonitor 1.86 x64 硬件监控完整版](https://github.com/zhongyang219/TrafficMonitor/releases/tag/V1.86)，建议将这个干净的运行目录放在仓库外，取名为 `TrafficMonitor-runtime`。Lite 版本缺少硬件库。
2. 在仓库根目录打开 x64 Developer PowerShell，执行以下命令。

```powershell
$runtime = (Resolve-Path '..\TrafficMonitor-runtime').Path
.\Build-Taskbar.ps1 -RuntimeDir $runtime
```

3. 正式产物位于 `out\x64\TrafficMonitor.exe`。退出已有实例，将新 EXE 放入上一步解压的完整版目录，保留原版 DLL、语言文件和插件目录。程序使用原版的管理员权限清单。

**首次启动会写入双排布局和深浅色预设。** 如果要替换已有安装，请先备份程序、配置和流量历史。首次初始化后，程序将保留你在设置中所做的调整。回退时恢复旧 EXE 和所需的设置文件，避免覆盖新产生的流量记录。

经验证的构建入口是 `Build-Taskbar.ps1`。脚本读取原版硬件桥接库的导出表生成导入库，不会安装程序、启动正式版本或修改运行目录。项目保留原版桥接库的源码供参考。若要用 Visual Studio 另行构建该项目，需自行提供匹配的 LibreHardwareMonitorLib 依赖。

## 验证

```powershell
.\tests\Test-Core.ps1
```

核心检查涵盖配置及原子写入、网卡速率、长提示、DIMM 温度选择、跨日流量及备份合并。部分辅助函数直接从本仓库源码中提取后编译。

可选的界面测试需要 Python 3.10 或更高版本、pywin32 和放在运行目录 `plugins` 下的 [WeatherPro x64](https://github.com/Haojia521/TMP-WeatherPro/releases)。使用不含私人配置的干净运行目录。

```powershell
.\Build-Taskbar.ps1 -RuntimeDir $runtime -Smoke
python .\tests\smoke.py --run
```

界面测试在独立桌面上模拟任务栏，使用独立互斥名、窗口类和配置目录。测试版关闭真实硬件初始化并使用普通权限，检查菜单、插件加载、透明设置、任务栏恢复、配置选择和退出。请勿将测试 EXE 用于日常监控。

## 数据来源和限制

| 模块 | 实现 |
|---|---|
| 网络流量 | 依据接口标识匹配网卡，使用 64 位字节计数和单调时钟计算速率。 |
| 硬件监控 | `MonitorWorker` 通过事件唤醒。内存温度复用已有硬件采样线程与 `Computer` 实例，不依赖 FanControl。 |
| DIMM | `DimmBridge.cpp` 只采纳内存条的实时温度项，排除分辨率和告警阈值。可用性取决于硬件、驱动、权限和硬件库版本。 |
| 配置和历史 | 使用同目录临时文件和原子替换保存。全局配置缺失或损坏时优先使用程序目录已有的配置。 |
| 长提示 | 合并插件信息后限制提示长度，避免在 UTF-16 代理对中间截断。 |

原版检查更新仍指向上游。手动安装上游版本会替换本项目的定制功能。版本检查、手动查询公网 IP 及可选插件可能访问对应的网络服务。

## 隐私与贡献

请将运行目录与源码目录分开。不要提交本机配置、插件凭据、城市坐标、网卡信息、流量历史、日志、转储文件或含私人数据的截图。提交前请检查 `git diff --cached` 和提交邮箱。测试夹具只使用无凭据的示例设置。

## 版权与许可

原项目版权归 zhongyang219 及相应贡献者所有。保留上游完整的 [LICENSE](LICENSE) 和 [LICENSE_CN](LICENSE_CN)，分发衍生副本时请一并保留。内嵌的 [TinyXML-2](https://github.com/leethomason/tinyxml2) 保留其源码中的许可声明。第三方运行库、插件及字体由各自项目提供。
