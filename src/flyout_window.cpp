#include "flyout_window.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace {

constexpr wchar_t kFlyoutClassName[] = L"MaXXXMonitorFlyoutClass";
constexpr int kFlyoutWidth96 = 340;
constexpr int kFlyoutHeight96 = 460;
constexpr int kMargin96 = 8;

std::wstring FormatBytes(std::uint64_t bytes)
{
    const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
    if (mb >= 1024.0) {
        return std::format(L"{:.1f} GB", mb / 1024.0);
    }
    return std::format(L"{:.0f} MB", mb);
}

std::wstring FormatRate(double kbps)
{
    if (kbps >= 1000.0) {
        return std::format(L"{:.1f} Mb/s", kbps / 1000.0);
    }
    return std::format(L"{:.0f} Kb/s", kbps);
}

}  // namespace

FlyoutWindow::~FlyoutWindow()
{
    ReleaseBitmap();
    if (hwnd_ != nullptr) {
        DestroyWindow(hwnd_);
    }
}

int FlyoutWindow::Scale(int px96) const
{
    return MulDiv(px96, static_cast<int>(dpi_), 96);
}

void FlyoutWindow::ReleaseBitmap()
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

bool FlyoutWindow::EnsureBitmap(int width, int height)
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
    bmi.bmiHeader.biHeight = -height;  // top-down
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

bool FlyoutWindow::Create(HINSTANCE instance)
{
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProcStatic;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kFlyoutClassName;
    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    hwnd_ = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED,
        kFlyoutClassName, L"MaXXXMonitor Processes", WS_POPUP,
        0, 0, kFlyoutWidth96, kFlyoutHeight96,
        nullptr, nullptr, instance, this);
    return hwnd_ != nullptr;
}

bool FlyoutWindow::IsVisible() const
{
    return hwnd_ != nullptr && IsWindowVisible(hwnd_) != FALSE;
}

void FlyoutWindow::Hide()
{
    if (hwnd_ != nullptr && IsWindowVisible(hwnd_)) {
        ShowWindow(hwnd_, SW_HIDE);
    }
}

void FlyoutWindow::Toggle(const RECT& anchorRect, TaskbarEdge edge, UINT dpi, bool lightTheme,
                          const SystemSnapshot& sys, const ProcessSnapshot& procs)
{
    if (IsVisible()) {
        Hide();
        return;
    }

    if (dpi_ != dpi) {
        dpi_ = dpi;
        titleFormat_.Reset();
    }
    lightTheme_ = lightTheme;
    sys_ = sys;
    procs_ = procs;

    const int w = Scale(kFlyoutWidth96);
    const int h = Scale(kFlyoutHeight96);
    const int gap = Scale(kMargin96);

    int x = anchorRect.left;
    int y = anchorRect.top - h - gap;

    switch (edge) {
        case TaskbarEdge::Bottom:
            x = anchorRect.right - w;
            y = anchorRect.top - h - gap;
            break;
        case TaskbarEdge::Top:
            x = anchorRect.right - w;
            y = anchorRect.bottom + gap;
            break;
        case TaskbarEdge::Left:
            x = anchorRect.right + gap;
            y = anchorRect.bottom - h;
            break;
        case TaskbarEdge::Right:
            x = anchorRect.left - w - gap;
            y = anchorRect.bottom - h;
            break;
    }

    // Keep the flyout within the monitor's work area.
    HMONITOR mon = MonitorFromRect(&anchorRect, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(mon, &mi)) {
        const RECT& work = mi.rcWork;
        x = std::clamp(x, static_cast<int>(work.left) + gap, static_cast<int>(work.right) - w - gap);
        y = std::clamp(y, static_cast<int>(work.top) + gap, static_cast<int>(work.bottom) - h - gap);
    }

    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
    Render();
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
}

void FlyoutWindow::UpdateData(bool lightTheme, const SystemSnapshot& sys, const ProcessSnapshot& procs)
{
    lightTheme_ = lightTheme;
    sys_ = sys;
    procs_ = procs;
    if (IsVisible()) {
        Render();
    }
}

bool FlyoutWindow::EnsureD2D()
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
    if (!titleFormat_) {
        const float dpiScale = static_cast<float>(dpi_) / 96.0f;
        dwriteFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                         DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                         13.0f * dpiScale, L"en-US", titleFormat_.GetAddressOf());
        dwriteFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                         DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                         11.0f * dpiScale, L"en-US", sectionFormat_.GetAddressOf());
        dwriteFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                         DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                         11.5f * dpiScale, L"en-US", rowFormat_.GetAddressOf());
        dwriteFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                         DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                         11.5f * dpiScale, L"en-US", rowRightFormat_.GetAddressOf());
        dwriteFactory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                         DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                         10.0f * dpiScale, L"en-US", hintFormat_.GetAddressOf());

        if (rowFormat_) {
            DWRITE_TRIMMING trim{};
            trim.granularity = DWRITE_TRIMMING_GRANULARITY_CHARACTER;
            rowFormat_->SetTrimming(&trim, nullptr);
            rowFormat_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
        if (rowRightFormat_) {
            rowRightFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
    }
    return titleFormat_ != nullptr && sectionFormat_ != nullptr &&
           rowFormat_ != nullptr && rowRightFormat_ != nullptr && hintFormat_ != nullptr;
}

