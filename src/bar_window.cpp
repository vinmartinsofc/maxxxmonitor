#include "bar_window.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <vector>
#include <commctrl.h>
#include <shellapi.h>

namespace {

constexpr wchar_t kClassName[] = L"MaXXXMonitorBarClass";
constexpr wchar_t kWatcherClassName[] = L"MaXXXMonitorWatcherClass";
constexpr wchar_t kSettingsKey[] = L"Software\\MaXXXMonitor";
constexpr wchar_t kSideValue[] = L"BarSide";
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"MaXXXMonitor";
constexpr wchar_t kTaskName[] = L"MaXXXMonitor";

constexpr UINT_PTR kRepositionTimerId = 1;
constexpr UINT kRepositionIntervalMs = 1000;
constexpr UINT_PTR kStatsTimerId = 2;
constexpr UINT kStatsIntervalMs = 1000;
constexpr UINT_PTR kZOrderTimerId = 3;
constexpr UINT kZOrderIntervalMs = 100;
constexpr UINT_PTR kRecreateTimerId = 4;
constexpr UINT kRecreateIntervalMs = 500;
constexpr UINT_PTR kWatchdogTimerId = 5;
constexpr UINT kWatchdogIntervalMs = 2000;

BarWindow* g_barInstanceForHook = nullptr;

constexpr UINT kMenuProcessesId = 1001;
constexpr UINT kMenuPrefsId = 1002;
constexpr UINT kMenuToggleCpuId = 1003;
constexpr UINT kMenuToggleRamId = 1004;
constexpr UINT kMenuToggleDiskId = 1005;
constexpr UINT kMenuToggleTempId = 1006;
constexpr UINT kMenuToggleNetId = 1007;
constexpr UINT kMenuSideLeftId = 1008;
constexpr UINT kMenuSideRightId = 1009;
constexpr UINT kMenuAutoStartId = 1010;
constexpr UINT kMenuExitId = 1011;

constexpr int kColWidthCompact96 = 82;
constexpr int kColWidthDisk96 = 104;
constexpr int kHorizPad96 = 16;
constexpr int kVertRowHeight96 = 20;
constexpr int kVertPad96 = 12;

UINT g_taskbarCreatedMsg = 0;

bool IsHorizontal(TaskbarEdge edge)
{
    return edge == TaskbarEdge::Bottom || edge == TaskbarEdge::Top;
}

bool QueryTaskbarLightTheme()
{
    DWORD value = 0;
    DWORD size = sizeof(value);
    const LSTATUS st = RegGetValueW(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"SystemUsesLightTheme",
        RRF_RT_REG_DWORD,
        nullptr,
        &value,
        &size);
    return (st == ERROR_SUCCESS) && (value != 0);
}

DWORD ReadRegDword(const wchar_t* valueName, DWORD defaultVal)
{
    DWORD value = defaultVal;
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, kSettingsKey, valueName, RRF_RT_REG_DWORD,
                     nullptr, &value, &size) == ERROR_SUCCESS) {
        return value;
    }
    return defaultVal;
}

void WriteRegDword(HKEY key, const wchar_t* valueName, DWORD value)
{
    RegSetValueExW(key, valueName, 0, REG_DWORD,
                   reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

bool IsPawnIoInstalled()
{
    wchar_t path[MAX_PATH]{};
    if (ExpandEnvironmentStringsW(L"%ProgramFiles%\\PawnIO\\PawnIOLib.dll", path, MAX_PATH) > 0) {
        if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
            return true;
        }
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

bool RunHiddenProcess(const std::wstring& exe, const std::wstring& args, DWORD& exitCode)
{
    std::wstring cmd = std::format(L"\"{}\" {}", exe, args);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return false;
    }
    WaitForSingleObject(pi.hProcess, 5000);
    const BOOL gotCode = GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return gotCode != FALSE;
}

bool RunElevatedProcess(const std::wstring& exe, const std::wstring& args)
{
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = exe.c_str();
    sei.lpParameters = args.c_str();
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei) || sei.hProcess == nullptr) {
        return false;
    }
    WaitForSingleObject(sei.hProcess, 10000);
    DWORD exitCode = 1;
    GetExitCodeProcess(sei.hProcess, &exitCode);
    CloseHandle(sei.hProcess);
    return exitCode == 0;
}

bool HasScheduledAutoStartTask()
{
    DWORD exitCode = 1;
    const std::wstring args = std::format(L"/Query /TN \"{}\"", kTaskName);
    return RunHiddenProcess(L"C:\\Windows\\System32\\schtasks.exe", args, exitCode) && exitCode == 0;
}

bool CreateElevatedAutoStartTask(const std::wstring& exePath)
{
    const std::wstring args = std::format(
        L"/Create /TN \"{}\" /TR \"\\\"{}\\\"\" /SC ONLOGON /RL HIGHEST /F",
        kTaskName, exePath);
    if (IsProcessElevated()) {
        DWORD exitCode = 1;
        return RunHiddenProcess(L"C:\\Windows\\System32\\schtasks.exe", args, exitCode) && exitCode == 0;
    }
    return RunElevatedProcess(L"C:\\Windows\\System32\\schtasks.exe", args);
}

void DeleteElevatedAutoStartTask()
{
    if (!HasScheduledAutoStartTask()) {
        return;
    }
    const std::wstring args = std::format(L"/Delete /TN \"{}\" /F", kTaskName);
    DWORD exitCode = 1;
    if (!RunHiddenProcess(L"C:\\Windows\\System32\\schtasks.exe", args, exitCode) || exitCode != 0) {
        if (!IsProcessElevated()) {
            RunElevatedProcess(L"C:\\Windows\\System32\\schtasks.exe", args);
        }
    }
}

void DeleteRunKeyEntry()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
        RegDeleteValueW(key, kRunValue);
        RegCloseKey(key);
    }
}

D2D1_COLOR_F LoadColor(double percent, bool lightTheme)
{
    if (percent >= 85.0) {
        return lightTheme ? D2D1::ColorF(0.82f, 0.20f, 0.22f, 1.0f)
                          : D2D1::ColorF(1.00f, 0.34f, 0.34f, 1.0f);
    }
    if (percent >= 60.0) {
        return lightTheme ? D2D1::ColorF(0.79f, 0.43f, 0.00f, 1.0f)
                          : D2D1::ColorF(1.00f, 0.77f, 0.12f, 1.0f);
    }
    return lightTheme ? D2D1::ColorF(0.00f, 0.47f, 0.75f, 1.0f)
                      : D2D1::ColorF(0.00f, 0.86f, 1.00f, 1.0f);
}

