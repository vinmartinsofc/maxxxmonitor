// MyBar - ponto de entrada.

#include <windows.h>

#include "bar_window.h"

// Lado em que o MyBar fica na taskbar (por enquanto fixo no código;
// a escolha pela interface entra na etapa 5).
constexpr BarSide kBarSide = BarSide::Right;

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    // Sem isso o Windows "estica" a janela em telas com escala diferente de 100%
    // e as medidas da taskbar ficam erradas.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    BarWindow bar(kBarSide);
    if (!bar.Create(instance)) {
        MessageBoxW(nullptr, L"Não foi possível criar a janela do MyBar.", L"MyBar",
                    MB_OK | MB_ICONERROR);
        return 1;
    }
    bar.Show();

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}
