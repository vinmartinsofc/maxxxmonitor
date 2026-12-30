# MaXXXMonitor

Real-time system resource and process monitor docked directly on the Windows taskbar.
Inspired by the GNOME System Monitor extension and Compact Tray Meter.

## Features

- **Taskbar metrics:** CPU (%), RAM (%), Disk active (%), CPU Temperature (°C), and Network (↓/↑ in Kb/s or Mb/s) with custom vector icons and dynamic load colors
- **Integrated look:** Transparent background rendered with Direct2D/DirectWrite and automatic Windows Light/Dark theme adaptation
- **Hover tooltip:** Detailed summary of CPU, Temperature, RAM (GB), Disk (active % & GB), Network, and Top 3 CPU & Memory processes
- **Process flyout (left-click):** Live floating panel showing Top 5 processes by CPU (%) and Top 5 by Memory, updated every second
- **Taskbar docking & startup:** Right-click menu to switch between **Dock Left** / **Dock Right** and toggle **Start with Windows**
- **Single instance:** Prevents multiple simultaneous instances

## Status

Stage 5 implemented: flicker-free rendering, Disk & Temperature metrics, Left/Right docking toggle, Start with Windows, and full English localization.
See [docs/PROGRESS.md](docs/PROGRESS.md).

## Build and Run

Step-by-step instructions in [docs/BUILD.md](docs/BUILD.md).

## Documentation

- [docs/BUILD.md](docs/BUILD.md): how to build, run, configure, and exit
- [docs/DECISIONS.md](docs/DECISIONS.md): architecture and technical decisions
- [docs/PROGRESS.md](docs/PROGRESS.md): completed milestones and next steps

## Code Structure

- `src/main.cpp`: entry point and single-instance mutex
- `src/taskbar.h/.cpp`: queries taskbar position and dimensions
- `src/system_stats.h/.cpp`: collects CPU, RAM, Disk, Temperature, and Network stats
- `src/process_stats.h/.cpp`: collects and groups Top 5 processes by CPU and Memory
- `src/bar_window.h/.cpp`: transparent taskbar widget (Direct2D, icons, theme, tooltip, context menu)
- `src/flyout_window.h/.cpp`: floating process panel shown on left-click
- `src/prefs_window.h/.cpp`: native Preferences window with checkboxes for visible metrics, docking, and startup