D2D1_COLOR_F TempColor(double celsius, bool hasTemp, bool lightTheme)
{
    if (!hasTemp) {
        return lightTheme ? D2D1::ColorF(0.45f, 0.47f, 0.50f, 1.0f)
                          : D2D1::ColorF(0.55f, 0.58f, 0.62f, 1.0f);
    }
    if (celsius >= 80.0) {
        return lightTheme ? D2D1::ColorF(0.82f, 0.20f, 0.22f, 1.0f)
                          : D2D1::ColorF(1.00f, 0.34f, 0.34f, 1.0f);
    }
    if (celsius >= 65.0) {
        return lightTheme ? D2D1::ColorF(0.79f, 0.43f, 0.00f, 1.0f)
                          : D2D1::ColorF(1.00f, 0.77f, 0.12f, 1.0f);
    }
    return lightTheme ? D2D1::ColorF(0.08f, 0.55f, 0.30f, 1.0f)
                      : D2D1::ColorF(0.32f, 0.88f, 0.54f, 1.0f);
}

std::wstring FormatRateCompact(double kbps, bool shortSuffix)
{
    if (kbps >= 1000.0) {
        return shortSuffix ? std::format(L"{:.1f}M", kbps / 1000.0)
                           : std::format(L"{:.1f} Mb/s", kbps / 1000.0);
    }
    return shortSuffix ? std::format(L"{:.0f}K", kbps)
                       : std::format(L"{:.0f} Kb/s", kbps);
}

std::wstring FormatBytesCompact(std::uint64_t bytes)
{
    const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
    if (mb >= 1024.0) {
        return std::format(L"{:.1f} GB", mb / 1024.0);
    }
    return std::format(L"{:.0f} MB", mb);
}

std::wstring FormatDriveSpaceShort(std::uint64_t freeBytes, std::uint64_t totalBytes, bool compactVertical)
{
    const double freeGb = static_cast<double>(freeBytes) / (1024.0 * 1024.0 * 1024.0);
    if (compactVertical) {
        if (freeGb >= 1000.0) {
            return std::format(L"{:.1f}T", freeGb / 1024.0);
        }
        return std::format(L"{:.0f}G", freeGb);
    }
    const double totalGb = static_cast<double>(totalBytes) / (1024.0 * 1024.0 * 1024.0);
    if (totalGb >= 1000.0) {
        return std::format(L"{:.1f}/{:.1f}T", freeGb / 1024.0, totalGb / 1024.0);
    }
    return std::format(L"{:.0f}/{:.0f}G", freeGb, totalGb);
}

}  // namespace

BarWindow::~BarWindow()
{
    if (fgHook_ != nullptr) {
        UnhookWinEvent(fgHook_);
        fgHook_ = nullptr;
    }
    if (capHook_ != nullptr) {
        UnhookWinEvent(capHook_);
        capHook_ = nullptr;
    }
    if (g_barInstanceForHook == this) {
        g_barInstanceForHook = nullptr;
    }
    ReleaseBitmap();
    if (tooltipHwnd_ != nullptr) {
        DestroyWindow(tooltipHwnd_);
        tooltipHwnd_ = nullptr;
    }
    if (watcherHwnd_ != nullptr) {
        DestroyWindow(watcherHwnd_);
        watcherHwnd_ = nullptr;
    }
}

int BarWindow::Scale(int pixelsAt96Dpi) const
{
    return MulDiv(pixelsAt96Dpi, static_cast<int>(dpi_), 96);
}

int BarWindow::CountVisibleItems() const
{
    int count = 0;
    if (prefs_.showCpu) ++count;
    if (prefs_.showRam) ++count;
    if (prefs_.showDisk) {
        count += std::max<int>(1, static_cast<int>(stats_.Snapshot().drives.size()));
    }
    if (prefs_.showTemp) ++count;
    if (prefs_.showNetwork) count += 2;
    return std::max(1, count);
}

void BarWindow::RefreshTheme()
{
    lightTheme_ = QueryTaskbarLightTheme();
}

void BarWindow::LoadSettings()
{
    if (IsPawnIoInstalled() && IsProcessElevated()) {
        DWORD type = 0;
        if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ,
                         &type, nullptr, nullptr) == ERROR_SUCCESS) {
            wchar_t exePath[MAX_PATH]{};
            const DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
            if (len > 0 && len < MAX_PATH &&
                CreateElevatedAutoStartTask(std::wstring(exePath, len))) {
                DeleteRunKeyEntry();
            }
        }
    }

    prefs_.side = (ReadRegDword(kSideValue, 1) == 0) ? BarSide::Left : BarSide::Right;
    prefs_.showCpu = ReadRegDword(L"ShowCpu", 1) != 0;
    prefs_.showRam = ReadRegDword(L"ShowRam", 1) != 0;
    prefs_.showDisk = ReadRegDword(L"ShowDisk", 1) != 0;
    prefs_.showTemp = ReadRegDword(L"ShowTemp", 1) != 0;
    prefs_.showNetwork = ReadRegDword(L"ShowNetwork", 1) != 0;
    prefs_.autoStart = IsAutoStartEnabled();
    prefs_.classicContextMenu = IsClassicContextMenuEnabled();

    if (!prefs_.showCpu && !prefs_.showRam && !prefs_.showDisk &&
        !prefs_.showTemp && !prefs_.showNetwork) {
        prefs_.showCpu = true;
    }
}

void BarWindow::SaveSettings()
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kSettingsKey, 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &key, nullptr) == ERROR_SUCCESS) {
        WriteRegDword(key, kSideValue, (prefs_.side == BarSide::Left) ? 0 : 1);
        WriteRegDword(key, L"ShowCpu", prefs_.showCpu ? 1 : 0);
        WriteRegDword(key, L"ShowRam", prefs_.showRam ? 1 : 0);
        WriteRegDword(key, L"ShowDisk", prefs_.showDisk ? 1 : 0);
        WriteRegDword(key, L"ShowTemp", prefs_.showTemp ? 1 : 0);
        WriteRegDword(key, L"ShowNetwork", prefs_.showNetwork ? 1 : 0);
        RegCloseKey(key);
    }
}

bool BarWindow::IsAutoStartEnabled() const
{
    DWORD type = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ,
                     &type, nullptr, nullptr) == ERROR_SUCCESS) {
        return true;
    }
    return HasScheduledAutoStartTask();
}

void BarWindow::SetAutoStartEnabled(bool enable)
{
    if (enable) {
        wchar_t exePath[MAX_PATH]{};
        const DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        if (len == 0 || len >= MAX_PATH) {
            return;
        }
        const std::wstring exeStr(exePath, len);

        if (IsPawnIoInstalled() && CreateElevatedAutoStartTask(exeStr)) {
            DeleteRunKeyEntry();
            return;
        }

        HKEY key = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0,
                            KEY_SET_VALUE, nullptr, &key, nullptr) == ERROR_SUCCESS) {
            const std::wstring quoted = std::format(L"\"{}\"", exeStr);
            RegSetValueExW(key, kRunValue, 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(quoted.c_str()),
                           static_cast<DWORD>((quoted.size() + 1) * sizeof(wchar_t)));
            RegCloseKey(key);
        }
    } else {
        DeleteRunKeyEntry();
        DeleteElevatedAutoStartTask();
    }
}

