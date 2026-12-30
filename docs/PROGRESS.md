# Progress

## Completed
- [x] Stage 1: repository structure, `.gitignore`, `CMakeLists.txt`, README, and build guide.
- [x] Stage 2: borderless always-on-top window docked to the taskbar.
- [x] Stage 3: real-time CPU, RAM, and Network metrics updated every second.
- [x] Stage 4: Direct2D/DirectWrite transparent rendering, vector icons, dynamic load colors, automatic Light/Dark theme, Top 5 processes (`process_stats.cpp`), hover tooltip, and left-click flyout (`flyout_window.cpp`).
- [x] Stage 5:
  - Fixed update flicker by caching the 32bpp DIB section and only calling `SetWindowPos` when geometry or z-order actually changes.
  - Added individual per-drive Disk monitoring (`GetLogicalDriveStringsW`, `GetDiskFreeSpaceExW`, and `IOCTL_STORAGE_QUERY_PROPERTY` for `NVMe`/`SSD`/`HDD`/`USB` detection) showing free and total space per disk on the taskbar, tooltip, and flyout, plus CPU Temperature (`Thermal Zone Information` PDH).
  - Added 200ms z-order guard so Start Menu and taskbar interactions do not hide the bar.
  - Added **Preferences...** window with checkboxes (`prefs_window.cpp`) and right-click **Visible Metrics** submenu to toggle CPU, RAM, Disk, Temperature, and Network individually, with dynamic bar resizing.
  - Added right-click menu options for **Dock Left / Dock Right** (persisted in registry) and **Start with Windows**.
  - Translated all code, comments, UI, and documentation to English.

## Planned Ideas (Outside Current Scope)
- Multi-monitor taskbar support.
- Auto-hide taskbar handling.
- Optional system tray icon mode (Compact Tray Meter style).
