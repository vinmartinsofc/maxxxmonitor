#include "prefs_window.h"

namespace {

constexpr wchar_t kPrefsClassName[] = L"MaXXXMonitorPrefsClass";

constexpr int kIdChkCpu = 2001;
constexpr int kIdChkRam = 2002;
constexpr int kIdChkDisk = 2003;
constexpr int kIdChkTemp = 2004;
constexpr int kIdChkNet = 2005;
constexpr int kIdChkRight = 2006;
constexpr int kIdChkAutoStart = 2007;
constexpr int kIdBtnClose = 2008;
constexpr int kIdChkClassicMenu = 2009;

}  // namespace

PrefsWindow::~PrefsWindow()
{
    if (font_ != nullptr) {
        DeleteObject(font_);
    }
    if (hwnd_ != nullptr) {
        DestroyWindow(hwnd_);
    }
}

bool PrefsWindow::Create(HINSTANCE instance, ChangeCallback onChange)
{
    onChange_ = std::move(onChange);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProcStatic;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = kPrefsClassName;
    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    hwnd_ = CreateWindowExW(
        WS_EX_TOPMOST,
        kPrefsClassName,
        L"MaXXXMonitor Preferences",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        CW_USEDEFAULT, CW_USEDEFAULT, 320, 310,
        nullptr, nullptr, instance, this);
    if (hwnd_ == nullptr) {
        return false;
    }

    font_ = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");

    auto makeCheck = [&](const wchar_t* label, int y, int id) -> HWND {
        HWND h = CreateWindowExW(
            0, L"BUTTON", label,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
            20, y, 265, 24,
            hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
        if (font_ != nullptr) {
            SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
        }
        return h;
    };

    HWND lblMetrics = CreateWindowExW(
        0, L"STATIC", L"Taskbar Metrics:",
        WS_CHILD | WS_VISIBLE,
        20, 14, 265, 20, hwnd_, nullptr, instance, nullptr);
    if (font_ != nullptr) {
        SendMessageW(lblMetrics, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
    }

    chkCpu_ = makeCheck(L"CPU usage (%)", 40, kIdChkCpu);
    chkRam_ = makeCheck(L"Memory / RAM usage (%)", 68, kIdChkRam);
    chkDisk_ = makeCheck(L"Disk free space (GB)", 96, kIdChkDisk);
    chkTemp_ = makeCheck(L"CPU Temperature (°C)", 124, kIdChkTemp);
    chkNet_ = makeCheck(L"Network speed (Download / Upload)", 152, kIdChkNet);

    chkRight_ = makeCheck(L"Dock on right side of taskbar", 190, kIdChkRight);
    chkAutoStart_ = makeCheck(L"Start with Windows", 218, kIdChkAutoStart);
    chkClassicMenu_ = makeCheck(L"Classic Windows 10 context menu", 246, kIdChkClassicMenu);

    btnClose_ = CreateWindowExW(
        0, L"BUTTON", L"Close",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
        200, 280, 85, 28,
        hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdBtnClose)), instance, nullptr);
    if (font_ != nullptr) {
        SendMessageW(btnClose_, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
    }

    // Resize client area cleanly to fit all controls.
    RECT rc{0, 0, 305, 322};
    AdjustWindowRectEx(&rc, GetWindowLongW(hwnd_, GWL_STYLE), FALSE, GetWindowLongW(hwnd_, GWL_EXSTYLE));
    SetWindowPos(hwnd_, nullptr, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

    return true;
}

void PrefsWindow::Show(const AppPreferences& current, UINT dpi)
{
    (void)dpi;
    prefs_ = current;
    SyncControlsFromPrefs();

    RECT rc{};
    GetWindowRect(hwnd_, &rc);
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;

    POINT cursor{};
    GetCursorPos(&cursor);
    HMONITOR mon = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(mon, &mi)) {
        const RECT& work = mi.rcWork;
        const int x = work.left + ((work.right - work.left) - w) / 2;
        const int y = work.top + ((work.bottom - work.top) - h) / 2;
        SetWindowPos(hwnd_, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE);
    }

    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
}

void PrefsWindow::SyncControlsFromPrefs()
{
    auto setChk = [](HWND h, bool checked) {
        SendMessageW(h, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
    };
    setChk(chkCpu_, prefs_.showCpu);
    setChk(chkRam_, prefs_.showRam);
    setChk(chkDisk_, prefs_.showDisk);
    setChk(chkTemp_, prefs_.showTemp);
    setChk(chkNet_, prefs_.showNetwork);
    setChk(chkRight_, prefs_.side == BarSide::Right);
    setChk(chkAutoStart_, prefs_.autoStart);
    setChk(chkClassicMenu_, prefs_.classicContextMenu);
}

void PrefsWindow::ReadPrefsFromControls()
{
    auto isChk = [](HWND h) -> bool {
        return SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED;
    };
    prefs_.showCpu = isChk(chkCpu_);
    prefs_.showRam = isChk(chkRam_);
    prefs_.showDisk = isChk(chkDisk_);
    prefs_.showTemp = isChk(chkTemp_);
    prefs_.showNetwork = isChk(chkNet_);

    // Ensure at least one metric remains visible so the bar never becomes empty.
    if (!prefs_.showCpu && !prefs_.showRam && !prefs_.showDisk &&
        !prefs_.showTemp && !prefs_.showNetwork) {
        prefs_.showCpu = true;
        SendMessageW(chkCpu_, BM_SETCHECK, BST_CHECKED, 0);
    }

    prefs_.side = isChk(chkRight_) ? BarSide::Right : BarSide::Left;
    prefs_.autoStart = isChk(chkAutoStart_);
    prefs_.classicContextMenu = isChk(chkClassicMenu_);
}

LRESULT CALLBACK PrefsWindow::WndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    PrefsWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<PrefsWindow*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self != nullptr) {
            self->hwnd_ = hwnd;
        }
    } else {
        self = reinterpret_cast<PrefsWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self != nullptr) {
        return self->WndProc(hwnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT PrefsWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            if (id == kIdBtnClose) {
                ShowWindow(hwnd, SW_HIDE);
                return 0;
            }
            if (((id >= kIdChkCpu && id <= kIdChkAutoStart) || id == kIdChkClassicMenu) &&
                HIWORD(wParam) == BN_CLICKED) {
                ReadPrefsFromControls();
                if (onChange_) {
                    onChange_(prefs_);
                }
                return 0;
            }
            break;
        }

        case WM_CLOSE:
            ShowWindow(hwnd, SW_HIDE);
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