bool BarWindow::IsClassicContextMenuEnabled() const
{
    constexpr wchar_t kClassicMenuInprocKey[] =
        L"Software\\Classes\\CLSID\\{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}\\InprocServer32";
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kClassicMenuInprocKey, 0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS) {
        RegCloseKey(key);
        return true;
    }
    return false;
}

void BarWindow::SetClassicContextMenuEnabled(bool enable)
{
    constexpr wchar_t kClassicMenuClsidKey[] =
        L"Software\\Classes\\CLSID\\{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}";
    constexpr wchar_t kClassicMenuInprocKey[] =
        L"Software\\Classes\\CLSID\\{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}\\InprocServer32";

    LSTATUS status = ERROR_SUCCESS;
    if (enable) {
        HKEY key = nullptr;
        status = RegCreateKeyExW(HKEY_CURRENT_USER, kClassicMenuInprocKey, 0, nullptr, 0,
                                 KEY_SET_VALUE, nullptr, &key, nullptr);
        if (status == ERROR_SUCCESS) {
            status = RegSetValueExW(key, nullptr, 0, REG_SZ,
                                    reinterpret_cast<const BYTE*>(L""), sizeof(wchar_t));
            RegCloseKey(key);
        }
    } else {
        status = RegDeleteTreeW(HKEY_CURRENT_USER, kClassicMenuClsidKey);
        if (status == ERROR_FILE_NOT_FOUND) {
            status = ERROR_SUCCESS;
        }
    }

    if (status != ERROR_SUCCESS) {
        MessageBoxW(hwnd_, L"Failed to update the Windows context menu setting in the Registry.",
                    L"MaXXXMonitor", MB_OK | MB_ICONERROR | MB_TOPMOST);
        return;
    }

    const int answer = MessageBoxW(
        hwnd_,
        L"Windows Explorer needs to be restarted to apply the context menu change.\n\n"
        L"Restart Windows Explorer now?",
        L"MaXXXMonitor",
        MB_YESNO | MB_ICONQUESTION | MB_TOPMOST);
    if (answer == IDYES) {
        DetachFromTaskbar();
        if (watcherHwnd_ != nullptr) {
            SetTimer(watcherHwnd_, kRecreateTimerId, kRecreateIntervalMs, nullptr);
        }
        ShellExecuteW(nullptr, L"open", L"cmd.exe",
                      L"/c taskkill /f /im explorer.exe >nul 2>&1 & start \"\" explorer.exe",
                      nullptr, SW_HIDE);
    }
}

void BarWindow::ApplyPreferences(const AppPreferences& next)
{
    const bool autoStartChanged = (next.autoStart != prefs_.autoStart);
    const bool classicMenuChanged = (next.classicContextMenu != prefs_.classicContextMenu);
    prefs_ = next;
    if (!prefs_.showCpu && !prefs_.showRam && !prefs_.showDisk &&
        !prefs_.showTemp && !prefs_.showNetwork) {
        prefs_.showCpu = true;
    }
    if (autoStartChanged) {
        SetAutoStartEnabled(prefs_.autoStart);
    }
    if (classicMenuChanged) {
        SetClassicContextMenuEnabled(prefs_.classicContextMenu);
    }
    SaveSettings();
    Reposition(true);
}

void BarWindow::ReleaseBitmap()
{
    if (memDC_ != nullptr) {
        if (oldBmp_ != nullptr) {
            SelectObject(memDC_, oldBmp_);
            oldBmp_ = nullptr;
        }
        if (dib_ != nullptr) {
            DeleteObject(dib_);
            dib_ = nullptr;
        }
        DeleteDC(memDC_);
        memDC_ = nullptr;
    }
    dibW_ = 0;
    dibH_ = 0;
}

bool BarWindow::EnsureBitmap(int width, int height)
{
    if (width <= 0 || height <= 0) {
        return false;
    }
    if (memDC_ != nullptr && dibW_ == width && dibH_ == height) {
        return true;
    }

    ReleaseBitmap();

    HDC screenDC = GetDC(nullptr);
    memDC_ = CreateCompatibleDC(screenDC);
    ReleaseDC(nullptr, screenDC);
    if (memDC_ == nullptr) {
        return false;
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    dib_ = CreateDIBSection(memDC_, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dib_ == nullptr) {
        ReleaseBitmap();
        return false;
    }

    oldBmp_ = SelectObject(memDC_, dib_);
    dibW_ = width;
    dibH_ = height;
    return true;
}

LRESULT CALLBACK BarWindow::WatcherWndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    BarWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<BarWindow*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<BarWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self != nullptr && !self->exiting_) {
        if (g_taskbarCreatedMsg != 0 && msg == g_taskbarCreatedMsg) {
            self->EnsureBarAlive();
            if (self->hwnd_ != nullptr && IsWindow(self->hwnd_)) {
                self->Reposition(true);
            }
            return 0;
        }
        if (msg == WM_TIMER && (wParam == kRecreateTimerId || wParam == kWatchdogTimerId)) {
            self->EnsureBarAlive();
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void BarWindow::AttachToTaskbar(HWND tray)
{
    if (hwnd_ == nullptr || tray == nullptr || GetParent(hwnd_) == tray) {
        return;
    }

    const LONG_PTR prevStyle = GetWindowLongPtrW(hwnd_, GWL_STYLE);
    const LONG_PTR prevExStyle = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);

    LONG_PTR style = (prevStyle & ~static_cast<LONG_PTR>(WS_POPUP)) | WS_CHILD | WS_CLIPSIBLINGS;
    SetWindowLongPtrW(hwnd_, GWL_STYLE, style);

    LONG_PTR exStyle = (prevExStyle & ~static_cast<LONG_PTR>(WS_EX_TOPMOST)) | WS_EX_LAYERED | WS_EX_NOACTIVATE;
    SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, exStyle);

    if (SetParent(hwnd_, tray) == nullptr) {
        SetWindowLongPtrW(hwnd_, GWL_STYLE, prevStyle);
        SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, prevExStyle);
    }
}

void BarWindow::DetachFromTaskbar()
{
    if (hwnd_ == nullptr || !IsWindow(hwnd_)) {
        return;
    }
    if (GetParent(hwnd_) != nullptr) {
        SetParent(hwnd_, nullptr);
    }
    const LONG_PTR style = GetWindowLongPtrW(hwnd_, GWL_STYLE);
    SetWindowLongPtrW(hwnd_, GWL_STYLE,
                      (style & ~static_cast<LONG_PTR>(WS_CHILD | WS_CLIPSIBLINGS)) | WS_POPUP);
    const LONG_PTR exStyle = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
    SetWindowLongPtrW(hwnd_, GWL_EXSTYLE,
                      exStyle | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_LAYERED);
    ShowWindow(hwnd_, SW_HIDE);
}

