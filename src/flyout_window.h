// Floating flyout panel shown when left-clicking the MaXXXMonitor bar.
// Displays system summary and Top 5 processes by CPU and RAM.
#pragma once

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include "process_stats.h"
#include "system_stats.h"
#include "taskbar.h"

class FlyoutWindow {
public:
    FlyoutWindow() = default;
    ~FlyoutWindow();
    FlyoutWindow(const FlyoutWindow&) = delete;
    FlyoutWindow& operator=(const FlyoutWindow&) = delete;

    bool Create(HINSTANCE instance);
    void Toggle(const RECT& anchorRect, TaskbarEdge edge, UINT dpi, bool lightTheme,
                const SystemSnapshot& sys, const ProcessSnapshot& procs);
    void Hide();
    bool IsVisible() const;

    void UpdateData(bool lightTheme, const SystemSnapshot& sys, const ProcessSnapshot& procs);

private:
    static LRESULT CALLBACK WndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    bool EnsureD2D();
    bool EnsureBitmap(int width, int height);
    void ReleaseBitmap();
    void Render();
    int Scale(int px96) const;

    HWND hwnd_ = nullptr;
    UINT dpi_ = 96;
    bool lightTheme_ = false;
    SystemSnapshot sys_{};
    ProcessSnapshot procs_{};

    HDC memDC_ = nullptr;
    HBITMAP dib_ = nullptr;
    HGDIOBJ oldBmp_ = nullptr;
    int dibW_ = 0;
    int dibH_ = 0;

    Microsoft::WRL::ComPtr<ID2D1Factory> d2dFactory_;
    Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> renderTarget_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwriteFactory_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> titleFormat_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> sectionFormat_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> rowFormat_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> rowRightFormat_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> hintFormat_;
};