void FlyoutWindow::Render()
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
    renderTarget_->Clear(D2D1::ColorF(0, 0, 0, 0));

    const D2D1_COLOR_F bgColor = lightTheme_
                                     ? D2D1::ColorF(0.96f, 0.96f, 0.98f, 0.96f)
                                     : D2D1::ColorF(0.11f, 0.12f, 0.14f, 0.96f);
    const D2D1_COLOR_F borderColor = lightTheme_
                                         ? D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.14f)
                                         : D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.14f);
    const D2D1_COLOR_F textColor = lightTheme_
                                       ? D2D1::ColorF(0.10f, 0.10f, 0.12f, 1.0f)
                                       : D2D1::ColorF(0.94f, 0.95f, 0.97f, 1.0f);
    const D2D1_COLOR_F mutedColor = lightTheme_
                                        ? D2D1::ColorF(0.40f, 0.42f, 0.46f, 1.0f)
                                        : D2D1::ColorF(0.62f, 0.65f, 0.70f, 1.0f);
    const D2D1_COLOR_F accentCpu = lightTheme_
                                       ? D2D1::ColorF(0.00f, 0.47f, 0.78f, 1.0f)
                                       : D2D1::ColorF(0.00f, 0.85f, 1.00f, 1.0f);
    const D2D1_COLOR_F accentRam = lightTheme_
                                       ? D2D1::ColorF(0.08f, 0.55f, 0.30f, 1.0f)
                                       : D2D1::ColorF(0.30f, 0.88f, 0.52f, 1.0f);

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> bgBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> borderBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> textBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> mutedBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> cpuBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> ramBrush;

    renderTarget_->CreateSolidColorBrush(bgColor, bgBrush.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(borderColor, borderBrush.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(textColor, textBrush.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(mutedColor, mutedBrush.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(accentCpu, cpuBrush.GetAddressOf());
    renderTarget_->CreateSolidColorBrush(accentRam, ramBrush.GetAddressOf());

    const float pad = static_cast<float>(Scale(14));
    const float radius = static_cast<float>(Scale(10));
    const D2D1_ROUNDED_RECT card = D2D1::RoundedRect(
        D2D1::RectF(0.5f, 0.5f, static_cast<float>(width) - 0.5f, static_cast<float>(height) - 0.5f),
        radius, radius);

    renderTarget_->FillRoundedRectangle(card, bgBrush.Get());
    renderTarget_->DrawRoundedRectangle(card, borderBrush.Get(), 1.0f);

    float y = static_cast<float>(Scale(12));
    const float contentW = static_cast<float>(width) - pad * 2.0f;

    // Header
    const std::wstring title = L"MaXXXMonitor";
    renderTarget_->DrawTextW(title.c_str(), static_cast<UINT32>(title.size()), titleFormat_.Get(),
                             D2D1::RectF(pad, y, pad + contentW, y + Scale(20)), textBrush.Get());
    y += Scale(20);

    const double ramUsedGb = static_cast<double>(sys_.ramUsedBytes) / (1024.0 * 1024.0 * 1024.0);
    const double ramTotalGb = static_cast<double>(sys_.ramTotalBytes) / (1024.0 * 1024.0 * 1024.0);
    const std::wstring tempText = sys_.hasCpuTemp
                                      ? std::format(L"{}°C", std::lround(sys_.cpuTempCelsius))
                                      : L"N/A";
    const std::wstring summary1 = std::format(
        L"CPU {}%  •  RAM {:.1f}/{:.1f} GB  •  Temp {}",
        std::lround(sys_.cpuPercent), ramUsedGb, ramTotalGb, tempText);
    renderTarget_->DrawTextW(summary1.c_str(), static_cast<UINT32>(summary1.size()), hintFormat_.Get(),
                             D2D1::RectF(pad, y, pad + contentW, y + Scale(15)), mutedBrush.Get());
    y += Scale(15);

    const std::wstring summary2 = std::format(
        L"Network: ↓ {}  •  ↑ {}",
        FormatRate(sys_.downKbps), FormatRate(sys_.upKbps));
    renderTarget_->DrawTextW(summary2.c_str(), static_cast<UINT32>(summary2.size()), hintFormat_.Get(),
                             D2D1::RectF(pad, y, pad + contentW, y + Scale(15)), mutedBrush.Get());
    y += Scale(20);

    // Divider
    renderTarget_->DrawLine(D2D1::Point2F(pad, y), D2D1::Point2F(pad + contentW, y), borderBrush.Get(), 1.0f);
    y += Scale(8);

    const float valColW = static_cast<float>(Scale(72));
    const float nameColW = contentW - valColW - static_cast<float>(Scale(6));
    const float rowH = static_cast<float>(Scale(20));

    // Top CPU section
    const std::wstring cpuHeader = L"TOP CPU";
    renderTarget_->DrawTextW(cpuHeader.c_str(), static_cast<UINT32>(cpuHeader.size()), sectionFormat_.Get(),
                             D2D1::RectF(pad, y, pad + contentW, y + Scale(18)), cpuBrush.Get());
    y += Scale(18);

    for (std::size_t i = 0; i < 5; ++i) {
        if (i < procs_.topCpu.size()) {
            const auto& p = procs_.topCpu[i];
            const std::wstring val = std::format(L"{:.1f}%", p.cpuPercent);
            renderTarget_->DrawTextW(p.name.c_str(), static_cast<UINT32>(p.name.size()), rowFormat_.Get(),
                                     D2D1::RectF(pad, y, pad + nameColW, y + rowH), textBrush.Get());
            renderTarget_->DrawTextW(val.c_str(), static_cast<UINT32>(val.size()), rowRightFormat_.Get(),
                                     D2D1::RectF(pad + nameColW, y, pad + contentW, y + rowH), cpuBrush.Get());
        }
        y += rowH;
    }

    y += Scale(8);

    // Top RAM section
    const std::wstring ramHeader = L"TOP MEMORY (RAM)";
    renderTarget_->DrawTextW(ramHeader.c_str(), static_cast<UINT32>(ramHeader.size()), sectionFormat_.Get(),
                             D2D1::RectF(pad, y, pad + contentW, y + Scale(18)), ramBrush.Get());
    y += Scale(18);

    for (std::size_t i = 0; i < 5; ++i) {
        if (i < procs_.topRam.size()) {
            const auto& p = procs_.topRam[i];
            const std::wstring val = FormatBytes(p.memoryBytes);
            renderTarget_->DrawTextW(p.name.c_str(), static_cast<UINT32>(p.name.size()), rowFormat_.Get(),
                                     D2D1::RectF(pad, y, pad + nameColW, y + rowH), textBrush.Get());
            renderTarget_->DrawTextW(val.c_str(), static_cast<UINT32>(val.size()), rowRightFormat_.Get(),
                                     D2D1::RectF(pad + nameColW, y, pad + contentW, y + rowH), ramBrush.Get());
        }
        y += rowH;
    }

    y += Scale(8);

    // Disks section (individual drives with technology, free space, and total size)
    const std::wstring disksHeader = L"DISKS (FREE / TOTAL)";
    renderTarget_->DrawTextW(disksHeader.c_str(), static_cast<UINT32>(disksHeader.size()), sectionFormat_.Get(),
                             D2D1::RectF(pad, y, pad + contentW, y + Scale(18)), cpuBrush.Get());
    y += Scale(18);

    const float diskValW = static_cast<float>(Scale(135));
    const float diskNameW = contentW - diskValW - static_cast<float>(Scale(6));
    const std::size_t maxDrives = std::min<std::size_t>(4, sys_.drives.size());
    for (std::size_t i = 0; i < maxDrives; ++i) {
        const auto& d = sys_.drives[i];
        const std::wstring label = d.mediaType.empty()
                                       ? d.letter
                                       : std::format(L"{} ({})", d.letter, d.mediaType);
        const double freeGb = static_cast<double>(d.freeBytes) / (1024.0 * 1024.0 * 1024.0);
        const double totalGb = static_cast<double>(d.totalBytes) / (1024.0 * 1024.0 * 1024.0);
        const std::wstring val = std::format(L"{:.0f} / {:.0f} GB free", freeGb, totalGb);
        renderTarget_->DrawTextW(label.c_str(), static_cast<UINT32>(label.size()), rowFormat_.Get(),
                                 D2D1::RectF(pad, y, pad + diskNameW, y + rowH), textBrush.Get());
        renderTarget_->DrawTextW(val.c_str(), static_cast<UINT32>(val.size()), rowRightFormat_.Get(),
                                 D2D1::RectF(pad + diskNameW, y, pad + contentW, y + rowH), mutedBrush.Get());
        y += rowH;
    }

    // Footer hint
    const std::wstring hint = L"Click outside to close • Right-click bar for options";
    renderTarget_->DrawTextW(hint.c_str(), static_cast<UINT32>(hint.size()), hintFormat_.Get(),
                             D2D1::RectF(pad, static_cast<float>(height - Scale(22)), pad + contentW,
                                         static_cast<float>(height - Scale(6))),
                             mutedBrush.Get());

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

LRESULT CALLBACK FlyoutWindow::WndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    FlyoutWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<FlyoutWindow*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self != nullptr) {
            self->hwnd_ = hwnd;
        }
    } else {
        self = reinterpret_cast<FlyoutWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self != nullptr) {
        return self->WndProc(hwnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT FlyoutWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE) {
                Hide();
            }
            return 0;

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                Hide();
            }
            return 0;

        case WM_PAINT:
            ValidateRect(hwnd, nullptr);
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