void BarWindow::EnsureBarAlive()
{
    if (exiting_) {
        return;
    }

    TaskbarInfo info;
    if (!GetTaskbarInfo(info) || info.hwnd == nullptr) {
        return;
    }

    if (hwnd_ == nullptr || !IsWindow(hwnd_)) {
        ReleaseBitmap();
        renderTarget_.Reset();
        tooltipHwnd_ = nullptr;
        hwnd_ = nullptr;
        if (CreateBarHwnd()) {
            if (watcherHwnd_ != nullptr) {
                KillTimer(watcherHwnd_, kRecreateTimerId);
            }
            Show();
        }
        return;
    }

    const HWND parent = GetParent(hwnd_);
    if (parent != info.hwnd || !IsWindowVisible(hwnd_)) {
        Reposition(true);
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
        EnsureTopmost();
        if (watcherHwnd_ != nullptr) {
            KillTimer(watcherHwnd_, kRecreateTimerId);
        }
    }
}

bool BarWindow::CreateBarHwnd()
{
    hwnd_ = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_LAYERED,
        kClassName, L"MaXXXMonitor", WS_POPUP,
        0, 0, 100, 30,
        nullptr, nullptr, instance_, this);

    if (hwnd_ == nullptr) {
        return false;
    }

    lastX_ = 0;
    lastY_ = 0;
    lastW_ = 0;
    lastH_ = 0;
    InitTooltip(instance_);
    Reposition(true);
    return true;
}

