#include "bar_window.h"

#include <cmath>
#include <format>

namespace {

constexpr wchar_t kClassName[] = L"MyBarWindowClass";
constexpr UINT_PTR kRepositionTimerId = 1;
constexpr UINT kRepositionIntervalMs = 1000;
constexpr UINT_PTR kStatsTimerId = 2;
constexpr UINT kStatsIntervalMs = 1000;
constexpr UINT kMenuExitId = 1001;

// Tamanho da janela ao longo da taskbar, em pixels a 96 DPI (100% de escala).
constexpr int kBarLength = 170;       // taskbar horizontal: largura
constexpr int kBarLengthTall = 80;    // taskbar vertical: altura

UINT g_taskbarCreatedMsg = 0;  // mensagem enviada pelo Windows quando o Explorer reinicia

bool IsHorizontal(TaskbarEdge edge)
{
    return edge == TaskbarEdge::Bottom || edge == TaskbarEdge::Top;
}

}  // namespace

int BarWindow::Scale(int pixelsAt96Dpi) const
{
    return MulDiv(pixelsAt96Dpi, static_cast<int>(dpi_), 96);
}

bool BarWindow::Create(HINSTANCE instance)
{
    g_taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProcStatic;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    if (RegisterClassExW(&wc) == 0) {
        return false;
    }

    // TOOLWINDOW: não aparece na taskbar nem no Alt+Tab
    // TOPMOST:    fica acima das outras janelas
    // NOACTIVATE: clicar nela não tira o foco do programa que você está usando
    hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
                            kClassName, L"MyBar", WS_POPUP,
                            0, 0, 100, 30,
                            nullptr, nullptr, instance, this);
    if (hwnd_ == nullptr) {
        return false;
    }

    Reposition();
    return true;
}

void BarWindow::Show()
{
    stats_.Update();  // primeira leitura: serve de ponto de partida para CPU e rede
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    SetTimer(hwnd_, kRepositionTimerId, kRepositionIntervalMs, nullptr);
    SetTimer(hwnd_, kStatsTimerId, kStatsIntervalMs, nullptr);
}

void BarWindow::Reposition()
{
    TaskbarInfo info;
    if (!GetTaskbarInfo(info)) {
        return;  // taskbar indisponível agora; tentamos de novo no próximo ciclo
    }

    edge_ = info.edge;
    dpi_ = GetDpiForWindow(hwnd_);

    int x = 0, y = 0, w = 0, h = 0;

    if (IsHorizontal(edge_)) {
        // Taskbar embaixo ou em cima: a janela tem a altura da taskbar.
        w = Scale(kBarLength);
        h = info.rect.bottom - info.rect.top;
        y = info.rect.top;
        if (side_ == BarSide::Left) {
            x = info.rect.left;
        } else {
            const LONG rightLimit = info.hasTrayNotify ? info.trayNotify.left : info.rect.right;
            x = rightLimit - w;
        }
    } else {
        // Taskbar na esquerda ou na direita: a janela tem a largura da taskbar.
        w = info.rect.right - info.rect.left;
        h = Scale(kBarLengthTall);
        x = info.rect.left;
        if (side_ == BarSide::Left) {
            y = info.rect.top;
        } else {
            const LONG bottomLimit = info.hasTrayNotify ? info.trayNotify.top : info.rect.bottom;
            y = bottomLimit - h;
        }
    }

    // HWND_TOPMOST de novo a cada ciclo: a taskbar também é "sempre no topo"
    // e pode acabar cobrindo a nossa janela.
    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

std::wstring BarWindow::BuildText() const
{
    const SystemSnapshot& snap = stats_.Snapshot();
    const long cpu = std::lround(snap.cpuPercent);
    const long ram = std::lround(snap.ramPercent);
    const long down = std::lround(snap.downKbps);
    const long up = std::lround(snap.upKbps);

    // \u2193 = seta para baixo (download), \u2191 = seta para cima (upload)
    if (IsHorizontal(edge_)) {
        return std::format(L"CPU {}%  RAM {}%\n\u2193 {}  \u2191 {} Kb/s", cpu, ram, down, up);
    }
    return std::format(L"CPU {}%\nRAM {}%\n\u2193 {}\n\u2191 {}", cpu, ram, down, up);
}

void BarWindow::Paint()
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd_, &ps);

    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const int width = rc.right - rc.left;
    const int height = rc.bottom - rc.top;

    // Desenha num bitmap em memória e copia de uma vez: evita piscar a cada atualização.
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bitmap = CreateCompatibleBitmap(hdc, width, height);
    HGDIOBJ oldBitmap = SelectObject(mem, bitmap);

    // Fundo escuro provisório (cores e tema claro/escuro entram na etapa 4)
    HBRUSH background = CreateSolidBrush(RGB(24, 24, 28));
    FillRect(mem, &rc, background);
    DeleteObject(background);

    HFONT font = CreateFontW(-Scale(12), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(mem, font);
    SetBkMode(mem, TRANSPARENT);
    SetTextColor(mem, RGB(0, 229, 255));

    const std::wstring text = BuildText();

    // DT_VCENTER só funciona com uma linha; para várias linhas, medimos a altura
    // do texto e centralizamos "na mão".
    RECT measure = rc;
    DrawTextW(mem, text.c_str(), -1, &measure, DT_CENTER | DT_NOPREFIX | DT_CALCRECT);
    const int textHeight = measure.bottom - measure.top;

    RECT target = rc;
    target.top = rc.top + (height - textHeight) / 2;
    target.bottom = target.top + textHeight;
    DrawTextW(mem, text.c_str(), -1, &target, DT_CENTER | DT_NOPREFIX);

    BitBlt(hdc, 0, 0, width, height, mem, 0, 0, SRCCOPY);

    SelectObject(mem, oldFont);
    DeleteObject(font);
    SelectObject(mem, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(mem);
    EndPaint(hwnd_, &ps);
}

void BarWindow::ShowContextMenu()
{
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        return;
    }
    AppendMenuW(menu, MF_STRING, kMenuExitId, L"Sair");

    POINT cursor{};
    GetCursorPos(&cursor);

    // Necessário para o menu fechar quando você clica fora dele.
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
    // O Explorer reiniciou: a taskbar foi recriada, então reposicionamos.
    if (g_taskbarCreatedMsg != 0 && msg == g_taskbarCreatedMsg) {
        Reposition();
        return 0;
    }

    switch (msg) {
        case WM_TIMER:
            if (wParam == kRepositionTimerId) {
                Reposition();
            } else if (wParam == kStatsTimerId) {
                stats_.Update();
                InvalidateRect(hwnd_, nullptr, FALSE);  // pede para redesenhar com os novos valores
            }
            return 0;

        case WM_DISPLAYCHANGE:   // resolução mudou
        case WM_DPICHANGED:      // escala (DPI) mudou
        case WM_SETTINGCHANGE:   // taskbar mudou de lado/tamanho
            Reposition();
            return 0;

        case WM_ERASEBKGND:
            return 1;  // o fundo é desenhado em Paint(), evita piscar

        case WM_PAINT:
            Paint();
            return 0;

        case WM_RBUTTONUP:
            ShowContextMenu();
            return 0;

        case WM_COMMAND:
            if (LOWORD(wParam) == kMenuExitId) {
                DestroyWindow(hwnd);
            }
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, kRepositionTimerId);
            KillTimer(hwnd, kStatsTimerId);
            PostQuitMessage(0);
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
