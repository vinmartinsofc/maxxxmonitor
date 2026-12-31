# MaXXXMonitor

A lightweight, transparent, real-time system resource and process monitor docked directly on the Windows 10/11 taskbar.
Built in **C++20 / Win32 / Direct2D**, inspired by the GNOME System Monitor extension and Compact Tray Meter.

## Visual Overview

### Taskbar Bar & Floating Process Flyout

```text
┌─────────────────────────────────────────────────────────────────────────┐
│ Taskbar Widget (transparent Direct2D overlay)                           │
│   [CPU] 24%    [RAM] 41%    [C:] 93/476G    [↓] 1.4 Mb/s                │
│   [Temp] 30°C  [D:] 70/931G [↑] 120 Kb/s                                │
└─────────────────────────────────────────────────────────────────────────┘
         │
         ├── Hover: Native tooltip with all drives (NVMe/SSD/HDD/USB) & Top 3 processes
         │
         ├── Left-Click: Live Process Flyout
         │     ┌───────────────────────────────────────────┐
         │     │ MaXXXMonitor                              │
         │     │ CPU 24% • RAM 6.5/16.0 GB • Temp 30°C     │
         │     │ Network: ↓ 1.4 Mb/s • ↑ 120 Kb/s          │
         │     ├───────────────────────────────────────────┤
         │     │ TOP CPU                                   │
         │     │   chrome.exe                        11.4% │
         │     │   Code.exe                           4.8% │
         │     │ TOP MEMORY (RAM)                          │
         │     │   chrome.exe                       1.8 GB │
         │     │   Code.exe                         640 MB │
         │     │ DISKS (FREE / TOTAL)                      │
         │     │   C: (NVMe)             93 / 476 GB free  │
         │     │   D: (HDD)              70 / 931 GB free  │
         │     └───────────────────────────────────────────┘
         │
         └── Right-Click: Preferences (Checkboxes), Visible Metrics, Dock Left/Right, Startup, Exit
```

### Architecture

```mermaid
flowchart LR
    A["SystemStats (PDH, GlobalMemoryStatusEx, GetIfTable2, DeviceIoControl)"] --> C["BarWindow (Direct2D + UpdateLayeredWindow)"]
    B["ProcessStats (Toolhelp32 + GetProcessTimes + PSAPI)"] --> C
    C --> D["Hover Tooltip (Top 3 + Drives)"]
    C --> E["FlyoutWindow (Top 5 CPU/RAM + Disks)"]
    C --> F["PrefsWindow (Checkboxes + Registry)"]
```

## Features

- **Taskbar Metrics:** CPU (%), RAM (%), individual connected Disks (`C:`, `D:`, etc. showing free/total GB & TB), CPU Temperature (°C), and Network (↓/↑ in Kb/s or Mb/s) with custom vector icons and dynamic load colors
- **Per-Drive Technology Detection:** Automatically identifies `NVMe`, `SSD`, `HDD`, and `USB` drives using `IOCTL_STORAGE_QUERY_PROPERTY`
- **Transparent & Theme-Aware:** Per-pixel alpha rendering via Direct2D/DirectWrite + `UpdateLayeredWindow`, adapting automatically to Windows Light and Dark taskbar themes
- **Customizable Preferences:** Right-click -> **Preferences...** opens a checkbox dialog to choose exactly which metrics appear on the taskbar, switch between **Dock Left** / **Dock Right**, toggle **Start with Windows**, and enable/disable the **Classic Windows 10 context menu** (restarts Explorer and automatically reattaches the bar)
- **Process Monitoring:** Hover tooltip (Top 3) and left-click floating panel (Top 5) grouped by executable name
- **Flicker-Free Z-Order:** `SetWinEventHook` keeps the bar above the taskbar when clicking Start or taskbar icons

> **Note on CPU Temperature:** Windows' native `\Thermal Zone Information(*)\Temperature` PDH counter reads the motherboard's ACPI thermal zone, which on many desktop PCs reports a static BIOS value (e.g. `30°C`). MaXXXMonitor automatically prioritizes real CPU package/core temperatures in this order:
> 1. **PawnIO** (`PawnIOLib.dll` + embedded `IntelMSR` module, no external app needed in the background — install once with `winget install namazso.PawnIO`)
> 2. **Core Temp** (shared memory)
> 3. **LibreHardwareMonitor / OpenHardwareMonitor** (WMI)
> 4. **Windows PDH** (`\Thermal Zone Information(*)\Temperature` fallback)
>
> If none of the live sources are available and your motherboard reports a static ACPI value, you can uncheck **CPU Temperature (°C)** in **Preferences...**.

## Install

### Option 1: PowerShell Installer (Current User, No Admin Required)
After building `Release`, run:

```powershell
.\installer\Install-MaXXXMonitor.ps1
```

To also enable **Start with Windows** during install:

```powershell
.\installer\Install-MaXXXMonitor.ps1 -StartWithWindows
```

This installs `MaXXXMonitor.exe` to `%LOCALAPPDATA%\Programs\MaXXXMonitor\` and creates a Start Menu shortcut.

To uninstall:

```powershell
.\installer\Uninstall-MaXXXMonitor.ps1
```

### Option 2: Standalone `.exe` Installer (IExpress, No Third-Party Tools)
After building `Release`, run:

```powershell
.\installer\Build-InstallerExe.ps1
```

This creates `build\installer\MaXXXMonitor-Setup-0.6.2.exe`.

### Option 3: Portable ZIP via CPack
```powershell
cpack --config build\CPackConfig.cmake -C Release
```

### Option 4: Inno Setup Wizard (`.exe` Installer)
If you have [Inno Setup](https://jrsoftware.org/isinfo.php) installed, compile `installer\MaXXXMonitor.iss` after building `Release` to produce `build\installer\MaXXXMonitor-Setup-0.6.2.exe`.

## Build from Source

See [docs/BUILD.md](docs/BUILD.md) for step-by-step build instructions.

## Documentation

- [docs/BUILD.md](docs/BUILD.md): how to build, run, configure, and exit
- [docs/DECISIONS.md](docs/DECISIONS.md): architecture and technical decisions
- [docs/PROGRESS.md](docs/PROGRESS.md): completed milestones and roadmap

## Code Structure

- `src/main.cpp`: entry point and single-instance mutex
- `src/taskbar.h/.cpp`: queries taskbar position and dimensions
- `src/system_stats.h/.cpp`: collects CPU, RAM, per-drive Disks (`NVMe`/`SSD`/`HDD`/`USB`), Temperature, and Network stats
- `src/process_stats.h/.cpp`: collects and groups Top 5 processes by CPU and Memory
- `src/bar_window.h/.cpp`: transparent taskbar widget (Direct2D, icons, theme, tooltip, context menu)
- `src/flyout_window.h/.cpp`: floating process & disk panel shown on left-click
- `src/prefs_window.h/.cpp`: native Preferences window with checkboxes
- `installer/`: PowerShell install/uninstall scripts and Inno Setup script