bool BarWindow::Create(HINSTANCE instance)
{
    instance_ = instance;
    g_taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");
    LoadSettings();
    RefreshTheme();

    WNDCLASSEXW watcherWc{};
    watcherWc.cbSize = sizeof(watcherWc);
    watcherWc.lpfnWndProc = WatcherWndProcStatic;
    watcherWc.hInstance = instance;
    watcherWc.lpszClassName = kWatcherClassName;
    RegisterClassExW(&watcherWc);

    watcherHwnd_ = CreateWindowExW(
        0, kWatcherClassName, L"", WS_POPUP,
        0, 0, 0, 0, nullptr, nullptr, instance, this);
    if (watcherHwnd_ != nullptr) {
        // Allow TaskbarCreated broadcasts from unelevated Explorer when running elevated.
        if (g_taskbarCreatedMsg != 0) {
            ChangeWindowMessageFilterEx(watcherHwnd_, g_taskbarCreatedMsg, MSGFLT_ALLOW, nullptr);
        }
        SetTimer(watcherHwnd_, kWatchdogTimerId, kWatchdogIntervalMs, nullptr);
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProcStatic;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
    wc.lpszClassName = kClassName;
    if (RegisterClassExW(&wc) == 0) {
        return false;
    }

    if (!CreateBarHwnd()) {
        return false;
    }

    flyout_.Create(instance);
    prefsWindow_.Create(instance, [this](const AppPreferences& next) {
        ApplyPreferences(next);
    });
    return true;
}

void BarWindow::InitTooltip(HINSTANCE instance)
{
    tooltipHwnd_ = CreateWindowExW(
        WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
        WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
        hwnd_, nullptr, instance, nullptr);
    if (tooltipHwnd_ == nullptr) {
        return;
    }

    SendMessageW(tooltipHwnd_, TTM_SETMAXTIPWIDTH, 0, 420);

    TOOLINFOW ti{};
    ti.cbSize = sizeof(ti);
    ti.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
    ti.hwnd = hwnd_;
    ti.uId = reinterpret_cast<UINT_PTR>(hwnd_);
    ti.lpszText = const_cast<LPWSTR>(L"MaXXXMonitor");
    SendMessageW(tooltipHwnd_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
}

void BarWindow::UpdateTooltipText()
{
    if (tooltipHwnd_ == nullptr) {
        return;
    }

    const SystemSnapshot& sys = stats_.Snapshot();
    const ProcessSnapshot& procs = processStats_.Snapshot();

    const double ramUsedGb = static_cast<double>(sys.ramUsedBytes) / (1024.0 * 1024.0 * 1024.0);
    const double ramTotalGb = static_cast<double>(sys.ramTotalBytes) / (1024.0 * 1024.0 * 1024.0);
    const std::wstring tempStr = sys.hasCpuTemp
                                     ? std::format(L"{}°C", std::lround(sys.cpuTempCelsius))
                                     : L"N/A";

    std::wstring text = std::format(
        L"CPU: {}%  |  Temp: {}  |  RAM: {}% ({:.1f}/{:.1f} GB)\n"
        L"Net: ↓ {}  ↑ {}",
        std::lround(sys.cpuPercent), tempStr,
        std::lround(sys.ramPercent), ramUsedGb, ramTotalGb,
        FormatRateCompact(sys.downKbps, false), FormatRateCompact(sys.upKbps, false));

    if (!sys.drives.empty()) {
        text += L"\n\nDisks (Free / Total):";
        for (const auto& d : sys.drives) {
            const double freeGb = static_cast<double>(d.freeBytes) / (1024.0 * 1024.0 * 1024.0);
            const double totalGb = static_cast<double>(d.totalBytes) / (1024.0 * 1024.0 * 1024.0);
            const std::wstring tech = d.mediaType.empty() ? L"" : std::format(L" ({})", d.mediaType);
            text += std::format(L"\n  • {}{} — {:.0f} GB free / {:.0f} GB", d.letter, tech, freeGb, totalGb);
        }
    }

    if (!procs.topCpu.empty()) {
        text += L"\n\nTop CPU:";
        const std::size_t count = std::min<std::size_t>(3, procs.topCpu.size());
        for (std::size_t i = 0; i < count; ++i) {
            text += std::format(L"\n  • {} ({:.1f}%)", procs.topCpu[i].name, procs.topCpu[i].cpuPercent);
        }
    }

    if (!procs.topRam.empty()) {
        text += L"\n\nTop Memory:";
        const std::size_t count = std::min<std::size_t>(3, procs.topRam.size());
        for (std::size_t i = 0; i < count; ++i) {
            text += std::format(L"\n  • {} ({})", procs.topRam[i].name,
                                FormatBytesCompact(procs.topRam[i].memoryBytes));
        }
    }

    text += L"\n\nLeft-click: process panel  |  Right-click: preferences";

    if (text == lastTooltipText_) {
        return;
    }
    lastTooltipText_ = std::move(text);

    TOOLINFOW ti{};
    ti.cbSize = sizeof(ti);
    ti.hwnd = hwnd_;
    ti.uId = reinterpret_cast<UINT_PTR>(hwnd_);
    ti.lpszText = lastTooltipText_.data();
    SendMessageW(tooltipHwnd_, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&ti));
}

void CALLBACK BarWindow::WinEventProcStatic(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD)
{
    if (g_barInstanceForHook != nullptr) {
        g_barInstanceForHook->EnsureTopmost();
    }
}

void BarWindow::Show()
{
    stats_.Update();
    processStats_.Update();
    UpdateTooltipText();
    Render();
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    EnsureTopmost();

    g_barInstanceForHook = this;
    if (fgHook_ == nullptr) {
        fgHook_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
                                  nullptr, WinEventProcStatic, 0, 0,
                                  WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    }
    if (capHook_ == nullptr) {
        capHook_ = SetWinEventHook(EVENT_SYSTEM_CAPTURESTART, EVENT_SYSTEM_CAPTURESTART,
                                   nullptr, WinEventProcStatic, 0, 0,
                                   WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    }

    SetTimer(hwnd_, kRepositionTimerId, kRepositionIntervalMs, nullptr);
    SetTimer(hwnd_, kStatsTimerId, kStatsIntervalMs, nullptr);
    SetTimer(hwnd_, kZOrderTimerId, kZOrderIntervalMs, nullptr);
}

void BarWindow::EnsureTopmost()
{
    if (hwnd_ == nullptr) {
        return;
    }
    const HWND insertAfter = (GetParent(hwnd_) != nullptr) ? HWND_TOP : HWND_TOPMOST;
    if (GetWindow(hwnd_, GW_HWNDPREV) != nullptr) {
        SetWindowPos(hwnd_, insertAfter, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOREDRAW);
    }
}

void BarWindow::Reposition(bool forceRender)
{
    if (hwnd_ == nullptr) {
        return;
    }

    TaskbarInfo info;
    if (!GetTaskbarInfo(info)) {
        return;
    }

    const bool parentChanged = (info.hwnd != nullptr && GetParent(hwnd_) != info.hwnd);
    if (parentChanged) {
        AttachToTaskbar(info.hwnd);
    }

    const bool edgeChanged = (info.edge != edge_);
    edge_ = info.edge;

    const UINT newDpi = GetDpiForWindow(hwnd_);
    const bool dpiChanged = (newDpi != dpi_);
    if (dpiChanged) {
        dpi_ = newDpi;
        textFormat_.Reset();
        verticalTextFormat_.Reset();
    }

    const int itemCount = CountVisibleItems();
    int x = 0, y = 0, w = 0, h = 0;

    if (IsHorizontal(edge_)) {
        const int cols = (itemCount + 1) / 2;
        const int colWidth = prefs_.showDisk ? kColWidthDisk96 : kColWidthCompact96;
        w = Scale(kHorizPad96 + cols * colWidth);
        h = info.rect.bottom - info.rect.top;
        y = info.rect.top;
        if (prefs_.side == BarSide::Left) {
            x = info.rect.left;
        } else {
            const LONG rightLimit = info.hasTrayNotify ? info.trayNotify.left : info.rect.right;
            x = rightLimit - w;
        }
    } else {
        w = info.rect.right - info.rect.left;
        h = Scale(kVertPad96 + itemCount * kVertRowHeight96);
        x = info.rect.left;
        if (prefs_.side == BarSide::Left) {
            y = info.rect.top;
        } else {
            const LONG bottomLimit = info.hasTrayNotify ? info.trayNotify.top : info.rect.bottom;
            y = bottomLimit - h;
        }
    }

    const bool rectChanged = parentChanged || (x != lastX_ || y != lastY_ || w != lastW_ || h != lastH_);
    const bool sizeChanged = (w != lastW_ || h != lastH_);

    if (rectChanged) {
        lastX_ = x;
        lastY_ = y;
        lastW_ = w;
        lastH_ = h;
        const HWND parent = GetParent(hwnd_);
        if (parent != nullptr) {
            POINT pt{x, y};
            ScreenToClient(parent, &pt);
            SetWindowPos(hwnd_, HWND_TOP, pt.x, pt.y, w, h, SWP_NOACTIVATE | SWP_NOREDRAW);
        } else {
            SetWindowPos(hwnd_, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_NOREDRAW);
        }
    } else {
        EnsureTopmost();
    }

    if (forceRender || sizeChanged || edgeChanged || dpiChanged) {
        Render();
    }
}

bool BarWindow::EnsureD2D()
{
    if (!d2dFactory_) {
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2dFactory_.GetAddressOf()))) {
            return false;
        }
    }
    if (!renderTarget_) {
        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (FAILED(d2dFactory_->CreateDCRenderTarget(&props, renderTarget_.GetAddressOf()))) {
            return false;
        }
    }
    if (!dwriteFactory_) {
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown**>(dwriteFactory_.GetAddressOf())))) {
            return false;
        }
    }
    if (!textFormat_) {
        const float fontSize = 11.0f * (static_cast<float>(dpi_) / 96.0f);
        if (FAILED(dwriteFactory_->CreateTextFormat(
                L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                fontSize, L"en-US", textFormat_.GetAddressOf()))) {
            return false;
        }
        textFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        textFormat_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    if (!verticalTextFormat_) {
        const float vFontSize = 9.5f * (static_cast<float>(dpi_) / 96.0f);
        if (FAILED(dwriteFactory_->CreateTextFormat(
                L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                vFontSize, L"en-US", verticalTextFormat_.GetAddressOf()))) {
            return false;
        }
        verticalTextFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        verticalTextFormat_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    return true;
}

void BarWindow::DrawCpuIcon(const D2D1_RECT_F& box, ID2D1Brush* brush)
{
    const float w = box.right - box.left;
    const float h = box.bottom - box.top;
    const float stroke = std::max(1.0f, w * 0.10f);

    const float pad = w * 0.20f;
    const D2D1_ROUNDED_RECT body = D2D1::RoundedRect(
        D2D1::RectF(box.left + pad, box.top + pad, box.right - pad, box.bottom - pad),
        w * 0.10f, h * 0.10f);
    renderTarget_->DrawRoundedRectangle(body, brush, stroke);

    const float corePad = w * 0.36f;
    renderTarget_->FillRectangle(
        D2D1::RectF(box.left + corePad, box.top + corePad, box.right - corePad, box.bottom - corePad),
        brush);

    for (float t : {0.36f, 0.64f}) {
        const float px = box.left + w * t;
        const float py = box.top + h * t;
        renderTarget_->DrawLine(D2D1::Point2F(px, box.top + stroke * 0.5f),
                                D2D1::Point2F(px, box.top + pad), brush, stroke);
        renderTarget_->DrawLine(D2D1::Point2F(px, box.bottom - pad),
                                D2D1::Point2F(px, box.bottom - stroke * 0.5f), brush, stroke);
        renderTarget_->DrawLine(D2D1::Point2F(box.left + stroke * 0.5f, py),
                                D2D1::Point2F(box.left + pad, py), brush, stroke);
        renderTarget_->DrawLine(D2D1::Point2F(box.right - pad, py),
                                D2D1::Point2F(box.right - stroke * 0.5f, py), brush, stroke);
    }
}

void BarWindow::DrawRamIcon(const D2D1_RECT_F& box, ID2D1Brush* brush)
{
    const float w = box.right - box.left;
    const float h = box.bottom - box.top;
    const float stroke = std::max(1.0f, w * 0.10f);

    const float top = box.top + h * 0.22f;
    const float bottom = box.bottom - h * 0.28f;
    const D2D1_ROUNDED_RECT stick = D2D1::RoundedRect(
        D2D1::RectF(box.left + stroke * 0.5f, top, box.right - stroke * 0.5f, bottom),
        w * 0.08f, h * 0.08f);
    renderTarget_->DrawRoundedRectangle(stick, brush, stroke);

    const float chipTop = top + (bottom - top) * 0.26f;
    const float chipBottom = bottom - (bottom - top) * 0.26f;
    for (float t : {0.22f, 0.45f, 0.68f}) {
        const float cx = box.left + w * t;
        renderTarget_->FillRectangle(D2D1::RectF(cx, chipTop, cx + w * 0.12f, chipBottom), brush);
    }

    const float pinBottom = box.bottom - h * 0.12f;
    for (float t : {0.20f, 0.40f, 0.60f, 0.80f}) {
        const float px = box.left + w * t;
        renderTarget_->DrawLine(D2D1::Point2F(px, bottom), D2D1::Point2F(px, pinBottom), brush, stroke);
    }
}

void BarWindow::DrawDiskIcon(const D2D1_RECT_F& box, ID2D1Brush* brush)
{
    const float w = box.right - box.left;
    const float h = box.bottom - box.top;
    const float stroke = std::max(1.0f, w * 0.10f);

    const D2D1_ROUNDED_RECT drive = D2D1::RoundedRect(
        D2D1::RectF(box.left + w * 0.12f, box.top + h * 0.18f,
                    box.right - w * 0.12f, box.bottom - h * 0.18f),
        w * 0.12f, h * 0.12f);
    renderTarget_->DrawRoundedRectangle(drive, brush, stroke);

    const float lineY = box.bottom - h * 0.36f;
    renderTarget_->DrawLine(D2D1::Point2F(box.left + w * 0.14f, lineY),
                            D2D1::Point2F(box.right - w * 0.14f, lineY), brush, stroke);
    renderTarget_->FillEllipse(
        D2D1::Ellipse(D2D1::Point2F(box.right - w * 0.28f, box.bottom - h * 0.27f),
                      w * 0.06f, h * 0.06f),
        brush);
}

void BarWindow::DrawTempIcon(const D2D1_RECT_F& box, ID2D1Brush* brush)
{
    const float w = box.right - box.left;
    const float h = box.bottom - box.top;
    const float cx = box.left + w * 0.5f;
    const float stroke = std::max(1.0f, w * 0.11f);

    const float bulbR = w * 0.20f;
    const float bulbY = box.bottom - h * 0.24f;
    renderTarget_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, bulbY), bulbR, bulbR), brush);

    const float stemW = w * 0.20f;
    const D2D1_ROUNDED_RECT stem = D2D1::RoundedRect(
        D2D1::RectF(cx - stemW * 0.5f, box.top + h * 0.10f,
                    cx + stemW * 0.5f, bulbY),
        stemW * 0.5f, stemW * 0.5f);
    renderTarget_->DrawRoundedRectangle(stem, brush, stroke);

    renderTarget_->DrawLine(D2D1::Point2F(cx, box.top + h * 0.35f),
                            D2D1::Point2F(cx, bulbY), brush, stroke);
}

