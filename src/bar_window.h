// Transparent, borderless, always-on-top MaXXXMonitor window docked to the taskbar.
#pragma once

#include <string>

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include "flyout_window.h"
#include "prefs_window.h"
#include "process_stats.h"
#include "system_stats.h"
#include "taskbar.h"

class BarWindow {
public:
    BarWindow() = default;
    ~BarWindow();

    bool Create(HINSTANCE instance);
    void Show();

private:
    static LRESULT CALLBACK WndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK WatcherWndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static void CALLBACK WinEventProcStatic(HWINEVENTHOOK hook, DWORD event, HWND hwnd,
                                            LONG idObject, LONG idChild,
                                            DWORD eventThread, DWORD eventTime);
    LRESULT WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    bool CreateBarHwnd();
    void AttachToTaskbar(HWND tray);
    void DetachFromTaskbar();
    void EnsureBarAlive();

    void Reposition(bool forceRender = false);
    void EnsureTopmost();
    void RefreshTheme();
    void LoadSettings();
    void SaveSettings();
    bool IsAutoStartEnabled() const;
    void SetAutoStartEnabled(bool enable);
    bool IsClassicContextMenuEnabled() const;
    void SetClassicContextMenuEnabled(bool enable);
    void ApplyPreferences(const AppPreferences& next);

    void Render();
    bool EnsureD2D();
    bool EnsureBitmap(int width, int height);
    void ReleaseBitmap();
    void InitTooltip(HINSTANCE instance);
    void UpdateTooltipText();
    void ShowContextMenu();
    void ToggleFlyout();
    int Scale(int pixelsAt96Dpi) const;
    int CountVisibleItems() const;

    // Vector icons drawn with Direct2D
    void DrawCpuIcon(const D2D1_RECT_F& box, ID2D1Brush* brush);
    void DrawRamIcon(const D2D1_RECT_F& box, ID2D1Brush* brush);
    void DrawDiskIcon(const D2D1_RECT_F& box, ID2D1Brush* brush);
    void DrawTempIcon(const D2D1_RECT_F& box, ID2D1Brush* brush);
    void DrawArrowIcon(const D2D1_RECT_F& box, bool down, ID2D1Brush* brush);

    HINSTANCE instance_ = nullptr;
    HWND watcherHwnd_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND tooltipHwnd_ = nullptr;
    HWINEVENTHOOK fgHook_ = nullptr;
    HWINEVENTHOOK capHook_ = nullptr;
    AppPreferences prefs_{};
    TaskbarEdge edge_ = TaskbarEdge::Bottom;
    UINT dpi_ = 96;
    bool lightTheme_ = false;
    bool hovered_ = false;
    bool trackingMouse_ = false;
    bool exiting_ = false;

    int lastX_ = 0;
    int lastY_ = 0;
    int lastW_ = 0;
    int lastH_ = 0;

    HDC memDC_ = nullptr;
    HBITMAP dib_ = nullptr;
    HGDIOBJ oldBmp_ = nullptr;
    int dibW_ = 0;
    int dibH_ = 0;

    SystemStats stats_;
    ProcessStats processStats_;
    FlyoutWindow flyout_;
    PrefsWindow prefsWindow_;
    std::wstring lastTooltipText_;

    Microsoft::WRL::ComPtr<ID2D1Factory> d2dFactory_;
    Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> renderTarget_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwriteFactory_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> textFormat_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> verticalTextFormat_;
};
