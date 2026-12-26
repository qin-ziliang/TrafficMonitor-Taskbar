# TrafficMonitor Taskbar

**English** · [简体中文](README.zh-CN.md)

Monitor network speed, CPU load, memory usage and temperatures in two rows on the Windows 11 taskbar. Hover over the panel to see the temperature of each memory module.

![Two-row taskbar with upload and download speeds, CPU and RAM usage, temperatures and a weather forecast](docs/assets/taskbar.png)

The screenshot shows the dark palette with [Maple Mono NF CN](https://github.com/subframe7536/maple-font) icons. The forecast on the right comes from the optional [WeatherPro](https://github.com/Haojia521/TMP-WeatherPro/releases) plug-in.

This is an unofficial derivative of [zhongyang219/TrafficMonitor V1.86](https://github.com/zhongyang219/TrafficMonitor/tree/02a817a069bac6bf4d263b5209d9c1b07fe2f950), distributed under the upstream [Anti 996 License](LICENSE).

## Reading the taskbar

| Row | Network | Usage | Temperature |
| --- | --- | --- | --- |
| Top | ↑ Upload | CPU load | CPU temperature |
| Bottom | ↓ Download | Physical memory in use | Hottest memory module |

The panel rounds the highest valid DIMM reading to the nearest degree. It shows `-- °C` when no reading is available. To stop polling the memory sensors, right-click the panel, open **Display Settings** and clear **RAM temperature (max)**.

Double-click the tray icon to open settings. Plug-ins follow the six built-in items. If Explorer restarts, the app tries to reattach the panel and keeps the tray menu available while it waits. This edition has no floating desktop window or skin editor.

## Default colors

Both palettes are built into the EXE. On first launch the app assigns **preset 1** to dark mode and **preset 4** to light mode, then follows the Windows theme. CPU load and temperature share a color, as do RAM usage and temperature.

| Role | [Dark · preset 1](palettes/dark.ini) | [Light · preset 4](palettes/light.ini) |
| --- | --- | --- |
| Upload | `#66E2C5` | `#00796A` |
| Download | `#84BEFF` | `#1462AD` |
| CPU | `#FFBE74` | `#985000` |
| RAM | `#C3AAFF` | `#6F42B0` |
| Values | `#FFFFFF` | `#172332` |
| Background color key | `#202226` | `#D2D2D3` |

To change colors on an existing installation, open **Taskbar Window Settings → Specify colors for each item**. To change the defaults for a new build, edit the `#RRGGBB` values in the [palette files](palettes/) before compiling. The files contain only colors. The app uses the background color as a transparency key and keeps your saved choices after the initial setup.

Install Maple Mono NF CN before first launch for the icons shown above. If the font is unavailable, the app uses Arial and text labels.

## Build and run

Use an x64 Developer PowerShell for Visual Studio 2022 with MSVC v143, MFC, C++/CLI, the Windows SDK with C++/WinRT, and the .NET Framework 4.8 developer tools.

1. Download the [TrafficMonitor V1.86 x64 release with hardware monitoring](https://github.com/zhongyang219/TrafficMonitor/releases/tag/V1.86). Extract it into a clean directory named `TrafficMonitor-runtime` next to this repository. The Lite release lacks the required hardware libraries.
2. From the repository root, run the commands below.
3. Exit any running instance and copy `out\x64\TrafficMonitor.exe` into the extracted runtime directory. Keep the original DLLs, language files and plug-ins. The hardware-enabled executable requests administrator privileges.

```powershell
$runtime = (Resolve-Path '..\TrafficMonitor-runtime').Path
.\Build-Taskbar.ps1 -RuntimeDir $runtime
```

**Back up the existing EXE and settings before upgrading.** The first run applies the two-row layout and both color presets. To roll back, restore the old EXE and the settings you need. Keep the latest traffic history files.

The build script generates an import library from the upstream hardware bridge. It does not install the app or modify the supplied runtime. The original bridge source is included for reference. Rebuilding the bridge separately requires a matching LibreHardwareMonitorLib assembly.

## Tests

Run the core checks from the same Developer PowerShell.

```powershell
.\tests\Test-Core.ps1
```

These checks cover atomic settings updates, network counters, tooltip limits, DIMM selection, date changes and traffic history recovery. The test harness extracts selected helper functions directly from the source.

For the optional UI test, install Python 3.10 or later and pywin32. Place the x64 WeatherPro DLL in the clean runtime's `plugins` directory. The test uses credential-free fixtures.

```powershell
.\Build-Taskbar.ps1 -RuntimeDir $runtime -Smoke
python .\tests\smoke.py --run
```

The smoke test uses a separate desktop and a simulated taskbar. It checks both palettes, transparency, menus, plug-in loading, taskbar recovery, configuration selection and clean exit. Hardware initialization is disabled in this build. Use the regular build for daily monitoring.

## Implementation notes

- **Network** — The monitor matches interfaces by identity and uses 64-bit byte counters and a monotonic clock.
- **Hardware** — `MonitorWorker` runs on an event-driven thread. `DimmBridge.cpp` reuses the hardware library's existing `Computer` instance and reads live temperatures only. Sensor availability depends on the hardware, driver, permissions and library version. FanControl is not required.
- **Storage** — Settings and traffic history use temporary files and atomic replacement. If the global preference is missing or damaged, the app prefers an existing local configuration.
- **Tooltips** — Combined text is limited to 1,024 UTF-16 code units without splitting a surrogate pair.

Update checks still point to the upstream project. Installing an upstream version replaces this custom build. Update checks, manual public IP lookups and optional plug-ins can contact external services.

## Privacy and attribution

Keep the runtime outside the source tree. Before contributing, review `git diff --cached` and your Git author email. Exclude personal settings, plug-in credentials, locations, network identifiers, traffic history, logs, crash dumps and private screenshots.

Copyright remains with zhongyang219 and the respective contributors. Retain the full [LICENSE](LICENSE) and [LICENSE_CN](LICENSE_CN) when redistributing this derivative. The bundled [TinyXML-2](https://github.com/leethomason/tinyxml2) source retains its own license notice. Third-party runtime libraries, plug-ins and fonts are distributed by their respective projects.