void BarWindow::DrawArrowIcon(const D2D1_RECT_F& box, bool down, ID2D1Brush* brush)
{
    const float w = box.right - box.left;
    const float h = box.bottom - box.top;
    const float cx = box.left + w * 0.5f;
    const float stroke = std::max(1.2f, w * 0.13f);
    const float topY = box.top + h * 0.16f;
    const float botY = box.bottom - h * 0.16f;

    renderTarget_->DrawLine(D2D1::Point2F(cx, topY), D2D1::Point2F(cx, botY), brush, stroke);

    const float headW = w * 0.28f;
    const float headH = h * 0.26f;
    if (down) {
        renderTarget_->DrawLine(D2D1::Point2F(cx - headW, botY - headH), D2D1::Point2F(cx, botY), brush, stroke);
        renderTarget_->DrawLine(D2D1::Point2F(cx + headW, botY - headH), D2D1::Point2F(cx, botY), brush, stroke);
    } else {
        renderTarget_->DrawLine(D2D1::Point2F(cx - headW, topY + headH), D2D1::Point2F(cx, topY), brush, stroke);
        renderTarget_->DrawLine(D2D1::Point2F(cx + headW, topY + headH), D2D1::Point2F(cx, topY), brush, stroke);
    }
}

void BarWindow::Render()
{
    if (hwnd_ == nullptr || !EnsureD2D()) {
        return;
    }

    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const int width = rc.right - rc.left;
    const int height = rc.bottom - rc.top;
    if (!EnsureBitmap(width, height)) {
        return;
    }

    renderTarget_->BindDC(memDC_, &rc);
    renderTarget_->BeginDraw();

    // Near-zero alpha keeps the background invisible while preserving mouse hit-testing.
    renderTarget_->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.005f));

    if (hovered_ || flyout_.IsVisible()) {
        const D2D1_COLOR_F hoverBg = lightTheme_
                                         ? D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.07f)
                                         : D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.09f);
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> hoverBrush;
        renderTarget_->CreateSolidColorBrush(hoverBg, hoverBrush.GetAddressOf());
        const float r = static_cast<float>(Scale(6));
        renderTarget_->FillRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(2.0f, 3.0f, static_cast<float>(width) - 2.0f,
                                          static_cast<float>(height) - 3.0f),
                              r, r),
            hoverBrush.Get());
    }

    const SystemSnapshot& snap = stats_.Snapshot();
    const D2D1_COLOR_F textColor = lightTheme_
                                       ? D2D1::ColorF(0.10f, 0.10f, 0.12f, 1.0f)
                                       : D2D1::ColorF(0.95f, 0.96f, 0.98f, 1.0f);
    const D2D1_COLOR_F downColor = lightTheme_
                                       ? D2D1::ColorF(0.00f, 0.47f, 0.78f, 1.0f)
                                       : D2D1::ColorF(0.30f, 0.78f, 1.00f, 1.0f);
    const D2D1_COLOR_F upColor = lightTheme_
                                     ? D2D1::ColorF(0.08f, 0.55f, 0.30f, 1.0f)
                                     : D2D1::ColorF(0.32f, 0.88f, 0.54f, 1.0f);

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> textBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> cpuBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> ramBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> diskBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> tempBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> downBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> upBrush;

    renderTarget_->CreateSolidColorBrush(textColor, textBrush.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(LoadColor(snap.cpuPercent, lightTheme_), cpuBrush.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(LoadColor(snap.ramPercent, lightTheme_), ramBrush.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(LoadColor(snap.diskPercent, lightTheme_), diskBrush.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(TempColor(snap.cpuTempCelsius, snap.hasCpuTemp, lightTheme_),
                                         tempBrush.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(downColor, downBrush.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(upColor, upBrush.GetAddressOf());

    struct RenderItem {
        std::wstring text;
        ID2D1Brush* brush;
        std::function<void(const D2D1_RECT_F&, ID2D1Brush*)> drawIcon;
    };

    const bool horiz = IsHorizontal(edge_);
    std::vector<RenderItem> items;
    std::vector<Microsoft::WRL::ComPtr<ID2D1SolidColorBrush>> driveBrushes;
    if (prefs_.showCpu) {
        items.push_back({std::format(L"{}%", std::lround(snap.cpuPercent)), cpuBrush.Get(),
                         [this](const D2D1_RECT_F& r, ID2D1Brush* b) { DrawCpuIcon(r, b); }});
    }
    if (prefs_.showRam) {
        items.push_back({std::format(L"{}%", std::lround(snap.ramPercent)), ramBrush.Get(),
                         [this](const D2D1_RECT_F& r, ID2D1Brush* b) { DrawRamIcon(r, b); }});
    }
    if (prefs_.showDisk) {
        if (snap.drives.empty()) {
            items.push_back({L"N/A", diskBrush.Get(),
                             [this](const D2D1_RECT_F& r, ID2D1Brush* b) { DrawDiskIcon(r, b); }});
        } else {
            for (const auto& d : snap.drives) {
                const double usedPct = (d.totalBytes > 0)
                                           ? (static_cast<double>(d.totalBytes - d.freeBytes) * 100.0 /
                                              static_cast<double>(d.totalBytes))
                                           : 0.0;
                Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> driveBrush;
                renderTarget_->CreateSolidColorBrush(LoadColor(usedPct, lightTheme_),
                                                     driveBrush.GetAddressOf());
                ID2D1Brush* rawBrush = driveBrush.Get();
                driveBrushes.push_back(std::move(driveBrush));
                const std::wstring label = horiz
                    ? std::format(L"{} {}", d.letter, FormatDriveSpaceShort(d.freeBytes, d.totalBytes, false))
                    : std::format(L"{}{}", d.letter, FormatDriveSpaceShort(d.freeBytes, d.totalBytes, true));
                items.push_back({label, rawBrush,
                                 [this](const D2D1_RECT_F& r, ID2D1Brush* b) { DrawDiskIcon(r, b); }});
            }
        }
    }
    if (prefs_.showTemp) {
        const std::wstring tempText = snap.hasCpuTemp
                                          ? std::format(L"{}°C", std::lround(snap.cpuTempCelsius))
                                          : L"--°C";
        items.push_back({tempText, tempBrush.Get(),
                         [this](const D2D1_RECT_F& r, ID2D1Brush* b) { DrawTempIcon(r, b); }});
    }
    if (prefs_.showNetwork) {
        items.push_back({FormatRateCompact(snap.downKbps, !horiz), downBrush.Get(),
                         [this](const D2D1_RECT_F& r, ID2D1Brush* b) { DrawArrowIcon(r, true, b); }});
        items.push_back({FormatRateCompact(snap.upKbps, !horiz), upBrush.Get(),
                         [this](const D2D1_RECT_F& r, ID2D1Brush* b) { DrawArrowIcon(r, false, b); }});
    }

    const float iconSize = static_cast<float>(Scale(12));
    const float iconGap = static_cast<float>(Scale(4));
    const float padX = static_cast<float>(Scale(8));

    if (horiz) {
        const float rowH = static_cast<float>(Scale(16));
        const float rowGap = static_cast<float>(Scale(2));
        const int rows = (items.size() > 1) ? 2 : 1;
        const float totalContentH = rowH * static_cast<float>(rows) +
                                    (rows > 1 ? rowGap : 0.0f);
        const float topY = (static_cast<float>(height) - totalContentH) * 0.5f;
        const float colW = static_cast<float>(Scale(prefs_.showDisk ? kColWidthDisk96 : kColWidthCompact96));

        for (std::size_t i = 0; i < items.size(); ++i) {
            const int col = static_cast<int>(i / 2);
            const int row = static_cast<int>(i % 2);
            const float x = padX + static_cast<float>(col) * colW;
            const float y = topY + static_cast<float>(row) * (rowH + rowGap);
            const float iconTop = y + (rowH - iconSize) * 0.5f;

            items[i].drawIcon(D2D1::RectF(x, iconTop, x + iconSize, iconTop + iconSize), items[i].brush);
            renderTarget_->DrawTextW(
                items[i].text.c_str(), static_cast<UINT32>(items[i].text.size()), textFormat_.Get(),
                D2D1::RectF(x + iconSize + iconGap, y, x + colW - static_cast<float>(Scale(2)), y + rowH),
                textBrush.Get());
        }
    } else {
        const float vIconSize = static_cast<float>(Scale(10));
        const float vIconGap = static_cast<float>(Scale(3));
        const float vPadX = static_cast<float>(Scale(4));
        const float rowH = static_cast<float>(Scale(18));
        const float topY = (static_cast<float>(height) - rowH * static_cast<float>(items.size())) * 0.5f;

        for (std::size_t i = 0; i < items.size(); ++i) {
            const float y = topY + rowH * static_cast<float>(i);
            const float iconTop = y + (rowH - vIconSize) * 0.5f;
            items[i].drawIcon(D2D1::RectF(vPadX, iconTop, vPadX + vIconSize, iconTop + vIconSize), items[i].brush);
            renderTarget_->DrawTextW(
                items[i].text.c_str(), static_cast<UINT32>(items[i].text.size()), verticalTextFormat_.Get(),
                D2D1::RectF(vPadX + vIconSize + vIconGap, y, static_cast<float>(width) - vPadX, y + rowH),
                textBrush.Get());
        }
    }

    const HRESULT hr = renderTarget_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        renderTarget_.Reset();
    }
    GdiFlush();

    HDC screenDC = GetDC(nullptr);
    POINT ptSrc{0, 0};
    SIZE sizeWnd{width, height};
    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(hwnd_, screenDC, nullptr, &sizeWnd, memDC_, &ptSrc, 0, &blend, ULW_ALPHA);
    ReleaseDC(nullptr, screenDC);
}

void BarWindow::ToggleFlyout()
{
    RECT barRect{};
    GetWindowRect(hwnd_, &barRect);
    flyout_.Toggle(barRect, edge_, dpi_, lightTheme_, stats_.Snapshot(), processStats_.Snapshot());
    Render();
}

void BarWindow::ShowContextMenu()
{
    HMENU menu = CreatePopupMenu();
    HMENU metricsSub = CreatePopupMenu();
    if (menu == nullptr || metricsSub == nullptr) {
        if (menu) DestroyMenu(menu);
        if (metricsSub) DestroyMenu(metricsSub);
        return;
    }

    AppendMenuW(metricsSub, MF_STRING | (prefs_.showCpu ? MF_CHECKED : MF_UNCHECKED),
                kMenuToggleCpuId, L"CPU (%)");
    AppendMenuW(metricsSub, MF_STRING | (prefs_.showRam ? MF_CHECKED : MF_UNCHECKED),
                kMenuToggleRamId, L"Memory / RAM (%)");
    AppendMenuW(metricsSub, MF_STRING | (prefs_.showDisk ? MF_CHECKED : MF_UNCHECKED),
                kMenuToggleDiskId, L"Disk (Free GB)");
    AppendMenuW(metricsSub, MF_STRING | (prefs_.showTemp ? MF_CHECKED : MF_UNCHECKED),
                kMenuToggleTempId, L"Temperature (°C)");
    AppendMenuW(metricsSub, MF_STRING | (prefs_.showNetwork ? MF_CHECKED : MF_UNCHECKED),
                kMenuToggleNetId, L"Network (Down / Up)");

    AppendMenuW(menu, MF_STRING, kMenuProcessesId, L"Processes (Top 5)...");
    AppendMenuW(menu, MF_STRING, kMenuPrefsId, L"Preferences...");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(metricsSub), L"Visible Metrics");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (prefs_.side == BarSide::Left ? MF_CHECKED : MF_UNCHECKED),
                kMenuSideLeftId, L"Dock Left");
    AppendMenuW(menu, MF_STRING | (prefs_.side == BarSide::Right ? MF_CHECKED : MF_UNCHECKED),
                kMenuSideRightId, L"Dock Right");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (IsAutoStartEnabled() ? MF_CHECKED : MF_UNCHECKED),
                kMenuAutoStartId, L"Start with Windows");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuExitId, L"Exit");

    POINT cursor{};
    GetCursorPos(&cursor);

    SetForegroundWindow(hwnd_);

    const UINT vertical = (edge_ == TaskbarEdge::Top) ? TPM_TOPALIGN : TPM_BOTTOMALIGN;
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | vertical, cursor.x, cursor.y, 0, hwnd_, nullptr);
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

