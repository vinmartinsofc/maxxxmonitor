// Native Win32 Preferences window with checkboxes for taskbar metrics and behavior.
#pragma once

#include <functional>
#include <windows.h>

enum class BarSide { Left, Right };

struct AppPreferences {
    bool showCpu = true;
    bool showRam = true;
    bool showDisk = true;
    bool showTemp = true;
    bool showNetwork = true;
    BarSide side = BarSide::Right;
    bool autoStart = false;
    bool classicContextMenu = false;
};

class PrefsWindow {
public:
    using ChangeCallback = std::function<void(const AppPreferences&)>;

    PrefsWindow() = default;
    ~PrefsWindow();
    PrefsWindow(const PrefsWindow&) = delete;
    PrefsWindow& operator=(const PrefsWindow&) = delete;

    bool Create(HINSTANCE instance, ChangeCallback onChange);
    void Show(const AppPreferences& current, UINT dpi);

private:
    static LRESULT CALLBACK WndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void SyncControlsFromPrefs();
    void ReadPrefsFromControls();

    HWND hwnd_ = nullptr;
    HFONT font_ = nullptr;
    AppPreferences prefs_{};
    ChangeCallback onChange_;

    HWND chkCpu_ = nullptr;
    HWND chkRam_ = nullptr;
    HWND chkDisk_ = nullptr;
    HWND chkTemp_ = nullptr;
    HWND chkNet_ = nullptr;
    HWND chkRight_ = nullptr;
    HWND chkAutoStart_ = nullptr;
    HWND chkClassicMenu_ = nullptr;
    HWND btnClose_ = nullptr;
};
