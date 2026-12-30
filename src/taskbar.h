// Queries Windows taskbar position and dimensions.
#pragma once

#include <windows.h>

enum class TaskbarEdge { Bottom, Top, Left, Right };

struct TaskbarInfo {
    HWND hwnd = nullptr;                     // Taskbar window handle (Shell_TrayWnd)
    TaskbarEdge edge = TaskbarEdge::Bottom;  // Screen edge where the taskbar is docked
    RECT rect{};                             // Taskbar bounding box (screen pixels)
    bool hasTrayNotify = false;              // True if the clock/tray area was found
    RECT trayNotify{};                       // Bounding box of the clock/tray area
};

// Populates 'out' with the primary monitor's taskbar geometry.
// Returns false if the taskbar is unavailable (e.g., Explorer restarting).
bool GetTaskbarInfo(TaskbarInfo& out);
