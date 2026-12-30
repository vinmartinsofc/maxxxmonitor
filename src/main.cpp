// MaXXXMonitor - entry point.

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <cwchar>

#include "bar_window.h"

namespace {

bool IsPawnIoInstalled()
{
    wchar_t path[MAX_PATH]{};
    if (ExpandEnvironmentStringsW(L"%ProgramFiles%\\PawnIO\\PawnIOLib.dll", path, MAX_PATH) > 0) {
        return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
    }
    return false;
}

bool IsProcessElevated()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return false;
    }
    TOKEN_ELEVATION elev{};
    DWORD size = 0;
    const BOOL ok = GetTokenInformation(token, TokenElevation, &elev, sizeof(elev), &size);
    CloseHandle(token);
    return ok && elev.TokenIsElevated != 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR cmdLine, int)
{
    // PawnIO kernel driver requires Administrator privileges for MSR temperature reads.
    if (IsPawnIoInstalled() && !IsProcessElevated() &&
        (cmdLine == nullptr || wcsstr(cmdLine, L"--no-elevate") == nullptr)) {
        wchar_t exePath[MAX_PATH]{};
        const DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            SHELLEXECUTEINFOW sei{};
            sei.cbSize = sizeof(sei);
            sei.lpVerb = L"runas";
            sei.lpFile = exePath;
            sei.lpParameters = L"--no-elevate";
            sei.nShow = SW_SHOWNORMAL;
            if (ShellExecuteExW(&sei)) {
                return 0;
            }
        }
    }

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
