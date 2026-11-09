// Leitura da posição e do tamanho da taskbar do Windows.
#pragma once

#include <windows.h>

enum class TaskbarEdge { Bottom, Top, Left, Right };

struct TaskbarInfo {
    TaskbarEdge edge = TaskbarEdge::Bottom;  // em que lado da tela a taskbar está
    RECT rect{};                             // retângulo da taskbar (pixels da tela)
    bool hasTrayNotify = false;              // true se achamos a área do relógio/bandeja
    RECT trayNotify{};                       // retângulo da área do relógio/bandeja
};

// Preenche 'out' com os dados da taskbar do monitor principal.
// Retorna false se a taskbar não for encontrada (por exemplo, Explorer reiniciando).
bool GetTaskbarInfo(TaskbarInfo& out);
