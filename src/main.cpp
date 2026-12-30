// MaXXXMonitor - entry point.

#include <windows.h>
#include <commctrl.h>

#include "bar_window.h"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    // Enable per-monitor DPI v2 so taskbar coordinates use physical pixels.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_WIN95_CLASSES;
    InitCommonControlsEx(&icc);

    // Prevent multiple simultaneous instances of MaXXXMonitor.
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"MaXXXMonitorSingleInstanceMutex");
    if (mutex != nullptr && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        return 0;
    }

    BarWindow bar;
    if (!bar.Create(instance)) {
        MessageBoxW(nullptr, L"Failed to create the MaXXXMonitor window.", L"MaXXXMonitor",
                    MB_OK | MB_ICONERROR);
        if (mutex != nullptr) {
            CloseHandle(mutex);
        }
        return 1;
    }
    bar.Show();

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (mutex != nullptr) {
        CloseHandle(mutex);
    }
    return static_cast<int>(msg.wParam);
}
