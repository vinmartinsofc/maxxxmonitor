// Janela do MyBar: pequena, sem borda, sempre no topo, encaixada na taskbar.
#pragma once

#include <string>

#include <windows.h>

#include "system_stats.h"
#include "taskbar.h"

// Lado da taskbar em que o MyBar fica.
// Taskbar horizontal (baixo/topo): Left = canto esquerdo, Right = junto ao relógio.
// Taskbar vertical (esquerda/direita): Left = parte de cima, Right = parte de baixo.
enum class BarSide { Left, Right };

class BarWindow {
public:
    explicit BarWindow(BarSide side) : side_(side) {}

    bool Create(HINSTANCE instance);
    void Show();

private:
    static LRESULT CALLBACK WndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void Reposition();       // recalcula posição/tamanho e reafirma "sempre no topo"
    void Paint();            // desenha o conteúdo
    void ShowContextMenu();  // menu do clique direito (Sair)
    std::wstring BuildText() const;  // texto com os valores atuais
    int Scale(int pixelsAt96Dpi) const;

    HWND hwnd_ = nullptr;
    BarSide side_;
    TaskbarEdge edge_ = TaskbarEdge::Bottom;
    UINT dpi_ = 96;
    SystemStats stats_;
};
