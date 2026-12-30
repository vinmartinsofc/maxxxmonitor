# How to Build and Run MaXXXMonitor (Windows 10/11)

Written for developers familiar with Java who are new to C++. Follow these steps in order.

## Prerequisites (One-Time Setup)

1. **Visual Studio** with the Microsoft C++ compiler. Either option works:
   - Visual Studio Community (2022 or 2026), free; or
   - Build Tools for Visual Studio (2022 or 2026), free, CLI-only.
   - In the installer, select the **"Desktop development with C++"** workload (includes **CMake**).
   - Download: https://visualstudio.microsoft.com/downloads/
2. **Git** (if not installed): https://git-scm.com/download/win

## Build

1. Open the Start Menu and launch **"Developer PowerShell for VS"**.
   (Use this terminal instead of regular PowerShell so the C++ compiler is on `PATH`.)
2. Navigate to the project folder:
   ```powershell
   cd C:\Users\vin\Desktop\new-brand\MaXXXMonitor
   ```
3. Configure CMake (creates the `build` folder):
   ```powershell
   cmake -S . -B build
   ```
   Re-run this step whenever `CMakeLists.txt` changes or new `.cpp` files are added.
4. Compile:
   ```powershell
   cmake --build build --config Release
   ```

## Run

```powershell
.\build\Release\MaXXXMonitor.exe
```

A transparent bar appears on the taskbar showing **CPU (%)**, **RAM (%)**, **Temp (°C)**, **Disk (%)**, and **Network (↓ / ↑)** updated every second:

- **Hover:** displays a tooltip with CPU, Temperature, RAM (GB), Disk (GB), Network, and Top 3 CPU/Memory processes.
- **Left-click:** opens the floating panel with **Top 5 CPU** and **Top 5 Memory** processes in real time (click outside or press `Esc` to close).
- **Right-click:** opens the context menu with:
  - **Processes (Top 5)...**
  - **Dock Left** / **Dock Right** (saved automatically)
  - **Start with Windows**
  - **Exit**

## Close MaXXXMonitor

Right-click the bar and select **Exit**.
(Fallback: Task Manager -> Details -> End task on `MaXXXMonitor.exe`.)

## Rebuild After Code Changes

Close MaXXXMonitor (right-click -> Exit) and repeat step 4. Windows locks `.exe` files while they are running.

## Clean Build

Delete the `build` folder and repeat steps 3 and 4. The `build` folder is ignored by Git (`.gitignore`).
