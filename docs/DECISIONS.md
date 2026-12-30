# Technical Decisions

## Language: C++20 with Native Windows API (Win32)
Lightweight executable with zero runtime dependencies and direct access to system APIs.

## Build: CMake + Visual Studio (2022 or 2026)
Standard C++ toolchain on Windows. See [BUILD.md](BUILD.md) for instructions.

## Taskbar Integration: Borderless Always-On-Top Layered Window
Windows 11 no longer provides an official API for third-party taskbar desk bands. Docking a `WS_POPUP` + `WS_EX_TOOLWINDOW` + `WS_EX_TOPMOST` + `WS_EX_NOACTIVATE` + `WS_EX_LAYERED` window over the taskbar works across all four edges and supports Left/Right positioning.

Implementation details:
- Taskbar position and edge come from `SHAppBarMessage(ABM_GETTASKBARPOS)`.
- The system tray/clock window (`TrayNotifyWnd`) is queried so MaXXXMonitor docks next to it and never overlaps it.
- Per-Monitor DPI v2 awareness ensures physical pixel accuracy across mixed-DPI displays.
- **Flicker prevention:** The 32bpp DIB section is cached across frames (`GdiFlush()` before `UpdateLayeredWindow`), `SetWindowPos` is only called when geometry or z-order changes (`SWP_NOREDRAW`), and `SetWinEventHook` (`EVENT_SYSTEM_FOREGROUND`, `EVENT_SYSTEM_CAPTURESTART`) immediately re-asserts `HWND_TOPMOST` when clicking the taskbar.

## Data Sources (`system_stats.cpp`)
- **CPU:** PDH `\Processor Information(_Total)\% Processor Utility` (matching Task Manager), with fallback to `% Processor Time` and `GetSystemTimes`.
- **RAM:** `GlobalMemoryStatusEx`.
- **Disks:** Enumerates all fixed and removable drives (`GetLogicalDriveStringsW` + `GetDiskFreeSpaceExW`) and detects each drive's media/bus type (`NVMe`, `SSD`, `HDD`, `USB`) via `IOCTL_STORAGE_QUERY_PROPERTY` (`StorageDeviceProperty` + `StorageDeviceSeekPenaltyProperty`). Each drive is shown individually on the taskbar (`C: 260/500G`), tooltip, and flyout (`free / total GB`).
- **Temperature:** Reads live CPU package/core temperatures in priority order: (1) **PawnIO** (`PawnIOLib.dll` loaded dynamically + embedded `IntelMSR` module in `src/pawnio_intel_msr.h`, reading `MSR_IA32_TEMPERATURE_TARGET` `0x1A2` and `IA32_PACKAGE_THERM_STATUS` `0x1B1` / `IA32_THERM_STATUS` `0x19C`), (2) **Core Temp** (`CoreTempMappingObject` shared memory), (3) **LibreHardwareMonitor / OpenHardwareMonitor** (`ROOT\LibreHardwareMonitor` / `ROOT\OpenHardwareMonitor` WMI), falling back to (4) PDH `\Thermal Zone Information(*)\Temperature` (converted from Kelvin to Celsius, taking the highest valid thermal zone). Displays `--°C` / `N/A` if no sensor is available.
- **Network:** `GetIfTable2` (IP Helper), filtering out loopback, disconnected, and virtual adapters (`HardwareInterface`).

## Transparent Rendering & Theme (`bar_window.cpp`)
- Direct2D (`ID2D1DCRenderTarget`) + DirectWrite into a premultiplied 32bpp DIB, presented via `UpdateLayeredWindow`.
- Background is cleared with near-zero alpha (`0.005f`) so it stays visually transparent while preserving mouse hit-testing for hover and clicks.
- Light/Dark theme is read from `HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize\SystemUsesLightTheme` and refreshed on `WM_SETTINGCHANGE`.

## Process Monitoring (`process_stats.cpp` & `flyout_window.cpp`)
- Enumerates processes via `CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS)` + `OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION)` + `GetProcessTimes` + `GetProcessMemoryInfo` (`psapi`).
- Aggregates by executable name so multi-process apps (e.g., browsers) do not crowd out the Top 5 list.
- Displays Top 3 in the native hover tooltip and Top 5 in the left-click Direct2D flyout.

## Settings & Startup
- Left/Right dock preference (`BarSide`) and metric visibility toggles (`ShowCpu`, `ShowRam`, `ShowDisk`, `ShowTemp`, `ShowNetwork`) are saved in `HKCU\Software\MaXXXMonitor`.
- Start with Windows toggles `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\MaXXXMonitor`.