LRESULT CALLBACK BarWindow::WndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    BarWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<BarWindow*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self != nullptr) {
            self->hwnd_ = hwnd;
        }
    } else {
        self = reinterpret_cast<BarWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self != nullptr) {
        return self->WndProc(hwnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT BarWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (g_taskbarCreatedMsg != 0 && msg == g_taskbarCreatedMsg) {
        Reposition(true);
        return 0;
    }

    switch (msg) {
        case WM_TIMER:
            if (wParam == kZOrderTimerId) {
                EnsureTopmost();
            } else if (wParam == kRepositionTimerId) {
                Reposition(false);
            } else if (wParam == kStatsTimerId) {
                const std::size_t prevDrives = stats_.Snapshot().drives.size();
                stats_.Update();
                processStats_.Update();
                UpdateTooltipText();
                flyout_.UpdateData(lightTheme_, stats_.Snapshot(), processStats_.Snapshot());
                if (stats_.Snapshot().drives.size() != prevDrives) {
                    Reposition(true);
                } else {
                    Render();
                }
            }
            return 0;

        case WM_DISPLAYCHANGE:
        case WM_DPICHANGED:
            Reposition(true);
            return 0;

        case WM_SETTINGCHANGE:
            RefreshTheme();
            Reposition(true);
            return 0;

        case WM_MOUSEMOVE:
            if (!trackingMouse_) {
                TRACKMOUSEEVENT tme{};
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = hwnd_;
                TrackMouseEvent(&tme);
                trackingMouse_ = true;
            }
            if (!hovered_) {
                hovered_ = true;
                Render();
            }
            return 0;

        case WM_MOUSELEAVE:
            trackingMouse_ = false;
            if (hovered_) {
                hovered_ = false;
                Render();
            }
            return 0;

        case WM_LBUTTONUP:
            ToggleFlyout();
            return 0;

        case WM_RBUTTONUP:
            ShowContextMenu();
            return 0;

        case WM_COMMAND: {
            AppPreferences next = prefs_;
            switch (LOWORD(wParam)) {
                case kMenuProcessesId:
                    ToggleFlyout();
                    return 0;
                case kMenuPrefsId:
                    prefs_.autoStart = IsAutoStartEnabled();
                    prefs_.classicContextMenu = IsClassicContextMenuEnabled();
                    prefsWindow_.Show(prefs_, dpi_);
                    return 0;
                case kMenuToggleCpuId:
                    next.showCpu = !next.showCpu;
                    ApplyPreferences(next);
                    return 0;
                case kMenuToggleRamId:
                    next.showRam = !next.showRam;
                    ApplyPreferences(next);
                    return 0;
                case kMenuToggleDiskId:
                    next.showDisk = !next.showDisk;
                    ApplyPreferences(next);
                    return 0;
                case kMenuToggleTempId:
                    next.showTemp = !next.showTemp;
                    ApplyPreferences(next);
                    return 0;
                case kMenuToggleNetId:
                    next.showNetwork = !next.showNetwork;
                    ApplyPreferences(next);
                    return 0;
                case kMenuSideLeftId:
                    next.side = BarSide::Left;
                    ApplyPreferences(next);
                    return 0;
                case kMenuSideRightId:
                    next.side = BarSide::Right;
                    ApplyPreferences(next);
                    return 0;
                case kMenuAutoStartId:
                    next.autoStart = !IsAutoStartEnabled();
                    ApplyPreferences(next);
                    return 0;
                case kMenuExitId:
                    exiting_ = true;
                    DestroyWindow(hwnd);
                    return 0;
                default:
                    break;
            }
            return 0;
        }

        case WM_PAINT:
            ValidateRect(hwnd, nullptr);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, kZOrderTimerId);
            KillTimer(hwnd, kRepositionTimerId);
            KillTimer(hwnd, kStatsTimerId);
            ReleaseBitmap();
            renderTarget_.Reset();
            tooltipHwnd_ = nullptr;
            hwnd_ = nullptr;
            if (exiting_) {
                PostQuitMessage(0);
            } else if (watcherHwnd_ != nullptr) {
                SetTimer(watcherHwnd_, kRecreateTimerId, kRecreateIntervalMs, nullptr);
            }
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
